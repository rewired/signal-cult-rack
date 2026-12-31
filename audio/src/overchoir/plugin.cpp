#include "../shared/plugin.hpp"
#include "engine.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>

namespace overchoir {
using namespace rack;

#include "plot.hpp"

struct Overchoir : sc::ui::CvBankModule {
    enum { Tune, Scan, Shear, Bend, Beat, Body, Material, Weave, Decay, Damp, Memory, Morph, Flow, Count };
    static constexpr int CvDisplay = 2 * Count;
    enum { Pitch = 5, Source, Hold, Excite = 16, CapA, CapB };
    // Keep saved Rack IDs for the original five pairs and three signal inputs.
    static constexpr int baseId(int i) { return i < Body ? i : i < Decay ? i + 5 : i + 8; }
    static constexpr int depthId(int i) { return i < Body ? i + 5 : i < Decay ? i + 8 : i + 13; }
    static constexpr int cvId(int i) { return i < Body ? i : i + 3; }
    static constexpr const char* names[] = {"Tune",  "Scan",  "Shear", "Bend",   "Beat",  "Body", "Material",
                                            "Weave", "Decay", "Damp",  "Memory", "Morph", "Flow"};
    static constexpr float defaults[] = {0.5f, 0.f,  0.5f, 0.08f, 0.32f, 0.f, 0.f,
                                         0.f,  .55f, .5f,  0.f,   0.f,   .5f};
    struct Channel {
        Engine voice;
        std::array<float, Count> controls{};
        sc::SchmittGate latch, trigger, capture[2];
    };
    std::array<Channel, 16> channels;
    int previous = 0, captureWidth = 0;
    bool shared = true;
    Meter meter;
    unsigned monoSerial[2]{};

    Overchoir() {
        setDefaultAccent(sc::ProductId::Audio);
        config(CvDisplay + 1, CapB + 1, 2);
        sc::ui::CvVoiceDisplay::configure(*this, CvDisplay);
        for (int i = 0; i < Count; ++i) {
            std::string name = names[i];
            if (i == Tune)
                configParam(baseId(i), 0, 1, defaults[i], name, " st", 0, 96, -48);
            else if (i == Decay)
                configParam(baseId(i), 0, 1, defaults[i], name, " s", 200, .06f);
            else if (i == Flow)
                configParam(baseId(i), 0, 1, defaults[i], name, "%", 0, 200, -100);
            else if (i == Scan || i == Shear)
                configParam(baseId(i), 0, 1, defaults[i], name, " s", 0, i == Scan ? 4 : 8,
                            i == Scan ? 0 : -4);
            else
                configParam(baseId(i), 0, 1, defaults[i], name, "%", 0, 100);
            configParam(depthId(i), -1, 1, 0, name + " Influence", "%", 0, 100);
            configInput(cvId(i), name + " CV");
        }
        configInput(Pitch, "Pitch (1 V/oct)");
        configInput(Source, "Spectral source");
        configInput(Hold, "Hold spectral history (gate)");
        configInput(Excite, "Excite (strike, 1–10 V)");
        configInput(CapA, "Capture A (trigger)");
        configInput(CapB, "Capture B (trigger)");
        configOutput(0, "Left");
        configOutput(1, "Right");
    }

    float voltage(int i, int ch) {
        auto& input = inputs[i];
        int n = input.getChannels();
        if (n == 1)
            ch = 0;
        if (ch >= n)
            return 0.f;
        float v = input.getVoltage(ch);
        return std::isfinite(v) ? v : 0.f;
    }
    sc::ui::CvModResult mod(int i, int ch = 0) {
        return sc::ui::evaluateCvModulation(params[baseId(i)].getValue(), params[depthId(i)].getValue(),
                                            voltage(cvId(i), ch), -10, 10, false);
    }
    void onReset(const ResetEvent& e) override {
        CvBankModule::onReset(e);
        channels[0].latch.reset();
        for (auto& lane : channels)
            lane.voice.memoryAB = {};
        monoSerial[0] = monoSerial[1] = 0;
        previous = captureWidth = 0;
        shared = true;
    }

