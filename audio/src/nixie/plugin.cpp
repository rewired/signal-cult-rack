#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>
#include "overdrive.hpp"
#include "tube.hpp"
#include "discharge.hpp"
#include "filters.hpp"

namespace nixie {
using namespace rack;
enum Control {
    Digit,
    Current,
    Point,
    Mesh,
    Room,
    Drive,
    Bias,
    Ballast,
    Capacity,
    Memory,
    Mix,
    Character,
    Count
};
constexpr float defaults[] = {8.f / 9, 3.f / 3.5f, 0, .85f, .72f, .45f, .5f, .15f, .04f, .35f, 1.f, .4f};
constexpr const char* labels[] = {"Digit", "Current", "Point", "Mesh",   "Light", "Drive",
                                  "Bias",  "Ballast", "Cap",   "Memory", "Mix",   "Character"};

struct Nixie : sc::ui::CvBankModule {
    // Preserve all IDs from the display prototype.
    static constexpr int Five = 10, PulseWidth = 25, Quality = 26;
    static constexpr int AudioIn = 11;
    static constexpr int cv(int i) { return i == Character ? 12 : i; }
    static constexpr int base(int i) { return i == Character ? 23 : (i < Drive ? i : i + 6); }
    static constexpr int depth(int i) { return i == Character ? 24 : (i < Drive ? i + 5 : i + 12); }
    enum Output { Main, Amps, Volts, Glow, Ion, Strike, Quench, Outputs };
    std::array<std::atomic<float>, Count> live;
    std::array<std::atomic<float>, 11> brightness{};
    float levels[11]{};
    std::atomic<float> spatial[10][zones]{};
    GatePacket packets[2];
    std::atomic<bool> linked{false};
    dsp::ClockDivider publish;
    Discharge cell;
    FilterBank<8> full;
    FilterBank<4> half;
    FilterBank<2> quarter;
    static constexpr int oversampling(float rate) { return rate >= 176400 ? 2 : rate >= 88200 ? 4 : 8; }
    bool external = false, initialized = false;
    int lastFactor = 0, blend = 0;
    float previousMain = 0, previousWet = 0, previousVolts = 0;
    float previousPoint = 0;
    float settle = 0, heldWet = 0, heldVolts = 0;
    struct Scale {
        float last = -1, result = 0;
        float operator()(float x) {
            if (x != last) {
                last = x;
                result = std::pow(1000.f, x);
            }
            return result;
        }
    } capacityScale, memoryScale;
    uint32_t seed;
    json_t* dataToJson() override {
        auto* data = CvBankModule::dataToJson();
        json_object_set_new(data, "tubeSeed", json_integer(seed));
        return data;
    }
    void dataFromJson(json_t* data) override {
        CvBankModule::dataFromJson(data);
        auto n = json_integer_value(json_object_get(data, "tubeSeed"));
        if (n > 0 && n <= UINT32_MAX)
            seed = uint32_t(n);
        clearSignal();
    }
    dsp::PulseGenerator strike, quench;
    float dcI = 0, dcV = 0, startup = 0, indicated = 0;
    std::atomic<unsigned> selected{1u << 8};
    std::atomic<float> meter{3.f};

