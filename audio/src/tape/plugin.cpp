#include "../shared/plugin.hpp"
#include "engine.hpp"
#include "clock.hpp"
#include <sc/transport.hpp>
#include <sc/display_marker_drag.hpp>
#include <sc/ui.hpp>

namespace tape {
using namespace rack;
enum Param { Play = 2 * Count, Record, Dub, Reverse, Home, Clear, Magnetic, Heads, MotorMode, Position1, Position2, Position3, Resolution, Note1, Note2, Note3, Source, Regenerate, PrintEcho, Params };
enum In { Left, Right, RunGate, RecGate, RevGate, Reset, CV, DubGate = CV + Count, EraseGate, ClockIn, Inputs };
enum Out { MixL, MixR, LoopL, LoopR, EchoL, EchoR, End, Outputs };
constexpr const char *inputsText[] = {"L", "R", "RUN", "REC", "REV", "RST"};
constexpr const char *outputsText[] = {"L", "R", "LOOP L", "LOOP R", "ECHO L", "ECHO R", "END"};
// Shared identity for each head, independent of the waveform accent.
inline const sc::AccentSpec &headAccent(int index) {
    constexpr int palette[] = {1, 3, 5};
    return sc::kAccentColors[palette[index]];
}

struct LengthQuantity : engine::ParamQuantity {
    bool synced() { return module && module->inputs[ClockIn].isConnected(); }
    std::string getDisplayValueString() override {
        return synced() ? lengths[division(getValue())] : ParamQuantity::getDisplayValueString();
    }
    std::string getUnit() override { return synced() ? "" : ParamQuantity::getUnit(); }
    void setDisplayValueString(std::string s) override {
        if (!synced())
            return ParamQuantity::setDisplayValueString(s);
        for (int i = 0; i < 8; ++i)
            if (s == lengths[i])
                setValue(i / 7.f);
    }
};
struct SpacingQuantity : engine::ParamQuantity {
    bool clocked() const {
        if (!module || !module->inputs[ClockIn].isConnected())
            return false;
        for (int i = 0; i < 3; ++i)
            if (noteIndex(module->params[Note1 + i].getValue()))
                return true;
        return false;
    }
    float getDefaultValue() override { return clocked() ? .5f : ParamQuantity::getDefaultValue(); }
    float getDisplayValue() override {
        return clocked() ? timeScale(getValue()) : ParamQuantity::getDisplayValue();
    }
    void setDisplayValue(float value) override {
        if (clocked())
            setValue(.5f + .5f * std::log2(std::clamp(value, .5f, 2.f)));
        else
            ParamQuantity::setDisplayValue(value);
    }
    std::string getUnit() override { return clocked() ? "x note" : ParamQuantity::getUnit(); }
};
struct Tape : sc::ui::CvBankModule {
    Deck deck;
    ClockTake take;
    sc::SchmittGate clk;
    bool connected = false;
    int mode = 0;
    std::atomic<int> clockPulses{0}, takeDivision{-1};
    std::atomic<bool> pending{false}, tooLong{false};
    static constexpr int columns = 176;
    Deck::Scanner<columns> scan;
    std::array<std::atomic<uint32_t>, columns> envelope{};
    static uint32_t magnitude(float sample) {
        return uint32_t(std::min(255.f, std::abs(sample) * 255.f) + .5f);
    }
    sc::SchmittGate run, rec, rev, rst, dub, clear;
    dsp::PulseGenerator end;
    sc::ui::CvModResult mod(int i) {
        float v = inputs[CV + i].getVoltage();
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[i + Count].getValue(),
                                            std::isfinite(v) ? v : 0.f, -10, 10, false);
    }
    std::atomic<float> position{0}, angle{0}, duration{4}, speed{1}, spacing{.05f}, clearing{0};
    std::atomic<float> times[3]{{200.f}, {400.f}, {600.f}};
    std::atomic<float> scale{1};
    std::atomic<float> distances[3]{{.05f}, {.1f}, {.15f}};
    std::atomic<bool> limited[3]{{false}, {false}, {false}};
    std::atomic<int> state{0};
    std::atomic<bool> armed{false}, dubbing{false}, homing{false}, waiting{false};
    float hold = 0, turn = 0;
    int divider = 0;
    bool lastHome = false;
    Tape() {
        for (auto &bin : envelope)
            bin = 0;
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        config(Params, Inputs, Outputs, 0);
        for (int i = 0; i < Count; i++) {

            std::string name = names[i];
            if (i == Length)
                configParam<LengthQuantity>(i, 0, 1, defaults[i], name, " s", 0, 11, 1);
            else if (i == Speed)
                configParam(i, 0, 1, defaults[i], name, "x", 16, .25);
            else if (i == Spacing)
                configParam<SpacingQuantity>(i, 0, 1, defaults[i], name, " ms", 0, 800, 20);
            else
                configParam(i, 0, 1, defaults[i], name, "%", 0, 100);
            configParam(Count + i, -1, 1, 0, name + " influence", "%", 0, 100);
            configInput(CV + i, name + " CV");
        }
        configSwitch(Play, 0, 1, 0, "Play / pause (RUN gate enables playback)", {"Paused", "Enabled"});
        configSwitch(Record, 0, 1, 0, "Write tape", {"Off", "Recording"});
        configSwitch(Dub, 0, 1, 0, "Write mode", {"Replace", "Overdub"});
        configSwitch(Reverse, 0, 1, 0, "Direction", {"Forward", "Reverse"});
        configButton(Home, "Rewind to loop start");
        configButton(Clear, "Hold one second to erase tape");
        configSwitch(Magnetic, 0, 1, 1, "Recording", {"Soft clip", "Magnetic hysteresis"});
        configSwitch(Heads, 0, 1, 1, "Playback", {"Flat", "Head losses and resonance"});
        configSwitch(MotorMode, 0, 1, 1, "Motor", {"Periodic", "Irregular wow and flutter"});
        for (int i = 0; i < 3; ++i)
            configParam(Position1 + i, .25f, 3.25f, regular[i], string::f("Head %d position", i + 1), "x spacing");
        std::vector<std::string> labels;
        for (auto note : notes)
            labels.push_back(note.name);
        for (int i = 0; i < 3; ++i)
            configSwitch(Note1 + i, 0, noteCount - 1, 0, string::f("Head %d timing", i + 1), labels);
        configSwitch(Source, 0, 2, 0, "Echo source", {"Live", "Tape", "Both"});
        configSwitch(Regenerate, 0, 1, 0, "Echo feedback", {"Normal", "Regenerate"});
        configSwitch(PrintEcho, 0, 1, 0, "Record echoes", {"Off", "Print while recording"});
        configInput(ClockIn, "Clock for one-pass recording");
        configSwitch(Resolution, 0, 8, 0, "Clock pulses per quarter",
                     {"Auto (1, 4, 24)", "1", "2", "4", "8", "12", "24", "48", "96"});
        for (int i = Play; i < Params; i++)
            getParamQuantity(i)->randomizeEnabled = false;
        for (int i = 0; i < CV; i++)
            configInput(i, inputsText[i]);
        configInput(DubGate, "Overdub gate (inverts write mode)");
        configInput(EraseGate, "Erase gate (hold high for one second)");
        for (int i = 0; i < Outputs; i++)
            configOutput(i, outputsText[i]);
        configBypass(Left, MixL);
        configBypass(Right, MixR);
    }
    void onSampleRateChange(const SampleRateChangeEvent &e) override {
        deck.prepare(e.sampleRate);
        take = {};
        clk.reset();
    }
    void onReset(const ResetEvent &e) override {
        CvBankModule::onReset(e);
        deck.reset();
        clk.reset();
        take = {};
        run.reset();
        rec.reset();
        rev.reset();
        rst.reset();
        dub.reset();
        clear.reset();
        end.reset();
        hold = turn = 0;
        lastHome = false;
    }
    void process(const ProcessArgs &a) override {
        Controls c;
        for (int i = 0; i < Count; i++)
            c[i] = mod(i).liveNorm;
        auto flag = [&](int i) { return params[i].getValue() > .5f; };
        run.process(inputs[RunGate].getVoltage());
        bool trigger = rec.process(inputs[RecGate].getVoltage());
        rev.process(inputs[RevGate].getVoltage());
        dub.process(inputs[DubGate].getVoltage());
        clear.process(inputs[EraseGate].getVoltage());
        bool home = rst.process(inputs[Reset].getVoltage()) || (flag(Home) && !lastHome);
        lastHome = flag(Home);
        bool erase = false;
        if (!flag(Clear) && !clear.isHigh())
            hold = 0;
        else if (hold < 1) {
            hold += a.sampleTime;
            erase = hold >= 1;
        }
        Transport t{flag(Play) && (!inputs[RunGate].isConnected() || run.isHigh()),
                    (inputs[RecGate].isConnected() ? rec.isHigh() : flag(Record)) && hold < 1,
                    flag(Dub) != dub.isHigh(),
                    flag(Reverse) != rev.isHigh(),
                    home,
                    erase};
        const bool sync = inputs[ClockIn].isConnected();
        const int resolution = int(params[Resolution].getValue());
        if (sync != connected) {
            if (!sync) {
                params[Record].setValue(0);
                t.record = false;
            }
            connected = sync;
            clk.reset();
            take = {};
        }
        bool startTake = false;
        if (sync) {
            if (mode != resolution) {
                mode = resolution;
                take.period = take.previous = take.elapsed = take.ppqn = 0;
                take.seen = false;
            }
            const bool pulse = clk.process(inputs[ClockIn].getVoltage());
            take.listen(int(a.sampleRate), pulse, mode);
            const bool gated = inputs[RecGate].isConnected();
            if (erase || (home && take.remaining) || (!gated && !flag(Record))) {
                take.remaining = 0;
                take.pending = false;
                if (flag(Record))
                    params[Record].setValue(0);
            }
            if (!take.remaining && hold < 1 && (gated ? trigger : flag(Record)))
                take.pending = true;
            startTake = take.start(pulse, t.play, division(c[Length]), t.reverse, deck.capacity());
            t.record = take.remaining > 0;
            if (t.record) {
                c[Speed] = .5f;
                c[Wow] = 0;
                t.reverse = take.backwards;
            }
            if (!take.frames)
                c[Length] = defaults[Length];
        }
        float l = inputs[Left].getVoltage();
        deck.model = {flag(Magnetic), flag(Heads), flag(MotorMode)};
        deck.echoSource = EchoSource(std::clamp(int(params[Source].getValue() + .5f), 0, 2));
        deck.regenerate = flag(Regenerate);
        deck.printEcho = flag(PrintEcho);
        HeadPositions targets, delays;
        const float tick = take.quarterFrames() / 24.f;
        for (int i = 0; i < 3; ++i) {
            targets[i] = params[Position1 + i].getValue();
            delays[i] = tick * notes[noteIndex(params[Note1 + i].getValue())].ticks;
        }
        auto v = deck.process(a.sampleRate, {l * .2f, inputs[Right].getNormalVoltage(l) * .2f}, c, t, targets, take.frames, delays, startTake);
        if (take.advance(t.play))
            params[Record].setValue(0);
        auto send = [&](int i, Stereo s) {
            outputs[i].setVoltage(5 * s.l);
            outputs[i + 1].setVoltage(5 * s.r);
        };
        send(MixL, v.mix);
        send(LoopL, v.loop);
        send(EchoL, v.echo);
        if (t.home || startTake || !t.play)
            end.reset();
        if (v.end)
            end.trigger(.001f);
        outputs[End].setVoltage(end.process(a.sampleTime) ? 10 : 0);
        float sign = t.reverse ? -1 : 1;
        if (t.home || startTake)
            turn = 0;
        if (t.play)
            turn = std::remainder(turn + sign * deck.ratio() * a.sampleTime * 3.6f, 6.2831853f);
        scan.advance(deck, [&](int column, Deck::Range r) {
            if (column < 0) {
                for (auto &bin : envelope)
                    bin.store(0, std::memory_order_relaxed);
                return;
            }
            uint32_t value = magnitude(r.low.l) | (magnitude(r.high.l) << 8) | (magnitude(r.low.r) << 16) |
                             (magnitude(r.high.r) << 24);
            envelope[column].store(value, std::memory_order_relaxed);
        });
        if (++divider == 64) {
            divider = 0;

            position = float(deck.position());
            angle = turn;
            duration = deck.seconds();
            speed = sign * deck.ratio();
            spacing = deck.distance();
            scale = timeScale(c[Spacing]);
            for (int i = 0; i < 3; ++i) {
                distances[i] = deck.headDistance(i);
                times[i] = deck.headMs(i);
                limited[i] = deck.headLimited(i);
            }
            clearing = hold;
            pending = take.pending;
            clockPulses = take.period && take.elapsed <= 2 * take.period ? take.ppqn : 0;
            takeDivision = take.remaining ? take.selected : division(mod(Length).liveNorm);
            tooLong = take.duration(takeDivision.load()) > deck.capacity();
            armed = t.record || take.pending;
            dubbing = t.dub;
            homing = flag(Home) || rst.isHigh();
            waiting = flag(Play) && !t.play;
            state = !t.play ? 0 : !t.record ? 1 : t.dub ? 3 : 2;
        }
    }
};