    void process(const ProcessArgs& args) override {
        int count = 1;
        for (auto& input : inputs)
            count = std::max(count, int(input.getChannels()));
        const int sources = inputs[Source].getChannels();
        const int gates = inputs[Hold].getChannels();
        auto& root = channels[0].voice;
        channels[0].latch.process(voltage(Hold, 0));
        if (gates <= 1 && channels[0].latch.isHigh())
            count = std::max(count, captureWidth);
        else
            captureWidth = sources;
        for (int ch = 0; ch < count; ++ch) {
            auto& lane = channels[ch];
            if (ch >= previous) {
                lane.voice.restart();
                lane.trigger.reset();
                lane.trigger.process(0.f);
                for (auto& gate : lane.capture) {
                    gate.reset();
                    gate.process(0.f);
                }
                if (ch)
                    lane.latch.reset();
            }
            if (ch && gates > 1)
                lane.latch.process(voltage(Hold, ch));
        }

        // A held poly capture survives unplugging IN. A poly gate can stop
        // individual writers, so fork the mono history before the first write.
        bool common = sources <= 1 && gates <= 1 && (shared || !channels[0].latch.isHigh());
        if (!common && shared && !root.seeded) {
            for (int ch = 1; ch < count; ++ch) {
                static_cast<Spectrum&>(channels[ch].voice) = root;
                channels[ch].voice.control = 0;
            }
        }
        if (!common && shared && root.seeded)
            for (int ch = 1; ch < count; ++ch)
                channels[ch].voice.clearHistory();
        bool sync = count != previous || shared != common || root.rate != args.sampleRate;
        shared = common;
        previous = count;
        outputs[0].setChannels(count);
        outputs[1].setChannels(count);
        bool update = sync || root.control == 0;
        const bool struck = inputs[Excite].isConnected();
        bool weave = false;
        Engine* bank[16];
        for (int ch = 0; ch < count; ++ch) {
            auto& lane = channels[ch];
            auto& voice = lane.voice;
            auto& controls = lane.controls;
            auto& exc = voice.excite;
            if (struck || exc.patched) {
                float v = voltage(Excite, ch);
                if (lane.trigger.process(v))
                    exc.strike(v);
                if (!struck)
                    exc.envelope.fill(0);
                exc.patched = struck;
            }
            for (int s = 0; s < 2; s++)
                if (lane.capture[s].process(voltage(CapA + s, ch)))
                    voice.memoryAB.pending |= 1u << s;
            if (update) {
                voice.control = 0;
                bank[ch] = &voice;
                for (int i = 0; i < Count; ++i)
                    controls[i] = mod(i, ch).liveNorm;
                weave |= controls[Weave] > 0;
                controls[Tune] = voltage(Pitch, ch) + 8 * controls[Tune] - 4;
                exc.update(args.sampleRate, controls[Decay], controls[Damp], controls[Material]);
                voice.memoryAB.update(args.sampleRate, controls[Memory], controls[Morph],
                                      2 * controls[Flow] - 1);
            }
            voice.prepare(args.sampleRate, voltage(Source, ch), sources > 0,
                          (gates > 1 ? lane : channels[0]).latch.isHigh(), controls[Tune], controls[Scan],
                          2 * controls[Shear] - 1, controls[Bend], controls[Beat],
                          shared && ch ? &root : nullptr,
                          {controls[Body], controls[Material], controls[Weave], ch, count});
        }
        // A single-voice capture becomes the starting timbre for later chords.
        if (update) {
            for (int s = 0; s < 2; ++s)
                if (root.memoryAB.serial[s] != monoSerial[s]) {
                    monoSerial[s] = root.memoryAB.serial[s];
                    if (count != 1)
                        continue;
                    for (int ch = 1; ch < 16; ch++) {
                        auto& mem = channels[ch].voice.memoryAB;
                        mem.slot[s] = root.memoryAB.slot[s];
                        mem.valid[s] = root.memoryAB.valid[s];
                    }
                }
        }
        if (update && weave)
            Engine::distribute(bank, count);
        for (int ch = 0; ch < count; ++ch) {
            auto& voice = channels[ch].voice;
            auto pair = voice.render();
            outputs[0].setVoltage(pair.left, ch);
            outputs[1].setVoltage(pair.right, ch);
            meter.observe(ch, voice, pair);
        }
        const auto& c = channels[0].controls;
        meter.publish(root, count, channels[0].latch.isHigh(), c[Scan], 2 * c[Shear] - 1, c[Bend], c[Beat]);
    }
};

struct Panel : sc::ui::CvBankPanel {
    void appendContextMenu(ui::Menu* menu) override {
        sc::ui::CvBankPanel::appendContextMenu(menu);
        sc::ui::CvVoiceDisplay::appendMenu(menu, dynamic_cast<Overchoir*>(module), Overchoir::CvDisplay);
    }

