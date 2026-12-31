#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include <sc/transport.hpp>
#include <sc/passive_display.hpp>
#include "engine.hpp"

namespace tension {
using namespace rack;
enum Control { Drip, Decay, Tone, Mix, Count };
constexpr float defaults[] = {.84f, (6.f - .3f) / 11.7f, .73f, .45f};
constexpr const char* labels[] = {"Drip", "Decay", "Tone", "Mix"};
enum Input { Left = Count, Right, Ping, Pitch, Shake, Clk, Inputs };

struct Tension : sc::ui::CvBankModule {
    static constexpr int Strike = 2 * Count;
    static constexpr int Rattle = Strike + 1, Collide = Rattle + 1, Quality = Collide + 1;
    int displayCountdown = 0;
    std::atomic<bool> shaking{false};
    std::atomic<unsigned> offsets{0x808080};
    Tank tank;
    dsp::BooleanTrigger button;
    dsp::PulseGenerator flash;
    std::atomic<bool> lit{false};
    std::atomic<unsigned> notes{0}, motion[3]{};
    sc::SchmittGate ping, clockGate;
    BeatClock beat;
    std::atomic<int> tempo{0}, division{-1};
    float knock = 0.f;
    unsigned noise = 17;
    float smooth[Count]{};
    bool first = true;
    std::atomic<float> live[Count]{};

    Tension() {
        config(Quality + 1, Inputs, 5, 0);
        setDefaultAccent(sc::ProductId::Audio);
        for (int i = 0; i < Count; ++i) {
            live[i] = defaults[i];
            if (i == Decay)
                configParam(i, 0, 1, defaults[i], labels[i], " s", 0, 11.7f, .3f);
            else
                configParam(i, 0, 1, defaults[i], labels[i], "%", 0, 100);
            configParam(Count + i, -1, 1, 0, std::string(labels[i]) + " influence", "%", 0, 100);
            configInput(i, std::string(labels[i]) + " CV");
        }
        configButton(Strike, "Ping the springs");
        configButton(Rattle, "Shake the tank");
        configSwitch(Collide, 0, 1, 1, "Spring collisions", {"Off", "On"});
        configSwitch(Quality, 0, 1, 0, "Tank quality", {"Full", "Eco"});
        getParamQuantity(Quality)->randomizeEnabled = false;
        configInput(Shake, "Shake (trigger or sustained, 0-10 V)");
        for (int i = 0; i < 3; ++i)
            configOutput(2 + i, string::f("Spring %c direct", 'A' + i));
        configInput(Clk, "Tempo clock (one pulse per quarter note)");
        configInput(Left, "Left / mono");
        configInput(Right, "Right");
        configInput(Ping, "Ping the springs (trigger)");
        configInput(Pitch, "Spring pitch (1 V/oct, first three channels)");
        configOutput(0, "Left");
        configOutput(1, "Right");
        configBypass(Left, 0);
        configBypass(Right, 1);
    }
    void clear(float rate) {
        ping.reset();
        clockGate.reset();
        beat = {};
        tempo = 0;
        division = -1;
        button.reset();
        flash.reset();
        lit = shaking = false;
        offsets = 0x808080;
        notes = 0;
        for (auto& value : motion)
            value = 0;
        knock = 0.f;
        tank = Tank(rate);
        first = true;
        displayCountdown = 0;
    }
    void onSampleRateChange(const SampleRateChangeEvent& e) override { clear(e.sampleRate); }
    void onReset(const ResetEvent& e) override {
        CvBankModule::onReset(e);
        clear(tank.rate);
    }
    sc::ui::CvModResult mod(int i) {
        float v = inputs[i].getVoltage();
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[i + Count].getValue(),
                                            std::isfinite(v) ? v : 0.f, -10, 10, false);
    }
    void process(const ProcessArgs& args) override {
        const bool display = --displayCountdown <= 0;
        if (display)
            displayCountdown = int(args.sampleRate / 60);
        for (int i = 0; i < Count; ++i) {
            float target = mod(i).liveNorm;
            smooth[i] += (first ? 1.f : std::clamp(args.sampleTime * 250.f, 0.f, 1.f)) * (target - smooth[i]);
            if (display)
                live[i].store(smooth[i], std::memory_order_relaxed);
        }
        first = false;
        auto audio = [](float v) { return std::isfinite(v) ? std::clamp(v, -20.f, 20.f) : 0.f; };
        float l = audio(inputs[Left].getVoltage()), r = audio(inputs[Right].getNormalVoltage(l));
        // A brief mechanical impulse into the wet path only. A held gate strikes once.
        const bool triggered = ping.process(audio(inputs[Ping].getVoltage()));
        const bool pressed = button.process(params[Strike].getValue() > .5f);
        if (triggered || pressed) {
            knock = 1.f;
            flash.trigger(.09f);
        }
        const bool on = flash.process(args.sampleTime) || button.isHigh();
        if (lit.load(std::memory_order_relaxed) != on)
            lit.store(on, std::memory_order_relaxed);
        float hit = 0.f;
        if (knock > .001f) {
            noise = noise * 1664525u + 1013904223u;
            hit = knock * (.14f + .38f * (float(noise >> 8) / 8388608.f - 1.f));
            knock *= std::clamp(1.f - 720.f * args.sampleTime, 0.f, 1.f);
        }
        float pitch[3]{};
        const int channels = std::min(3, int(inputs[Pitch].getChannels()));
        for (int i = 0; i < channels; ++i)
            pitch[i] = inputs[Pitch].getVoltage(i);
        const float strength = params[Rattle].getValue() > .5f ? 1.f :
            std::clamp(.1f * audio(inputs[Shake].getVoltage()), 0.f, 1.f);
        const bool connected = inputs[Clk].isConnected();
        if (!connected && beat.seen)
            beat = {};
        const bool edge = clockGate.process(audio(inputs[Clk].getVoltage()));
        const bool pulse = connected && beat.tick(edge, args.sampleRate);
        const float decay = beat.decay(smooth[Decay], args.sampleRate);
        tank.directMask = 0;
        for (int i = 0; i < 3; ++i)
            if (outputs[2 + i].isConnected())
                tank.directMask |= 1u << i;
        tank.eco = params[Quality].getValue() >= .5f;
        auto wet = tank.tick((l + r) * .1f, smooth[Drip], smooth[Decay], smooth[Tone],
                             pitch, channels, pressed || triggered, strength, params[Collide].getValue() > .5f,
                             beat.period ? decay : 0.f, pulse, hit);
        if (display)
            notes.store(channels ? tank.displayNotes() : 0u, std::memory_order_relaxed);
        for (int i = 0; i < 3; ++i)
            outputs[2 + i].setVoltage(tank.direct[i]);
        if (display) {
            tempo.store(beat.period ? int(std::round(60.f * args.sampleRate / beat.period)) :
                        connected ? -1 : 0, std::memory_order_relaxed);
            division.store(beat.index, std::memory_order_relaxed);
            const auto& suspension = tank.suspension;
            unsigned packed = 0;
            for (int i = 0; i < 3; ++i) {
                motion[i].store(tank.motion[i].snapshot(), std::memory_order_relaxed);
                packed |= unsigned(std::lround(suspension.x[i] * 127.f) + 128) << (8 * i);
            }
            for (int i = 0; i < 2; ++i)
                if (suspension.contact[i] > 0)
                    packed |= 1u << (24 + i);
            offsets.store(packed, std::memory_order_relaxed);
            shaking.store(suspension.energy > 0, std::memory_order_relaxed);
        }
        outputs[0].setVoltage(l + smooth[Mix] * (wet[0] - l));
        outputs[1].setVoltage(r + smooth[Mix] * (wet[1] - r));
    }
};

