#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>
#include <sc/transport.hpp>
#include "engine.hpp"

namespace revenant {
using namespace rack;
enum Param { Freeze = Count * 2, Capture, Strike, SizeTime, DensityTime, Playback, Params };
enum In { Left, Right, RetL, RetR, Hold, Take, Clock, Reset, Oct, Hit, CV, Inputs = CV + Count };
enum Out { Pulse, Envelope, Phase, Age, Random, SendL, SendR, MainL, MainR, Outputs };
constexpr const char *inText[] = {"IN L", "IN R", "RET L", "RET R",  "FRZ",
                                  "CAP",  "CLK",  "RST",   "1V/OCT", "STRIKE"};
constexpr const char *outText[] = {"GRAIN", "ENV", "PHASE", "AGE", "RND", "SND L", "SND R", "OUT L", "OUT R"};
constexpr const char *notes[] = {"FREE", "1/32", "1/16T", "1/16", "1/16.", "1/8T",
                                 "1/8",  "1/8.", "1/4T",  "1/4",  "1/2",   "1/1"};
constexpr float beats[] = {0, .125f, 1.f / 6, .25f, .375f, 1.f / 3, .5f, .75f, 2.f / 3, 1, 2, 4};
constexpr int bins = 126;
struct Revenant : sc::ui::CvBankModule {
    Engine engine;
    sc::SchmittGate clock, reset, hold, take, hit;
    dsp::PulseGenerator pulse;
    GrainClock timing;
    int displayCountdown = 0;
    bool oldCapture = false, oldStrike = false;
    unsigned tick = 0;
    std::atomic<float> wave[bins]{}, meters[8]{}, values[Count]{}, cursor{0};
    std::atomic<bool> frozen{false}, clockReady{false};
    Revenant() {
        for (auto &x : wave)
            x = 0;
        for (auto &x : meters)
            x = 0;
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        config(Params, Inputs, Outputs, 0);
        for (int i = 0; i < Count; i++) {
            auto &s = specs[i];
            values[i] = s.initial;
            configParam(i, 0, 1, s.norm(s.initial), s.name, s.unit, s.exponential ? s.high / s.low : 0,
                        s.exponential ? s.low : s.high - s.low, s.exponential ? 0 : s.low);
            configParam(i + Count, -1, 1, 0, std::string(s.name) + " influence", "%", 0, 100);
            configInput(CV + i, std::string(s.name) + " CV");
        }
        configSwitch(Freeze, 0, 1, 0, "Freeze", {"Live", "Frozen"});
        configSwitch(Playback, 0, 2, Linear, "Playback quality", {"Linear", "Cubic", "Filtered sinc"});
        getParamQuantity(Playback)->randomizeEnabled = false;
        configButton(Capture, "Capture last two seconds and freeze");
        configButton(Strike, "Strike grain");
        for (int p : {SizeTime, DensityTime})
            configSwitch(p, 0, std::size(notes) - 1, 0, p == SizeTime ? "Grain size sync" : "Density sync",
                         std::vector<std::string>(std::begin(notes), std::end(notes)));
        const char *ins[] = {"Audio left (mono)",  "Audio right",
                             "Return left (mono)", "Return right",
                             "Freeze gate",        "Capture trigger",
                             "Quarter note clock", "Reset grain timing",
                             "Pitch (1 V/oct)",    "Strike trigger (disables automatic grains)"};
        const char *outs[] = {"Grain trigger",  "Wet envelope",     "Newest grain phase",
                              "Generation age", "Random per grain", "Send left",
                              "Send right",     "Main left",        "Main right"};
        for (int i = 0; i < CV; i++)
            configInput(i, ins[i]);
        for (int i = 0; i < Outputs; i++)
            configOutput(i, outs[i]);
        configBypass(Left, MainL);
        configBypass(Right, MainR);
        engine.prepare(48000);
    }
    void initState(float sr) {
        engine.prepare(sr);
        tick = 0;
        timing = {};
        displayCountdown = 0;
        oldCapture = oldStrike = false;
        clock.reset();
        reset.reset();
        hold.reset();
        take.reset();
        hit.reset();
        pulse.reset();
    }
    int playback() {
        return int(std::clamp(clean(params[Playback].getValue()), 0.f, 2.f) + .5f);
    }
    void onSampleRateChange(const SampleRateChangeEvent &e) override { initState(e.sampleRate); }
    void onReset(const ResetEvent &e) override {
        CvBankModule::onReset(e);
        initState(engine.sr);
    }
    sc::ui::CvModResult mod(int i) {
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[i + Count].getValue(),
                                            clean(inputs[CV + i].getVoltage()), -10, 10, false);
    }
    int note(int id) { return std::clamp(int(params[id].getValue() + .5f), 0, int(std::size(notes)) - 1); }
    void process(const ProcessArgs &args) override {
        auto voltage = [this](int i) { return clean(inputs[i].getVoltage()); };
        Event e;
        e.input = {voltage(Left), voltage(inputs[Right].isConnected() ? Right : Left)};
        e.returned = inputs[RetL].isConnected() || inputs[RetR].isConnected();
        e.ret = {voltage(RetL), voltage(inputs[RetR].isConnected() ? RetR : RetL)};
        e.octave = voltage(Oct);
        hold.process(voltage(Hold));
        bool cap = params[Capture].getValue() > .5f, strike = params[Strike].getValue() > .5f;
        e.capture = take.process(voltage(Take)) || (cap && !oldCapture);
        e.strike = hit.process(voltage(Hit)) || (strike && !oldStrike);
        oldCapture = cap;
        oldStrike = strike;
        if (e.capture && !hold.isHigh())
            params[Freeze].setValue(1);
        e.freeze = hold.isHigh() || params[Freeze].getValue() > .5f;
        e.manual = inputs[Hit].isConnected();
        e.reset = reset.process(voltage(Reset));
        bool edge = timing.tick(inputs[Clock].isConnected(), clock.process(voltage(Clock)), args.sampleRate);
        if (e.reset)
            timing.beat = 0;
        double period = timing.period / double(args.sampleRate);
        if (!(tick % 16) || edge || e.strike || e.reset) {
            for (int i = 0; i < Count; i++)
                engine.control[i] = specs[i].value(mod(i).liveNorm);
            engine.quality = playback();
            engine.increment = 0;
            if (period > 0) {
                int s = note(SizeTime), d = note(DensityTime);
                // Keep the signed CV rings useful while the base duration is clocked.
                auto scale = [&](int i) { return std::exp2(2 * (mod(i).liveNorm - params[i].getValue())); };
                if (s)
                    engine.control[Size] = std::clamp(float(period * beats[s] * 1000 * scale(Size)), 2.f, 2000.f);
                if (d) {
                    const int ticks = int(std::round(24 * beats[d]));
                    engine.increment = timing.sync(engine.phase, ticks, scale(Density), args.sampleRate,
                                                   edge && !e.manual);
                    engine.control[Density] = float(engine.increment * args.sampleRate);
                }
            }
            engine.update();
        }
        auto r = engine.tick(e);
        if (r.grain)
            pulse.trigger(.001f);
        float v[] = {pulse.process(args.sampleTime) ? 10.f : 0.f,
                     r.env,
                     r.phase,
                     r.age,
                     r.random,
                     r.send.l,
                     r.send.r,
                     r.main.l,
                     r.main.r};
        for (int i = 0; i < Outputs; i++)
            outputs[i].setVoltage(v[i]);
        ++tick;
        if (--displayCountdown <= 0) {
            displayCountdown = int(args.sampleRate / 50);
            for (int i = 0; i < Count; i++)
                values[i].store(engine.control[i], std::memory_order_relaxed);
            for (int k = 0; k < 8; k++)
                meters[k].store(engine.energy[k], std::memory_order_relaxed);
            frozen.store(e.freeze, std::memory_order_relaxed);
            clockReady.store(period > 0, std::memory_order_relaxed);
            int base = e.freeze ? engine.heldStart : engine.head;
            for (int i = 0; i < bins; i++)
                wave[i].store(engine.read(0, engine.wrap(base + i * engine.len / bins)).l, std::memory_order_relaxed);
            float pos = -1;
            uint64_t newest = 0;
            for (int i = 0; i < engine.active; i++)
                if (!engine.voices[i].layer && engine.voices[i].serial > newest) {
                    pos = float(engine.wrap(int(engine.voices[i].pos) - base)) / engine.len;
                    newest = engine.voices[i].serial;
                }
            cursor.store(pos, std::memory_order_relaxed);
        }
    }
};