struct Panel : sc::ui::CvBankPanel {
    Tape *source;
    sc::ui::DisplayMarkerDrag *freeRows[3]{}, *noteRows[3]{};
    void step() override {
        for (int i = 0; i < 3; ++i) {
            bool synced = source && noteIndex(source->params[Note1 + i].getValue());
            freeRows[i]->visible = !synced;
            noteRows[i]->visible = synced;
        }
        CvBankPanel::step();
    }
    explicit Panel(Tape *m) : source(m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Tape.svg"),
                             asset::plugin(pluginInstance, "res/Tape-dark.svg")));
        auto *chrome =
            sc::ui::addPanelBrand(*this, pluginInstance, "tape", 13, 524, true, "SIGNAL CULT AUDIO");
        sc::ui::addPanelScrews(*this, m);
        constexpr auto grid = sc::ui::PanelGrid::Standard;
        auto accent = [m]() -> const sc::AccentSpec & {
            return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
        };
        using Card = sc::ui::SectionCard;
        constexpr int banks[2][6] = {{Length, Speed, Spacing, Wow, Drive, Wear},
                                     {Head1, Head2, Head3, Feedback, Loop, Mix}};
        for (int b = 0; b < 2; b++) {
            float x = 258 + 116 * b;
            auto *bank = new Card({x, 47}, {112, 228}, Card::Kind::Cv, 6);
            bank->rowStep = sc::ui::rowPitch(grid);
            bank->firstDividerY = sc::ui::rowY(0, grid) + bank->rowStep / 2 - bank->box.pos.y;
            chrome->addChild(bank);
            for (int row = 0; row < 6; row++) {
                int i = banks[b][row];
                float y = sc::ui::rowY(row, grid);
                auto *jack = createInputCentered<sc::ui::InputPort>({x + 18, y}, m, CV + i);
                addInput(jack);
                auto pair = sc::ui::addCvKnobPair(
                    *this, {x + 94, y}, m, i, Count + i,
                    [m, i] {
                        sc::ui::CvKnobVisualState st;
                        st.baseNorm = m ? m->params[i].getValue() : defaults[i];
                        if (m) {
                            auto v = m->mod(i);
                            st.cvConnected = m->inputs[CV + i].isConnected();
                            st.liveNorm = v.liveNorm;
                            st.spanLow = v.spanLow;
                            st.spanHigh = v.spanHigh;
                        }
                        return st;
                    },
                    [i, accent]() -> const sc::AccentSpec & {
                        return i >= Head1 && i <= Head3 ? headAccent(i - Head1) : accent();
                    });
                registerCvRow(jack, x + 94, pair);
                chrome->addChild(
                    new sc::ui::Caption({x + 32, y - (b && row < 3 ? 17 : 8)}, {48, 16}, string::uppercase(names[i]), 8.2f));
            }
        }
        for (int i = 0; i < 3; ++i) {
            auto *choice = new sc::ui::PanelActionButton;
            choice->box = {{408, sc::ui::rowY(i) - 2}, {44, 15}};
            choice->chevron = {pluginInstance, "expand_more"};
            choice->accent = [accent] { return sc::panelAccent(accent()); };
            choice->value = [m, i] {
                int n = m ? noteIndex(m->params[Note1 + i].getValue()) : 0;
                std::string label = notes[n].name;
                if (n && !m->clockPulses.load())
                    label += "?";
                else if (n && m->limited[i].load())
                    label += "!";
                return label;
            };
            choice->hint = [m, i] {
                std::string hint = string::f("Head %d timing", i + 1);
                if (m && noteIndex(m->params[Note1 + i].getValue())) {
                    if (!m->clockPulses.load())
                        return hint + " (waiting for CLK)";
                    if (m->limited[i].load())
                        return hint + " (limited to 16 seconds)";
                }
                return hint + " (T = triplet, . = dotted)";
            };
            choice->activate = [m, i] {
                if (!m)
                    return;
                auto *menu = createMenu();
                int param = Note1 + i;
                menu->addChild(createMenuLabel(m->getParamQuantity(param)->name));
                for (int n = 0; n < noteCount; ++n) {
                    std::string name = notes[n].name;
                    if (name.back() == 'T' || name.back() == '.')
                        name = name.substr(0, name.size() - 1) + (name.back() == 'T' ? " triplet" : " dotted");
                    menu->addChild(createCheckMenuItem(name, "",
                        [id = m->id, param, n] {
                            auto *deck = sc::findModule<Tape>(id);
                            return deck && noteIndex(deck->params[param].getValue()) == n;
                        },
                        [id = m->id, param, n] { setChoice(id, param, n); }));
                }
            };
            addChild(choice);
            auto* row = createParam<sc::ui::DisplayMarkerDrag>({66, 206.f + 23 * i}, m, Position1 + i);
            row->box.size = {188, 23};
            row->pixelsPerUnit = [m] {
                if (!m)
                    return 0.f;
                return (m->speed.load() < 0 ? 1.f : -1.f) * std::max(12.f, 176 * m->spacing.load());
            };
            freeRows[i] = row;
            addParam(row);
            auto *gridRow = createParam<sc::ui::DisplayMarkerDrag>(row->box.pos, m, Note1 + i);
            gridRow->box.size = row->box.size;
            gridRow->pixelsPerUnit = [m] { return m && m->speed.load() < 0 ? 10.f : -10.f; };
            noteRows[i] = gridRow;
            addParam(gridRow);
        }
        const char *icons[] = {"play_arrow", "", "add", "arrow_forward", "restart_alt", "delete"};
        for (int i = 0; i < 6; ++i) {
            int id = Play + i;
            auto *p = createParam<sc::ui::TransportPad>({96.25f + 42 * (i % 3), 282.f + 34 * (i / 3)}, m, id);
            p->setCompact();
            p->plugin = pluginInstance;
            p->momentary = id == Home || id == Clear;
            p->record = id == Record;
            p->accent = [accent, id] {
                return sc::displayAccent(id == Record || id == Clear ? sc::kSignalCultRed : accent());
            };
            if (!p->record)
                p->offIcon = sc::ui::PanelIcon(pluginInstance, icons[i]);
            if (id == Play) {
                p->onIcon = sc::ui::PanelIcon(pluginInstance, "pause");
                p->waiting = [m] {
                    return m && m->params[Play].getValue() > .5f && m->inputs[RunGate].isConnected() &&
                           m->state.load() == 0;
                };
            }
            if (id == Reverse) {
                p->onIcon = sc::ui::PanelIcon(pluginInstance, "arrow_back");
                p->effective = [m] { return m && m->speed.load() < 0; };
            }
            if (id == Dub)
                p->effective = [m] { return m && m->dubbing.load(); };
            if (id == Home)
                p->effective = [m] { return m && m->homing.load(); };
            if (id == Clear)
                p->effective = [m] { return m && m->clearing.load() > 0; };
            if (id == Record)
                p->effective = [m] { return m && m->armed.load(); };
            addParam(p);
        }
        auto *route = new sc::ui::PanelActionButton;
        route->box = {{258, 281}, {74, 20}};
        route->chevron = {pluginInstance, "expand_more"};
        route->accent = [accent] { return sc::panelAccent(accent()); };
        route->hint = [] { return std::string("Echo source: live input, recorded loop or both"); };
        route->value = [m] {
            return m ? m->getParamQuantity(Source)->getDisplayValueString() : std::string("Live");
        };
        route->activate = [m] {
            if (!m)
                return;
            auto *menu = createMenu();
            menu->addChild(createMenuLabel("Echo source"));
            auto *q = static_cast<engine::SwitchQuantity *>(m->getParamQuantity(Source));
            for (int i = 0; i < 3; ++i)
                menu->addChild(createCheckMenuItem(q->labels[i], "",
                    [id = m->id, i] {
                        auto *deck = sc::findModule<Tape>(id);
                        return deck && int(deck->params[Source].getValue()) == i;
                    },
                    [id = m->id, i] { setChoice(id, Source, i); }));
        };
        addChild(route);
        constexpr const char *stage[] = {"MAGNET", "REPLAY", "MOTOR"};
        constexpr const char *off[] = {"SOFT", "FLAT", "CYCLIC"};
        constexpr const char *on[] = {"MAGNETIC", "HEADS", "IRREGULAR"};
        for (int i = 0; i < 3; i++) {
            float x = 258 + 77 * i;
            chrome->addChild(new sc::ui::Caption({x, 303}, {74, 16}, stage[i]));
            auto *p = createParam<sc::ui::PillToggle>({x, 321}, m, Magnetic + i);
            p->box.size = {74, 24};
            p->offLabel = off[i];
            p->onLabel = on[i];
            p->accentFn = accent;
            addParam(p);
        }
        // Preserve the original IDs even though the gate column follows the pad order.
        constexpr int sends[] = {LoopL, LoopR, EchoL, EchoR, End, -1, MixL, MixR};
        constexpr int jacks[] = {Left, Right, ClockIn, RunGate, RecGate, DubGate, RevGate, Reset, EraseGate};
        constexpr const char *labels[] = {"L", "R", "CLK", "RUN", "REC", "DUB", "REV", "RST", "ERASE"};
        chrome->addChild(new Card({12, 47}, {38, 304}, Card::Kind::Input));
        chrome->addChild(new Card({490, 47}, {38, 304}, Card::Kind::Output));
        for (int row = 0; row < 9; ++row) {
            float y = sc::ui::rowY(row, sc::ui::PanelGrid::Compact);
            addInput(createInputCentered<sc::ui::InputPort>({31, y}, m, jacks[row]));
            chrome->addChild(new sc::ui::Caption({12, y + 11}, {38, 11}, labels[row], 8.2f));
        }
        for (int row = 0; row < 8; ++row) {
            float y = sc::ui::rowY(row, grid);
            int port = sends[row];
            if (port < 0)
                continue;
            addOutput(createOutputCentered<sc::ui::OutputPort>({509, y}, m, port));
            chrome->addChild(new sc::ui::Caption({490, y + (row >= 6 ? -22.f : 11.f)}, {38, 11},
                                                 outputsText[port], 7.8f, true));
        }
    }
    static void setChoice(int64_t id, int param, int value) {
        auto *m = sc::findModule<Tape>(id);
        if (!m)
            return;
        auto *q = m->getParamQuantity(param);
        if (q->getValue() == value)
            return;
        auto *change = new history::ParamChange;
        change->name = "set " + q->name;
        change->moduleId = id;
        change->paramId = param;
        change->oldValue = q->getValue();
        change->newValue = float(value);
        q->setValue(float(value));
        APP->history->push(change);
    }
    void appendContextMenu(ui::Menu *menu) override {
        CvBankPanel::appendContextMenu(menu);
        sc::addAccentMenu(menu, source);
        if (!source)
            return;
        for (int param : {Regenerate, PrintEcho}) {
            auto *setting = static_cast<engine::SwitchQuantity *>(source->getParamQuantity(param));
            menu->addChild(createIndexSubmenuItem(setting->name, setting->labels,
                [id = source->id, param] {
                    auto *m = sc::findModule<Tape>(id);
                    return m ? size_t(m->params[param].getValue()) : size_t(0);
                },
                [id = source->id, param](size_t i) { setChoice(id, param, int(i)); }));
        }
        auto *q = dynamic_cast<engine::SwitchQuantity *>(source->getParamQuantity(Resolution));
        menu->addChild(createIndexSubmenuItem(q->name, q->labels,
            [id = source->id] {
                auto *m = sc::findModule<Tape>(id);
                return m ? size_t(m->params[Resolution].getValue()) : size_t(0);
            },
            [id = source->id](size_t i) { setChoice(id, Resolution, int(i)); }));
    }
    void draw(const DrawArgs &args) override;
};
} // namespace tape
void registerTape(rack::Plugin *plugin) {
    plugin->addModel(rack::createModel<tape::Tape, tape::Panel>("Tape"));
}
void tape::Panel::draw(const DrawArgs &args) {
    CvBankPanel::draw(args);
    auto *vg = args.vg;
    nvgSave(vg);
    nvgTranslate(vg, 42, 0);
    const auto paper = sc::surfacePalette().inputArea, ink = sc::surfacePalette().panelInk;
    const auto mint =
        sc::displayAccent(source ? source->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
    float pos = source ? source->position.load() : 0;
    float turn = source ? source->angle.load() : 0;
    float speed = source ? source->speed.load() : 1;
    float sec = source ? source->duration.load() : 4;
    int state = source ? source->state.load() : 0;
    auto line = [&](float x, float y, float a, float b, float w, NVGcolor color) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, x, y);
        nvgLineTo(vg, a, b);
        nvgStrokeWidth(vg, w);
        nvgStrokeColor(vg, color);
        nvgStroke(vg);
    };
    auto disc = [&](float x, float y, float r, NVGcolor color) {
        nvgBeginPath(vg);
        nvgCircle(vg, x, y, r);
        nvgFillColor(vg, color);
        nvgFill(vg);
    };
    auto rect = [&](float x, float y, float w, float h, float r, NVGcolor color) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, r);
        nvgFillColor(vg, color);
        nvgFill(vg);
    };
    static const std::string monoFontPath = asset::system("res/fonts/ShareTechMono-Regular.ttf");
    auto monoFont = APP->window->loadFont(monoFontPath);
    auto text = [&](float x, float y, float size, const std::string &str, NVGcolor color) {
        if (!monoFont)
            return;
        nvgFontFaceId(vg, monoFont->handle);
        nvgFontSize(vg, size);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, color);
        nvgText(vg, x, y, str.c_str(), nullptr);
    };
    // Two three-window flanges, tape guides, head block and transport status.
    rect(12, 47, 200, 153, sc::ui::kCardRadius, paper);
    rect(31, 166, 162, 32, 5, ink);
    for (int i = 0; i < 2; i++) {
        float x = i ? 160 : 64;
        disc(x, 99, 48, paper);
        disc(x, 99, 45, ink);
        nvgSave(vg);
        nvgTranslate(vg, x, 99);
        nvgRotate(vg, -turn);
        for (int j = 0; j < 3; j++) {
            nvgBeginPath(vg);
            nvgArc(vg, 0, 0, 40, 1.26f, 1.88f, NVG_CW);
            nvgArc(vg, 0, 0, 22, 1.88f, 1.26f, NVG_CCW);
            nvgClosePath(vg);
            nvgFillColor(vg, paper);
            nvgFill(vg);
            nvgRotate(vg, 2.0943951f);
        }
        nvgRestore(vg);
        disc(x, 99, 14, paper);
        disc(x, 99, 6, ink);
        disc(x, 99, 2.5f, paper);
        float side = i ? 1 : -1;
        // Common external tangent from the winding to the guide. Mirror
        // the complete path so the two guides meet the same head plane.
        nvgSave(vg);
        nvgTranslate(vg, 112, 0);
        nvgScale(vg, -side, 1);
        constexpr float guideX = -70, guideY = 150, radius = 6, reel = 44;
        float angle = std::atan2(guideY - 99, guideX + 48) +
                      std::acos((reel - radius) / std::hypot(guideX + 48, guideY - 99));
        constexpr float exitAngle = 1.75f;
        nvgBeginPath(vg);
        nvgMoveTo(vg, -48 + reel * std::cos(angle), 99 + reel * std::sin(angle));
        nvgArc(vg, guideX, guideY, radius, angle, exitAngle, NVG_CCW);
        nvgLineTo(vg, -36, 162.2f);
        nvgLineTo(vg, 0, 162.2f);
        nvgStrokeWidth(vg, 2);
        nvgStrokeColor(vg, ink);
        nvgStroke(vg);
        disc(guideX, guideY, 5, ink);
        disc(guideX, guideY, 2, paper);
        nvgRestore(vg);
    }
    // The drawing uses nominal tape distance, while the two waveform
    // lanes below show the actual positions as fractions of a full lap.
    HeadPositions distances{.05f, .1f, .15f};
    if (source)
        for (int j = 0; j < 3; ++j)
            distances[j] = source->distances[j].load();

    float level[3];
    for (int j = 0; j < 3; ++j)
        level[j] = source ? source->mod(Head1 + j).liveNorm : defaults[Head1 + j];
    rect(79, 146, 66, 11, 3, ink);
    for (int j = 0; j < 3; ++j) {
        // Keep all three housings legible, even for coincident delays.
        int rank = 0;
        for (int k = 0; k < 3; ++k)
            rank += distances[k] < distances[j] || (distances[k] == distances[j] && k < j);
        float offset = (rank - 1) * 10.f + 16.f * (unit(distances[j] * sec / 2.f) - .25f);
        float x = 112 + (speed < 0 ? -offset : offset);
        rect(x - 4, 150, 8, 11, 1, paper);
        rect(x - 3, 152, 6, 9, 1, ink);
        if (level[j] > 0) {
            float h = 7 * level[j];
            rect(x - 2, 160 - h, 4, h, std::min(h / 2, 1.f),
                 sc::accentColor(headAccent(j), !settings::preferDarkPanels));
        }
    }
    sc::ui::drawDisplayGlass(vg, 37, 171, 150, 22);
    const char *status[] = {"STOP", "PLAY", "REC", "DUB"};
    float clearing = source ? source->clearing.load() : 0;
    auto lamp = state > 1 ? sc::displayAccent(sc::kSignalCultRed) : mint;
    disc(45, 182, 2.5f, lamp);
    bool sync = source && source->inputs[ClockIn].isConnected();
    text(66, 182, 11,
         clearing > 0                       ? (clearing >= 1 ? "EMPTY" : "HOLD")
         : sync && source->pending.load() ? "ARM"
         : source && source->waiting.load() ? "WAIT"
                                            : status[state],
         lamp);
    if (sync) {
        int pulses = source->clockPulses.load();
        text(155, 182, 11, lengths[std::max(0, source->takeDivision.load())], sc::gray(235));
        text(106, 182, 10, source->tooLong.load() ? "LIMIT" : pulses ? string::f("%d PPQN", pulses) : "CLK ?",
             mint);
    } else {
        text(106, 182, 11, string::f("%+.2fx", speed), mint);
        text(155, 182, 11, string::f("%.2f s", sec), sc::gray(235));
    }
    // Clocked take length describes the next capture. Delay times describe
    // the independent echo strip, even when they exceed one recorder lap.
    sc::ui::drawDisplayGlass(vg, 293, 281, 151, 20);
    bool notesActive = false;
    for (int j = 0; j < 3; ++j) {
        float ms = source ? source->times[j].load() : 200.f * (j + 1);
        text(318 + j * 50, 291, 10, ms < 1000 ? string::f("%.0fms", ms) : string::f("%.2fs", ms / 1000),
             sc::displayAccent(headAccent(j)));
        notesActive |= sync && noteIndex(source->params[Note1 + j].getValue());
    }
    auto hint = [&](int row, const std::string &s) {
        text(272, sc::ui::rowY(row) + 10, 8, s, sc::panelAccent(sc::productAccent(sc::ProductId::Audio)));
    };
    if (sync) {
        hint(0, state >= 2 ? "LOCK" : "NEXT");
        if (state >= 2) {
            hint(1, "1x");
            hint(3, "OFF");
        }
        if (notesActive)
            hint(2, string::f("%.2fx", source->scale.load()));
    }
    if (source && source->params[Regenerate].getValue() > .5f)
        text(388, sc::ui::rowY(3) + 10, 8, "REGEN", sc::panelAccent(sc::kSignalCultRed));
    if (source && source->params[PrintEcho].getValue() > .5f)
        text(388, sc::ui::rowY(4) + 10, 8, "PRINT", sc::panelAccent(sc::kSignalCultRed));
    // The full stereo loop remains visible when playback is paused.
    sc::ui::drawDisplayGlass(vg, 12, 206, 200, 69);
    for (int channel = 0; channel < 2; channel++) {
        float y = 224 + 33 * channel;
        text(21, y, 10, channel ? "R" : "L", sc::gray(225));
        line(30, y, 206, y, .8f, sc::gray(83));
    }
    for (int i = 1; i < 8; i++)
        line(30 + 22 * i, 210, 30 + 22 * i, 271, .5f, sc::gray(49));
    if (source) {
        for (int i = 0; i < Tape::columns; ++i) {
            uint32_t value = source->envelope[i].load(std::memory_order_relaxed);
            for (int channel = 0; channel < 2; channel++, value >>= 16) {
                if (!(value & 65535))
                    continue;
                float y = 224 + 33 * channel;
                float upper = 14 * std::sqrt(float((value >> 8) & 255) / 255);
                float lower = 14 * std::sqrt(float(value & 255) / 255);
                line(30.5f + i, y - upper, 30.5f + i, y + lower, 1, mint);
            }
        }
    }
    for (int i = 1; i <= 3; i++) {
        float p = pos - (speed < 0 ? -1 : 1) * distances[i - 1];
        float x = 30 + (p - std::floor(p)) * 176;
        auto color = sc::displayAccent(headAccent(i - 1));
        float amount = level[i - 1];
        line(x, 210, x, 271, .75f + amount, nvgTransRGBAf(color, .15f + .85f * amount));
        // Stagger the flags so minimum spacing still shows all three.
        float y = 211.f + 29.5f * (i - 1);
        float radius = 1.7f + 1.5f * amount;
        disc(x, y, radius + .65f, sc::gray(16));
        disc(x, y, radius, color);
        if (amount <= 0)
            disc(x, y, 1.f, sc::gray(16));
    }
    float x = 30 + 176 * pos;
    line(x, 210, x, 271, 1.3f, sc::gray(250));
    if (clearing > 0)
        line(30, 241, 30 + 176 * unit(clearing), 241, 3, sc::displayAccent(sc::kSignalCultRed));
    // Center the keys under their labels, even when CV sides are swapped.
    for (int j = 0; j < 3; ++j) {
        float y = sc::ui::rowY(j) + 15;
        line(369, y, 407, y, 2, sc::panelGray(168, 72));
        if (level[j] > 0)
            line(369, y, 369 + 38 * level[j], y, 2, sc::panelAccent(headAccent(j)));
    }
    nvgRestore(vg);
}