struct Panel : sc::ui::CvBankPanel {
    explicit Panel(Tension* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Tension.svg"),
                             asset::plugin(pluginInstance, "res/Tension-dark.svg")));
        auto* chrome =
            sc::ui::addPanelBrand(*this, pluginInstance, "tension", 13, 374, true, "SIGNAL CULT AUDIO");
        sc::ui::addPanelScrews(*this, m);
        auto accent = [m]() -> const sc::AccentSpec& {
            return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
        };
        auto* screen = new sc::ui::PassiveDisplay;
        screen->box = {{126, 47}, {184, 302}};
        screen->plot = [m, accent](NVGcontext* vg, Vec) {
            float d = m ? m->live[Drip].load() : defaults[Drip];
            float t = m ? m->live[Decay].load() : defaults[Decay];
            auto ink = sc::surfacePalette(true);
            auto color = sc::displayAccent(accent());
            static const auto path = asset::system("res/fonts/ShareTechMono-Regular.ttf");
            auto font = APP->window->loadFont(path);
            auto text = [&](float x, float y, float size, NVGcolor c, const std::string& value) {
                if (!font)
                    return;
                nvgFontFaceId(vg, font->handle);
                nvgFontSize(vg, size);
                nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
                nvgFillColor(vg, c);
                nvgText(vg, x, y, value.c_str(), nullptr);
            };
            const unsigned notes = m ? m->notes.load(std::memory_order_relaxed) : 0;
            const unsigned offsets = m ? m->offsets.load(std::memory_order_relaxed) : 0x808080;
            const bool collide = !m || m->params[Tension::Collide].getValue() > .5f;
            constexpr const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            for (int i = 0; i < 3; ++i) {
                float cx = 34.f + 58.f * i;
                text(cx - (notes ? 13 : 0), 18, 12, ink.panelInk, string::f("%c", 'A' + i));
                if (notes) {
                    const int key = (notes >> (8 * i)) & 255;
                    text(cx + 7, 18, 12, color, string::f("%s%d", names[key % 12], key / 12 - 1));
                }
                const unsigned state = m ? m->motion[i].load(std::memory_order_relaxed) : 0;
                const float amplitude = (state >> 16) / 65535.f;
                const float phase = (state & 65535) * (6.2831853f / 65535.f);
                const float radius = 8.f + 4.f * d;
                const float offset = (int((offsets >> (i * 8)) & 255) - 128) / 127.f;
                const float sway = offset * (58.f - 2 * radius);
                const float swing = std::clamp(sway + (1.f - std::abs(offset)) * 11.f * amplitude * std::sin(phase),
                                               i == 0 ? -17.f : -35.f, i == 2 ? 17.f : 35.f);
                const float twist = 3.f * amplitude * std::sin(2 * phase);
                const int turns = 16 + 2 * i;
                // Pin both ends. The main bend and a second mode move the
                // centerline, with a smaller axial compression between turns.
                for (int side = 0; side < 2; ++side) {
                    for (int j = 0; j < turns; ++j) {
                        nvgBeginPath(vg);
                        for (int n = 0; n <= 12; ++n) {
                            const float u = (side + n / 12.f) * .5f;
                            const float z = (j + u) / turns;
                            const float bend = std::sin(3.14159265f * z);
                            const float skew = std::sin(6.2831853f * z);
                            const float x = cx + swing * bend + twist * skew + radius * std::sin(6.2831853f * u);
                            const float y = 42 + 198 * z + 4.5f * (std::cos(6.2831853f * u) - 1.f)
                                            + 2.8f * amplitude * skew * std::cos(phase);
                            if (n == 0)
                                nvgMoveTo(vg, x, y);
                            else
                                nvgLineTo(vg, x, y);
                        }
                        auto stroke = j <= t * (turns - 1) ? color : ink.mutedInk;
                        stroke.a *= side ? 1.f : .53f;
                        nvgStrokeWidth(vg, side ? 1.5f : 1.f);
                        nvgStrokeColor(vg, stroke);
                        nvgStroke(vg);
                    }
                }
                for (float y : {42.f, 240.f}) {
                    nvgBeginPath(vg);
                    nvgRoundedRect(vg, cx - 4, y - 1, 8, 2, 1);
                    nvgFillColor(vg, ink.panelInk);
                    nvgFill(vg);
                }
            }
            if (collide) {
                for (int i = 0; i < 2; ++i) {
                    const bool hit = offsets & (1u << (24 + i));
                    text(63 + 58 * i, 259, 12, hit ? color : ink.mutedInk, i ? "B-C" : "A-B");
                }
            } else
                text(92, 259, 11, ink.mutedInk, "CONTACT OFF");
            const int bpm = m ? m->tempo.load(std::memory_order_relaxed) : 0;
            const int step = m ? m->division.load(std::memory_order_relaxed) : -1;
            if (bpm > 0 && step >= 0)
                text(92, 283, 12, color, string::f("%d BPM   DECAY %g Q", bpm, BeatClock::beats[step]));
            else {
                text(44, 283, 11, ink.panelInk, bpm < 0 ? "CLK ..." : string::f("DRIP %.0f%%", 100 * d));
                text(133, 283, 11, ink.panelInk, string::f("DECAY %.1fs", seconds(t)));
            }
        };
        addChild(screen);
        using Card = sc::ui::SectionCard;
        constexpr auto grid = sc::ui::PanelGrid::Compact;
        chrome->addChild(new Card({12, 50}, {108, 128}, Card::Kind::Cv, 4));
        for (int i = 0; i < Count; ++i) {
            constexpr float x = 13.f;
            float y = sc::ui::rowY(i, grid);
            auto* jack = createInputCentered<sc::ui::InputPort>({x + 18, y}, m, i);
            addInput(jack);
            auto pair = sc::ui::addCvKnobPair(
                *this, {x + 88, y}, m, i, Count + i,
                [m, i] {
                    sc::ui::CvKnobVisualState s;
                    s.baseNorm = m ? m->params[i].getValue() : defaults[i];
                    if (m) {
                        auto v = m->mod(i);
                        s.cvConnected = m->inputs[i].isConnected();
                        s.spanLow = v.spanLow;
                        s.spanHigh = v.spanHigh;
                        s.liveNorm = m->live[i].load();
                    }
                    return s;
                },
                accent);
            registerCvRow(jack, x + 88, pair);
            chrome->addChild(new sc::ui::Caption({x + 33, y - 8}, {40, 16}, string::uppercase(labels[i]), 8.5f));
        }
        chrome->addChild(new Card({12, 236}, {108, 54}, Card::Kind::Cv));
        chrome->addChild(new Card({12, 292}, {108, 54}, Card::Kind::Input));
        for (int i = 0; i < 2; ++i) {
            const float y = 191.f + 30.f * i;
            addInput(createInputCentered<sc::ui::InputPort>({31, y}, m, i ? Shake : Ping));
            chrome->addChild(new sc::ui::Caption({46, y - 8}, {40, 16}, i ? "SHAKE" : "PING", 9));
            auto* pad = createParam<sc::ui::TransportPad>({0, 0}, m, i ? Tension::Rattle : Tension::Strike);
            pad->setCompact();
            pad->box.pos = Vec(101, y).minus(pad->box.size.div(2));
            pad->plugin = pluginInstance;
            pad->momentary = true;
            pad->offIcon = sc::ui::PanelIcon(pluginInstance, i ? "sync" : "play_arrow");
            pad->accent = [accent] { return sc::displayAccent(accent()); };
            pad->effective = [m, i] { return m && (i ? m->shaking : m->lit).load(std::memory_order_relaxed); };
            addParam(pad);
        }
        addInput(createInputCentered<sc::ui::InputPort>({31, 249}, m, Pitch));
        chrome->addChild(new sc::ui::Caption({46, 241}, {72, 16}, "1V/OCT  POLY 3", 8.5f));
        addInput(createInputCentered<sc::ui::InputPort>({31, 277}, m, Clk));
        chrome->addChild(new sc::ui::Caption({46, 269}, {72, 16}, "CLK  1 PPQN", 8.5f));
        chrome->addChild(new Card({316, 50}, {62, 187}, Card::Kind::Output));
        chrome->addChild(new Card({316, 242}, {62, 104}, Card::Kind::Output));
        chrome->addChild(new sc::ui::Caption({316, 58}, {62, 16}, "DIRECT", 9, true));
        chrome->addChild(new sc::ui::Caption({316, 262}, {62, 16}, "MIX", 9, true));
        for (int i = 0; i < 3; ++i) {
            const float y = 98.f + 56.f * i;
            addOutput(createOutputCentered<sc::ui::OutputPort>({359, y}, m, 2 + i));
            chrome->addChild(new sc::ui::Caption({317, y - 8}, {27, 16}, string::f("%c", 'A' + i), 10, true));
        }
        for (int i = 0; i < 2; ++i) {
            const float y = 305.f + 28.f * i;
            addInput(createInputCentered<sc::ui::InputPort>({31, y}, m, Left + i));
            addOutput(createOutputCentered<sc::ui::OutputPort>({359, y}, m, i));
            chrome->addChild(new sc::ui::Caption({46, y - 8}, {72, 16}, i ? "R" : "L / MONO", 9));
            chrome->addChild(new sc::ui::Caption({317, y - 8}, {27, 16}, i ? "R" : "L", 10, true));
        }
    }
    void appendContextMenu(ui::Menu* menu) override {
        CvBankPanel::appendContextMenu(menu);
        if (!module)
            return;
        const auto id = module->id;
        auto* quantity = static_cast<engine::SwitchQuantity*>(module->getParamQuantity(Tension::Quality));
        menu->addChild(createIndexSubmenuItem(quantity->name, quantity->labels, [id] {
            auto* m = sc::findModule<Tension>(id);
            return m ? size_t(m->params[Tension::Quality].getValue() >= .5f) : size_t(0);
        }, [id](size_t i) {
            auto* m = sc::findModule<Tension>(id);
            if (!m || m->params[Tension::Quality].getValue() == float(i))
                return;
            auto* change = new history::ParamChange;
            change->name = "set tank quality";
            change->moduleId = id;
            change->paramId = Tension::Quality;
            change->oldValue = m->params[Tension::Quality].getValue();
            change->newValue = float(i);
            m->getParamQuantity(Tension::Quality)->setValue(float(i));
            APP->history->push(change);
        }));
        menu->addChild(createCheckMenuItem("Spring collisions", "", [id] {
            auto* m = sc::findModule<Tension>(id);
            return m && m->params[Tension::Collide].getValue() > .5f;
        }, [id] {
            auto* m = sc::findModule<Tension>(id);
            if (!m)
                return;
            auto* q = m->getParamQuantity(Tension::Collide);
            auto* change = new history::ParamChange;
            change->name = "toggle spring collisions";
            change->moduleId = id;
            change->paramId = Tension::Collide;
            change->oldValue = q->getValue();
            change->newValue = change->oldValue > .5f ? 0.f : 1.f;
            q->setValue(change->newValue);
            APP->history->push(change);
        }));
    }
};
} // namespace tension
void registerTension(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<tension::Tension, tension::Panel>("Tension"));
}