    explicit Panel(Overchoir* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Overchoir.svg"),
                             asset::plugin(pluginInstance, "res/Overchoir-dark.svg")));
        sc::ui::addPanelScrews(*this, m);
        sc::ui::addPanelBrand(*this, pluginInstance, "overchoir", 13, 0, true, "SIGNAL CULT AUDIO");
        auto chrome = new sc::ui::ThemeFramebuffer;
        chrome->box.size = box.size;
        addChild(chrome);
        using Card = sc::ui::SectionCard;
        chrome->addChild(new Card({6, 46}, {110, 112}, Card::Kind::Input));
        chrome->addChild(new Card({6, 162}, {110, 188}, Card::Kind::Input));
        chrome->addChild(new Card({121, 46}, {115, 112}, Card::Kind::Input));
        chrome->addChild(new Card({241, 46}, {115, 112}, Card::Kind::Input));
        chrome->addChild(new Card({241, 162}, {115, 188}, Card::Kind::Input));
        chrome->addChild(new Card({540, 46}, {54, 224}, Card::Kind::Output));
        auto label = [&](float x, float y, std::string s, bool out = false) {
            chrome->addChild(new sc::ui::Caption({x - 24, y - 5}, {48, 10}, s, 8.5f, out));
        };
        auto plot = std::make_shared<Plot>();
        auto screen = new sc::ui::PassiveDisplay;
        screen->box = {{361, 46}, {174, 224}};
        screen->plot = [m, plot](NVGcontext* vg, math::Vec) { plot->draw(vg, m ? &m->meter : nullptr); };
        addChild(screen);
        auto details = new sc::ui::PassiveDisplay;
        details->box = {{121, 162}, {115, 188}};
        details->plot = [plot](NVGcontext* vg, math::Vec) { plot->details(vg); };
        addChild(details);
        auto memory = new sc::ui::PassiveDisplay;
        memory->box = {{361, 276}, {233, 74}};
        memory->plot = [plot](NVGcontext* vg, math::Vec) { plot->articulation(vg); };
        addChild(memory);
        auto levels = new sc::ui::PassiveDisplay;
        levels->box = {{548, 56}, {38, 105}};
        levels->plot = [plot](NVGcontext* vg, math::Vec) {
            for (int ch = 0; ch < 2; ch++) {
                for (int j = 0; j < 18; j++) {
                    auto c = sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
                    if (plot->data.peak[ch] * 3.6f <= j)
                        c = sc::surfacePalette(true).divider;
                    nvgBeginPath(vg);
                    nvgRect(vg, 6 + ch * 15, 92 - j * 5, 11, 3);
                    nvgFillColor(vg, c);
                    nvgFill(vg);
                }
            }
        };
        addChild(levels);
        for (int i = 0; i < 3; i++) {
            float y = 66 + 38 * i;
            label(300, y, i == 0 ? "EXCITE" : i == 1 ? "CAP A" : "CAP B");
            addInput(createInputCentered<sc::ui::InputPort>({257, y}, m, Overchoir::Excite + i));
            label(76, y, i == 0 ? "V/OCT" : i == 1 ? "IN" : "HOLD");
            addInput(createInputCentered<sc::ui::InputPort>({25, y}, m, Overchoir::Pitch + i));
        }
        for (int i = 0; i < 2; ++i) {
            float y = 193 + 48 * i;
            label(567, y - 18, i ? "R" : "L", true);
            addOutput(createOutputCentered<sc::ui::OutputPort>({567, y}, m, i));
        }
        for (int i = 0; i < Overchoir::Count; ++i) {
            bool extra = i >= Overchoir::Body;
            bool articulation = i >= Overchoir::Decay;
            float y = articulation ? 180 + 38 * (i - Overchoir::Decay)
                      : extra      ? 66 + 38 * (i - Overchoir::Body)
                                   : 180 + 38 * i;
            float dx = articulation ? 232 : extra ? 112 : 0;
            int input = Overchoir::cvId(i);
            label(articulation ? 332.f : extra ? 212.f : 95.f, y, string::uppercase(Overchoir::names[i]));
            auto port = createInputCentered<sc::ui::InputPort>({25 + dx, y}, m, input);
            addInput(port);
            auto pair = sc::ui::addCvKnobPair(
                *this, {59 + dx, y}, m, Overchoir::baseId(i), Overchoir::depthId(i),
                [m, i, input, dots = std::array<float, 16>{}]() mutable {
                    sc::ui::CvKnobVisualState v;
                    v.baseNorm = Overchoir::defaults[i];
                    if (m) {
                        auto state = m->mod(i);
                        v.baseNorm = m->params[Overchoir::baseId(i)].getValue();
                        v.spanLow = state.spanLow;
                        v.spanHigh = state.spanHigh;
                        v.liveNorm = state.liveNorm;
                        v.cvConnected = m->inputs[input].isConnected();
                        if (m->params[Overchoir::CvDisplay].getValue() > .5f && m->inputs[input].getChannels() > 1) {
                            v.polyVoices = m->inputs[input].getChannels();
                            dots[0] = state.liveNorm;
                            for (int ch = 1; ch < v.polyVoices; ++ch)
                                dots[ch] = m->mod(i, ch).liveNorm;
                            v.polyLiveNorms = dots.data();
                        }
                    }
                    return v;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                }, sc::ui::encoderGeometry(36));
            registerCvRow(port, 59 + dx, pair);
        }
    }
};
} // namespace overchoir

void registerOverchoir(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<overchoir::Overchoir, overchoir::Panel>("Overchoir"));
}