struct Panel : sc::ui::CvBankPanel {
    Revenant *source;
    static void selectNote(int64_t id, int p, int n) {
        auto *m = sc::findModule<Revenant>(id);
        if (!m || m->note(p) == n)
            return;
        auto *q = m->getParamQuantity(p);
        auto *h = new history::ParamChange;
        h->moduleId = id;
        h->paramId = p;
        h->name = "set " + q->name;
        h->oldValue = q->getValue();
        h->newValue = n;
        q->setValue(n);
        APP->history->push(h);
    }
    explicit Panel(Revenant *m) : source(m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Revenant.svg"),
                             asset::plugin(pluginInstance, "res/Revenant-dark.svg")));
        auto *chrome =
            sc::ui::addPanelBrand(*this, pluginInstance, "revenant", 20, 390, true, "SIGNAL CULT AUDIO");
        sc::ui::addPanelScrews(*this, m);
        using Card = sc::ui::SectionCard;
        using Caption = sc::ui::Caption;
        auto row = [](int i) { return sc::ui::rowY(i, sc::ui::PanelGrid::Compact); };
        auto accent = [m]() -> const sc::AccentSpec & {
            return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
        };
        chrome->addChild(new Card({12, 49}, {64, 295}, Card::Kind::Input));
        chrome->addChild(new Card({556, 49}, {62, 295}, Card::Kind::Output));
        chrome->addChild(new Card({80, 309}, {104, 35}, Card::Kind::Input));
        auto* display = new sc::ui::PassiveDisplay;
        display->box = {{406, 49}, {144, 241}};
        display->plot = [this](NVGcontext* vg, math::Vec) {
            nvgTranslate(vg, -406, -49);
            render(vg, true);
        };
        addChild(display);
        constexpr int inputRows[] = {7, 8, 5, 6, 0, 1, 2, 3, 4, 8};
        for (int i = 0; i < CV; i++) {
            float x = i == Hit ? 96 : 27, y = row(inputRows[i]);
            addInput(createInputCentered<sc::ui::InputPort>({x, y}, m, i));
            chrome->addChild(new Caption({x + 13, y - 8}, {i == Hit ? 60.f : 36.f, 16}, inText[i], 8.3f));
        }
        for (int i = 0; i < Outputs; i++) {
            addOutput(createOutputCentered<sc::ui::OutputPort>({603, row(i)}, m, i));
            chrome->addChild(new Caption({556, row(i) - 8}, {34, 16}, outText[i], 8.3f, true));
        }
        for (int b = 0; b < 3; b++) {
            float x = 80 + 108 * b;
            auto *card = new Card({x, 49}, {104, 258}, Card::Kind::Cv, 8);
            card->rowStep = 32;
            card->firstDividerY = 33;
            chrome->addChild(card);
            for (int j = 0; j < 8; j++) {
                int i = b * 8 + j;
                float y = row(j);
                auto *jack = createInputCentered<sc::ui::InputPort>({x + 16, y}, m, CV + i);
                addInput(jack);
                auto pair = sc::ui::addCvKnobPair(
                    *this, {x + 88, y}, m, i, i + Count,
                    [m, i] {
                        sc::ui::CvKnobVisualState st;
                        st.baseNorm = m ? m->params[i].getValue() : specs[i].norm(specs[i].initial);
                        if (m) {
                            auto v = m->mod(i);
                            st.cvConnected = m->inputs[CV + i].isConnected();
                            st.liveNorm = v.liveNorm;
                            st.spanLow = v.spanLow;
                            st.spanHigh = v.spanHigh;
                        }
                        return st;
                    },
                    accent);
                registerCvRow(jack, x + 88, pair);
                auto *caption = new Caption({x + 32, y - 13}, {40, 14}, specs[i].label, 9.f);
                caption->tracking = 0;
                chrome->addChild(caption);
            }
        }
        constexpr const char *labels[] = {"FREEZE", "CAPTURE", "STRIKE"};
        for (int i = 0; i < 3; i++) {
            float x = 430.f + 48 * i;
            auto *pad = createParam<sc::ui::TransportPad>({x - 15.75f, 300}, m, Freeze + i);
            pad->setCompact();
            pad->plugin = pluginInstance;
            pad->momentary = i != 0;
            pad->accent = [accent] { return sc::displayAccent(accent()); };
            if (i == 1)
                pad->record = true;
            else
                pad->offIcon = sc::ui::PanelIcon(pluginInstance, i == 0 ? "pause" : "play_arrow");
            if (i == 0)
                pad->effective = [m] {
                    return m && (m->frozen.load() || m->params[Freeze].getValue() > .5f);
                };
            addParam(pad);
            chrome->addChild(new Caption({x - 24, 329}, {48, 14}, labels[i], 8.f));
        }
        for (int i = 0; i < 2; i++) {
            int param = SizeTime + i;
            float x = 188.f + 108 * i;
            chrome->addChild(new Caption({x, 308}, {104, 13}, i ? "GRAIN RATE" : "GRAIN LENGTH", 8.5f));
            auto *button = new sc::ui::PanelActionButton;
            button->box = {{x, 323}, {104, 20}};
            button->chevron = {pluginInstance, "expand_more"};
            button->accent = [accent] { return sc::panelAccent(accent()); };
            button->value = [m, param] {
                if (m && param == DensityTime && m->inputs[Hit].isConnected())
                    return std::string("STRIKE IN");
                int n = m ? m->note(param) : 0;
                if (!n)
                    return std::string(param == SizeTime ? "SIZE KNOB" : "DENS KNOB");
                return std::string(m->clockReady.load() ? "CLOCK  " : "NO CLK  ") + notes[n];
            };
            button->hint = [m, param] {
                if (m && param == DensityTime && m->inputs[Hit].isConnected())
                    return std::string("STRIKE triggers each grain. Unplug it to resume automatic timing.");
                std::string hint =
                    param == SizeTime ? "Grain duration in milliseconds (SIZE)" : "Grains per second (DENS)";
                hint += " or a note length. Send quarter notes to CLK.";
                if (m && m->note(param) && !m->clockReady.load())
                    hint += " Using the knob until two clock pulses arrive.";
                return hint;
            };
            button->activate = [m, param] {
                if (!m)
                    return;
                auto *menu = createMenu();
                menu->addChild(createMenuLabel(param == SizeTime ? "Grain length" : "Time between grains"));
                for (int n = 0; n < int(std::size(notes)); n++) {
                    if (n == 1)
                        menu->addChild(createMenuLabel("Sync to CLK (quarter notes)"));
                    std::string name = n ? notes[n] : param == SizeTime ? "SIZE knob (ms)" : "DENS knob (Hz)";
                    if (name.back() == 'T' || name.back() == '.')
                        name =
                            name.substr(0, name.size() - 1) + (name.back() == 'T' ? " triplet" : " dotted");
                    menu->addChild(createCheckMenuItem(
                        name, "",
                        [id = m->id, param, n] {
                            auto *mod = sc::findModule<Revenant>(id);
                            return mod && mod->note(param) == n;
                        },
                        [id = m->id, param, n] { selectNote(id, param, n); }));
                }
            };
            addChild(button);
        }
    }
    void appendContextMenu(ui::Menu *menu) override {
        CvBankPanel::appendContextMenu(menu);
        sc::addAccentMenu(menu, source);
        if (!source)
            return;
        auto* q = static_cast<engine::SwitchQuantity*>(source->getParamQuantity(Playback));
        menu->addChild(createIndexSubmenuItem(q->name, q->labels, [id = source->id] {
            auto* m = sc::findModule<Revenant>(id);
            return m ? size_t(m->playback()) : size_t(0);
        }, [id = source->id](size_t i) { selectNote(id, Playback, int(i)); }));
    }
    void draw(const DrawArgs &args) override {
        CvBankPanel::draw(args);
        render(args.vg, false);
    }
    void render(NVGcontext* vg, bool display) {
        auto colors = display ? sc::surfacePalette(true) : sc::surfacePalette();
        auto mint =
            sc::displayAccent(source ? source->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
        nvgSave(vg);
        auto val = [&](int i) { return source ? source->values[i].load() : specs[i].initial; };
        auto text = [&](float x, float y, std::string s, NVGcolor color, float size = 8.5f) {
            if (!APP || !APP->window || !APP->window->uiFont)
                return;
            nvgFontFaceId(vg, APP->window->uiFont->handle);
            nvgFontSize(vg, size);
            nvgTextLetterSpacing(vg, 0);
            nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, color);
            nvgText(vg, x, y, s.c_str(), nullptr);
        };
        if (!display) {
            for (int i = 0; i < Count; i++) {
                float value = val(i);
                std::string label = string::f(std::abs(value) < 10 ? "%.1f%s" : "%.0f%s", value, specs[i].unit);
                text(132 + 108 * (i / 8), 72 + 32 * (i % 8), label, colors.mutedInk, 8);
            }
            nvgRestore(vg);
            return;
        }
        auto line = [&](float x, float y, float u, float v, NVGcolor c, float w = 1) {
            nvgBeginPath(vg);
            nvgMoveTo(vg, x, y);
            nvgLineTo(vg, u, v);
            nvgStrokeColor(vg, c);
            nvgStrokeWidth(vg, w);
            nvgStroke(vg);
        };
        text(437, 63, source && source->frozen.load() ? "FROZEN" : "BUFFER", mint);
        text(523, 63, "2.00 s", colors.panelInk);
        for (int i = 0; i < bins; i++) {
            float h = source ? std::clamp(source->wave[i].load() * 5, -29.f, 29.f) : 0;
            line(415 + i, 106, 415 + i, 106 - h, mint);
        }
        line(415, 106, 541, 106, colors.divider);
        if (source && source->cursor.load() >= 0) {
            float x = 415 + source->cursor.load() * 125;
            line(x, 77, x, 136, colors.panelInk);
        }
        line(415, 148, 541, 148, colors.divider);
        text(437, 161, "WINDOW", mint);
        text(522, 161, string::f("%.0f%%", val(Shape)), colors.panelInk);
        float last = 207;
        for (int i = 1; i <= 126; i++) {
            float y = 207 - 33 * window(i / 126.f, val(Shape), val(Skew), val(Curve));
            line(414 + i, last, 415 + i, y, mint, 1.5f);
            last = y;
        }
        text(478, 228, "GENERATIONS", colors.panelInk);
        for (int i = 0; i < 8; i++) {
            float h = source ? unit(source->meters[i].load() * .25f) * 31 : 0;
            float x = 422.f + i * 16;
            line(x, 270, x, 269 - h, h > .2f ? mint : colors.divider, 8);
            text(x, 280, std::to_string(i + 1), colors.mutedInk, 8.f);
        }
        nvgRestore(vg);
    }
};
} // namespace revenant
void registerRevenant(rack::Plugin *plugin) {
    plugin->addModel(rack::createModel<revenant::Revenant, revenant::Panel>("Revenant"));
}