    Nixie() {
        static std::atomic<uint32_t> serial{0x7d13ac91u};
        seed = serial.fetch_add(0x9e3779b9u, std::memory_order_relaxed);
        if (!seed)
            seed = 1;
        cell.noise = seed;
        leftExpander.producerMessage = &packets[0];
        leftExpander.consumerMessage = &packets[1];
        config(Quality + 1, Count + 1, Outputs, 0);
        configSwitch(Quality, 0, 1, 0, "Oversampling", {"Adaptive (8x / 4x / 2x)", "Fixed 8x"});
        getParamQuantity(Quality)->randomizeEnabled = false;
        configSwitch(PulseWidth, 0, 2, 0, "Strike / quench pulse", {"1 ms", "0.1 ms", "One sample"});
        getParamQuantity(PulseWidth)->randomizeEnabled = false;
        configSwitch(Five, 0, 1, 0, "Digit 5", {"IN-8-2 (full 5)", "IN-12B (rotated 2)"});
        getParamQuantity(Five)->randomizeEnabled = false;
        setDefaultAccent(sc::ProductId::Audio);
        configParam(Digit, 0, 9, 8, "Digit")->snapEnabled = true;
        configParam(Current, 0, 1, defaults[Current], "Nominal current at 18 kOhm", " mA", 0, 3.5f);
        configParam(Point, 0, 1, 0, "Decimal point current", " mA", 0, .7f);
        configParam(Mesh, 0, 1, defaults[Mesh], "Anode mesh opacity", "%", 0, 100);
        configParam(Room, 0, 1, defaults[Room], "Ambient light", "%", 0, 100);
        configParam(base(Drive), 0, 1, defaults[Drive], "Drive", "x", 0, 32);
        configParam(base(Bias), 0, 1, defaults[Bias], "Supply trim", " V", 0, 120, -60);
        configParam(base(Ballast), 0, 1, defaults[Ballast], "Ballast", " kOhm", 0, 80, 6);
        configParam(base(Capacity), 0, 1, defaults[Capacity], "Capacitance", " nF", 1000, .05f);
        configParam(base(Memory), 0, 1, defaults[Memory], "Ionisation decay", " ms", 1000, .05f);
        configParam(base(Character), 0, 1, defaults[Character], "Cathode character", "%", 0, 100);
        configParam(base(Mix), 0, 1, defaults[Mix], "Wet mix", "%", 0, 100);
        for (int i = 0; i < Count; ++i) {
            live[i] = defaults[i];
            configParam(depth(i), -1, 1, 0, std::string(labels[i]) + " influence", "%", 0, 100);
            configInput(cv(i), i == Digit ? "Digit CV (up to 3 channels)" : std::string(labels[i]) + " CV");
        }
        for (int i : {Mesh, Room}) {
            getParamQuantity(i)->randomizeEnabled = false;
            getParamQuantity(depth(i))->randomizeEnabled = false;
        }
        configInput(AudioIn, "Audio");
        configOutput(Main, "Dry / wet");
        configOutput(Amps, "AC-coupled discharge current");
        configOutput(Volts, "AC-coupled tube voltage");
        configOutput(Glow, "Light intensity");
        configOutput(Ion, "Residual ionisation");
        configOutput(Strike, "Ignition trigger");
        configOutput(Quench, "Extinction trigger");
        configBypass(AudioIn, Main);
        for (auto& b : brightness)
            b = 0;
        for (auto& row : spatial)
            for (auto& v : row)
                v = 0;
        publish.setDivision(64);
    }
    sc::ui::CvModResult mod(int i, int lane = 0) {
        float v = inputs[cv(i)].getVoltage(lane);
        return sc::ui::evaluateCvModulation(params[base(i)].getValue() / (i == Digit ? 9.f : 1.f),
                                            params[depth(i)].getValue(), std::isfinite(v) ? v : 0.f, -10, 10,
                                            false);
    }
    void clearSignal() {
        cell = {};
        cell.noise = seed;
        full.reset();
        half.reset();
        quarter.reset();
        strike.reset();
        quench.reset();
        dcI = dcV = startup = indicated = settle = 0;
        initialized = external = false;
        lastFactor = blend = 0;
        for (auto& packet : packets)
            packet = {};
        for (auto& row : spatial)
            for (auto& v : row)
                v = 0;
        for (auto& level : levels)
            level = 0;
        for (auto& b : brightness)
            b = 0;
        meter = 0;
        selected = 0;
        linked = false;
    }
    void onSampleRateChange(const SampleRateChangeEvent&) override { clearSignal(); }
    void onBypass(const BypassEvent&) override { clearSignal(); }
    void onReset(const ResetEvent& e) override {
        CvBankModule::onReset(e);
        clearSignal();
    }
    void process(const ProcessArgs& args) override {
        float v[Count];
        for (int i = 0; i < Count; ++i)
            v[i] = i == Mesh || i == Room ? params[i].getValue() : mod(i).liveNorm;
        int d = int(v[Digit] * 9 + .5f);
        auto lane = [&](int n) {
            return inputs[Digit].getChannels() > n ? int(mod(Digit, n).liveNorm * 9 + .5f) : -1;
        };
        Discharge::Controls c{32 * v[Drive],
                              139 + 70 * v[Current] + 120 * (v[Bias] - .5f),
                              6 + 80 * v[Ballast],
                              .05f * capacityScale(v[Capacity]),
                              50 * memoryScale(v[Memory]),
                              d,
                              v[Character],
                              params[Five].getValue() > .5f,
                              lane(1),
                              lane(2)};
        auto* source = leftExpander.module;
        const bool docked = adjacent(source, gateModel);
        linked.store(docked, std::memory_order_relaxed);
        const auto& packet = *static_cast<const GatePacket*>(leftExpander.consumerMessage);
        const bool valid =
            docked && packet.frame >= 0 && packet.frame == args.frame - 1 && packet.source == source->id;
        const bool waiting = docked && !valid;
        const bool gated = valid && (packet.patched & GatePacket::numbers);
        // Never start the local digit during the expander's one-frame handshake.
        if (waiting)
            c.gateMask = initialized ? int(cell.active & GatePacket::numbers) : 0;
        else if (gated)
            c.gateMask = int(packet.high & GatePacket::numbers);
        if (!waiting) {
            if (initialized && gated != external) {
                // Re-acquire DC on a change of control source only. Normal
                // gate edges keep their entire transient.
                heldWet = outputs[Amps].getVoltage();
                heldVolts = outputs[Volts].getVoltage();
                settle = .003f;
                strike.reset();
                quench.reset();
            }
            initialized = true;
            external = gated;
        }
        const bool pointPatched = valid && (packet.patched & GatePacket::point);
        c.point = waiting ? (initialized ? previousPoint : 0.f) : v[Point];
        if (pointPatched) {
            if (!(packet.high & GatePacket::point))
                c.point = 0;
            else if (c.point == 0 && !inputs[Point].isConnected())
                c.point = .5f / .7f;
        }
        previousPoint = c.point;
        int factor = params[Quality].getValue() > .5f ? 8 : oversampling(args.sampleRate);
        if (lastFactor && factor != lastFactor) {
            // Preserve plasma and event state. Hide the 12-frame FIR refill
            // and ramp into the new path without replaying old samples.
            blend = 64;
            previousMain = outputs[Main].getVoltage();
            previousWet = outputs[Amps].getVoltage();
            previousVolts = outputs[Volts].getVoltage();
            if (factor == 8)
                full.reset();
            else if (factor == 4)
                half.reset();
            else
                quarter.reset();
        }
        lastFactor = factor;
        auto block = cell.step(inputs[AudioIn].getVoltage(), args.sampleTime, c, factor);
        if (gated && (packet.high & GatePacket::numbers))
            settle = 0;
        if ((block.strike || block.quench) && settle <= 0) {
            float mode = params[PulseWidth].getValue();
            float seconds = mode < .5f ? .001f : mode < 1.5f ? .0001f : args.sampleTime;
            if (block.strike)
                strike.trigger(seconds);
            if (block.quench)
                quench.trigger(seconds);
        }
        outputs[Strike].setVoltage(strike.process(args.sampleTime) ? 10.f : 0.f);
        outputs[Quench].setVoltage(quench.process(args.sampleTime) ? 10.f : 0.f);
        outputs[Ion].setVoltage(10 * cell.gas);

        // Align the dry and wet paths before mixing. Reject the large DC
        // operating point and acquire it quickly on startup or module reset.
        float i, u, x;
        auto filter = [&](auto& bank) { bank.run(block, v[Mix] < 1.f, i, u, x); };
        if (factor == 8)
            filter(full);
        else if (factor == 4)
            filter(half);
        else
            filter(quarter);
        startup = std::min(1.f, startup + args.sampleTime * 100.f);
        float k = std::min(1.f, args.sampleTime * (63.f + 4000.f * (1 - startup)));
        if (settle > 0) {
            k = std::max(k, std::min(1.f, settle / .001f));
            settle = std::max(0.f, settle - args.sampleTime);
        }
        if (blend > 52)
            k = 0;
        dcI += k * (i - dcI);
        dcV += k * (u - dcV);
        if (std::abs(dcI) < 1e-30f) dcI = 0;
        if (std::abs(dcV) < 1e-30f) dcV = 0;
        float wet = 10.f * std::tanh(.16f * (i - dcI)) * startup;
        float volts = 10.f * std::tanh(.055f * (u - dcV)) * startup;
        if (settle > 0) {
            float hold = settle / .003f;
            wet += (heldWet - wet) * hold;
            volts += (heldVolts - volts) * hold;
        }
        float main = x + v[Mix] * (wet - x);
        if (blend) {
            float hold = std::min(1.f, blend / 52.f);
            main += (previousMain - main) * hold;
            wet += (previousWet - wet) * hold;
            volts += (previousVolts - volts) * hold;
            --blend;
        }
        outputs[Amps].setVoltage(wet);
        outputs[Volts].setVoltage(volts);
        outputs[Main].setVoltage(main);

        float glow = std::min(1.f, block.mean / 3.5f);
        outputs[Glow].setVoltage(10.f * glow);
        indicated += std::min(1.f, args.sampleTime * 25.f) * (block.mean - indicated);
        if (std::abs(indicated) < 1e-30f) indicated = 0;
        // Average multiplexed cathodes for the eye, independently of gas decay.
        float persistence = std::min(1.f, args.sampleTime * 80.f);
        for (int n = 0; n < 11; ++n) {
            const float light = std::min(1.f, block.light[n] / (n == 10 ? .7f : 3.5f));
            levels[n] += persistence * (light - levels[n]);
            if (levels[n] < 1.e-20f)
                levels[n] = 0;
        }
        if (publish.process()) {
            selected.store(cell.active, std::memory_order_relaxed);
            meter.store(indicated, std::memory_order_relaxed);
            for (int n = 0; n < Count; ++n)
                live[n].store(n == Digit ? d / 9.f : v[n], std::memory_order_relaxed);
            for (int n = 0; n < 10; ++n) {
                for (int j = 0; j < zones; ++j)
                    spatial[n][j].store(cell.surfaces[n].visible[j], std::memory_order_relaxed);
            }
            for (int n = 0; n < 11; ++n)
                brightness[n].store(levels[n], std::memory_order_relaxed);
        }
    }
};

struct Panel : sc::ui::CvBankPanel {
    explicit Panel(Nixie* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Nixie.svg"),
                             asset::plugin(pluginInstance, "res/Nixie-dark.svg")));
        auto* chrome =
            sc::ui::addPanelBrand(*this, pluginInstance, "cold cathode", 13, 0, true, "SIGNAL CULT AUDIO");
        sc::ui::addPanelScrews(*this, m);
        sc::ui::addDockLight(*this, m ? &m->linked : nullptr, true);
        auto value = [m](int i) { return m ? m->live[i].load(std::memory_order_relaxed) : defaults[i]; };
        auto tube = std::make_shared<Tube>(pluginInstance);
        auto* screen = new sc::ui::PassiveDisplay;
        screen->box = {{240, 48}, {192, 300}};
        screen->plot = [tube, value, m](NVGcontext* vg, Vec) {
            tube->invertedFive = m && m->params[Nixie::Five].getValue() > .5f;
            nvgTranslate(vg, 0, 6);
            tube->body(vg, value(Room));
        };
        screen->emission = [tube, value, m](NVGcontext* vg, Vec) {
            tube->invertedFive = m && m->params[Nixie::Five].getValue() > .5f;
            std::array<float, 11> energy{};
            if (m)
                for (int i = 0; i < 11; ++i)
                    energy[i] = m->brightness[i].load(std::memory_order_relaxed);
            else
                energy[8] = defaults[Current];

            nvgTranslate(vg, 0, 6);
            if (m)
                for (int i = 0; i < 10; ++i) {
                    for (int j = 0; j < zones; ++j)
                        tube->bands[i][j] = m->spatial[i][j].load(std::memory_order_relaxed);
                }
            else
                for (auto& value : tube->bands[8])
                    value = 1;
            tube->light(vg, energy, value(Mesh), value(Room) * settings::rackBrightness);
        };
        addChild(screen);
        using Card = sc::ui::SectionCard;
        constexpr int rows = 5;
        constexpr float pitch = 228.f / rows;
        for (int x : {12, 126})
            chrome->addChild(new Card({float(x), 47}, {108, 228}, Card::Kind::Cv, rows));
        constexpr int controls[] = {Digit, Current, Point,   Character, Mix,
                                    Drive, Bias,    Ballast, Capacity,  Memory};
        for (int slot = 0; slot < 2 * rows; ++slot) {
            int i = controls[slot];
            float x = slot >= rows ? 114.f : 0.f;
            float y = 47.f + pitch * (slot % rows + .5f);
            auto* jack = createInputCentered<sc::ui::InputPort>({31 + x, y}, m, Nixie::cv(i));
            addInput(jack);
            auto pair = sc::ui::addCvKnobPair(
                *this, {101 + x, y}, m, Nixie::base(i), Nixie::depth(i),
                [m, i] {
                    sc::ui::CvKnobVisualState s;
                    s.baseNorm =
                        m ? m->params[Nixie::base(i)].getValue() / (i == Digit ? 9.f : 1.f) : defaults[i];
                    if (m) {
                        auto v = m->mod(i);
                        s.cvConnected = m->inputs[Nixie::cv(i)].isConnected();
                        s.spanLow = v.spanLow;
                        s.spanHigh = v.spanHigh;
                        s.liveNorm = m->live[i].load(std::memory_order_relaxed);
                    }
                    return s;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
            if (i == Digit) {
                pair.center->smooth = false;
                pair.center->snap = true;
            }
            registerCvRow(jack, 101 + x, pair);
            chrome->addChild(new sc::ui::Caption(
                {45 + x, y - 8}, {42, 16}, i == Character ? "CHAR" : string::uppercase(labels[i]), 8.3f));
        }
        constexpr float mainY = sc::ui::rowY(7);
        chrome->addChild(new Card({12, 283}, {108, 65}, Card::Kind::Input));
        addInput(createInputCentered<sc::ui::InputPort>({sc::ui::kCvInputX, mainY}, m, Nixie::AudioIn));
        chrome->addChild(new sc::ui::Caption({47, mainY - 8}, {68, 16}, "AUDIO IN", 9));
        chrome->addChild(new Card({438, 47}, {60, 301}, Card::Kind::Output));
        // Keep the engine IDs fixed when arranging the three auxiliary pairs above OUT.
        const char* names[] = {"OUT", "CURRENT", "VOLTAGE", "GLOW", "ION", "STRIKE", "QUENCH"};
        constexpr float outputY[] = {mainY, 76, 114, 161, 199, 246, 284};
        for (int i = 0; i < Nixie::Outputs; ++i) {
            float y = outputY[i];
            chrome->addChild(new sc::ui::Caption({438, y - 23}, {60, 11}, names[i], 8.3f, true));
            addOutput(createOutputCentered<sc::ui::OutputPort>({468, y}, m, i));
        }
        auto* readout = new sc::ui::PassiveDisplay;
        readout->box = {{126, 283}, {108, 65}};
        readout->emission = [m](NVGcontext* vg, Vec) {
            auto font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
            if (!font)
                return;
            nvgFontFaceId(vg, font->handle);
            nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, sc::surfacePalette(true).panelInk);
            nvgFontSize(vg, 14);
            nvgText(vg, 54, 19, "IN-12B", nullptr);
            nvgFontSize(vg, 12);
            nvgFillColor(vg, sc::displayAccent(sc::productAccent(sc::ProductId::Audio)));
            unsigned mask = m ? m->selected.load(std::memory_order_relaxed) : (1u << 8);
            std::string line;
            for (int d = 0; d < 10; ++d)
                if (mask & (1u << d))
                    line += char('0' + d);
            if (mask & GatePacket::point)
                line += ".";
            if (line.empty())
                line = "-";
            if (line.size() > 4) {
                nvgFontSize(vg, 10);
                nvgText(vg, 54, 33, line.c_str(), nullptr);
                line.clear();
            }
            if (!line.empty())
                line += "  ";
            line += string::f("%.2f mA", m ? m->meter.load(std::memory_order_relaxed) : 3.f);
            nvgText(vg, 54, 44, line.c_str(), nullptr);
        };
        addChild(readout);
    }
    void appendContextMenu(ui::Menu* menu) override {
        CvBankPanel::appendContextMenu(menu);
        if (!module)
            return;
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel("Optics"));
        for (int param : {Mesh, Room}) {
            auto* slider = new ui::Slider;
            slider->quantity = module->getParamQuantity(param);
            slider->box.size.x = 240.f;
            menu->addChild(slider);
        }
        const auto id = module->id;
        for (int param : {Nixie::Five, Nixie::PulseWidth, Nixie::Quality}) {
            if (param == Nixie::PulseWidth) {
                menu->addChild(new ui::MenuSeparator);
                menu->addChild(createMenuLabel("Signal processing"));
            }
            auto* q = static_cast<engine::SwitchQuantity*>(module->getParamQuantity(param));
            menu->addChild(createIndexSubmenuItem(
                q->name, q->labels,
                [id, param, maxIdx = q->labels.empty() ? size_t(0) : q->labels.size() - 1] {
                    auto* m = sc::findModule<Nixie>(id);
                    if (!m)
                        return size_t(0);
                    return size_t(std::clamp(int(std::lround(m->params[param].getValue())), 0, int(maxIdx)));
                },
                [id, param](size_t option) {
                    auto* m = sc::findModule<Nixie>(id);
                    if (!m || m->params[param].getValue() == float(option))
                        return;
                    auto* change = new history::ParamChange;
                    change->name = "change " + m->getParamQuantity(param)->name;
                    change->moduleId = id;
                    change->paramId = param;
                    change->oldValue = m->params[param].getValue();
                    change->newValue = float(option);
                    m->getParamQuantity(param)->setValue(float(option));
                    APP->history->push(change);
                }));
        }
    }
};
} // namespace nixie

void registerNixie(rack::Plugin* plugin) {
    nixie::measureCathodes(rack::asset::plugin(plugin, "res/Nixie-cathodes.svg"));
    nixie::mainModel = rack::createModel<nixie::Nixie, nixie::Panel>("Nixie");
    nixie::gateModel = rack::createModel<nixie::Overdrive, nixie::OverdrivePanel>("NixieOverdrive");
    plugin->addModel(nixie::mainModel);
    plugin->addModel(nixie::gateModel);
}
