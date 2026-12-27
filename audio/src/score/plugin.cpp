#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include <sc/meter_menu.hpp>
#include <sc/rhythm_editor.hpp>
#include "language.hpp"
#include "diagnostics.hpp"
#include "examples.hpp"
#include "transport.hpp"
#include <map>
#include <filesystem>
#include <fstream>
#include <osdialog.h>
#include <mutex>
#include <memory>

#include "send.hpp"
namespace score {
using namespace rack;

// One writer and one reader. Each owns a private slot until the exchange.
template <class T> struct Mailbox {
    T slots[3]{};
    int writer = 0, reader = 1;
    std::atomic<int> middle{2};
    void send(const T& t) {
        slots[writer] = t;
        writer = middle.exchange(writer | 4, std::memory_order_acq_rel) & 3;
    }
    const T* receive() {
        if (!(middle.load(std::memory_order_acquire) & 4))
            return nullptr;
        reader = middle.exchange(reader, std::memory_order_acq_rel) & 3;
        return &slots[reader];
    }
};

enum Mode { Live, Demo, Loop, Follow, InputA, InputB };
constexpr const char* modes[] = {"Poly 1", "D-F-A demo", "Kept loop", "Receive", "Poly 2", "Poly 3"};
struct Routing {
    int mode = Live;
    int64_t source = -1, remote = -1;
};
struct Edit : Document, Routing {
    bool operator==(const Edit& e) const {
        return Document::operator==(e) && mode == e.mode && source == e.source && remote == e.remote;
    }
};
struct Config {
    Routing edit;
    Plan plan;
};
struct Frame {
    int64_t stamp = -1;
    Moment at;
    double tempo = 120;
    // A stalled source waits for its clock and keeps its place.
    bool playing = false, first = false, stalled = false;
    int hops = 0;
    Signal signal;
};
struct Score;
struct Network {
    // Rack holds its exclusive engine lock while adding/removing modules.
    // Audio reads only the preceding frame. No lookup through Engine in process().
    std::map<int64_t, Score*> modules;
    static std::shared_ptr<Network> join() {
        static std::mutex guard;
        static std::map<engine::Engine*, std::weak_ptr<Network>> networks;
        std::lock_guard<std::mutex> lock(guard);
        for (auto it = networks.begin(); it != networks.end();)
            if (it->second.expired())
                it = networks.erase(it);
            else
                ++it;
        auto& weak = networks[APP->engine];
        auto net = weak.lock();
        if (!net)
            weak = net = std::make_shared<Network>();
        return net;
    }
};

#include "io.hpp"
struct Score : sc::ModuleBase {
    enum { Run, Reset, MacroBase, Influence = MacroBase + 8, Keep = Influence + 8, NumParams };
    enum { Pitch, Gate, Vel, RunIn, ResetIn, CvIn, ClockIn, PhaseIn, CvBIn, CvCIn, CvDIn, TransIn, CaptureIn, MutateIn, FreezeIn, SectionIn, NextIn, MacroIn, NumIn = MacroIn + 8 };
    enum { PitchOut, GateOut, VelOut, CvOut, ClockOut, EopOut, PhraseOut, FormOut,
           PolyB, Cv2 = PolyB + 9, Trig1 = Cv2 + 3, RunOut = Trig1 + 4, ResetOut, EosOut, EoaOut, NumOut };
    enum Drive { Internal, Clocked, Phased, Received };
    std::shared_ptr<Network> net;
    Frame frames[2];
    Config active;
    Mailbox<Config> config;
    Mailbox<Take> playback, captured;
    Take kept, loop, latest;
    Recorder recorder;
    Player player;
    // GCC 13 fails to lower repeated aggregate temporaries for this array-heavy type.
    static constexpr Runtime initialRuntime{};
    Runtime runtime;
    Edit edit;
    std::string warning, draft;
    bool pending = false;
    unsigned revision = 0, initialization = 0;
    std::atomic<int64_t> position{0};
    std::atomic<int> clockRate{48000};
    int64_t tick = 0;
    ClockFollower clock;
    PhaseFollower ramp;
    double eopSpan = 32;
    int drive = Internal, eopKind = 0;
    int64_t eopTurn = 0;
    float eopLeft = 0;
    // Pulses per quarter note and the event behind EOP. Set from the menu.
    std::atomic<int> clockIn{1}, clockOut{1}, eopAt{0}, driven{Internal};
    sc::SchmittGate gates[voices], runGate, resetGate, clockGate;
    Notes live;
    bool running = false, wasReset = false;
    std::atomic<int> section{0};
    std::atomic<int> lanes{0}, held{0}, state{0}, events{0};
    std::atomic<float> level{0}, externalTempo{0};
    std::atomic<bool> clockHeld{false};
    // What each output lane played last. The studio draws it.
    struct Heard {
        std::atomic<float> pitch{0}, velocity{0};
        std::atomic<unsigned> attacks{0};
    } heard[voices];
    uint16_t sounding = 0;
    std::atomic<bool> hasIn{false}, hasOut{false};
    Packet<ExternalInputs> incoming[2];
    BankMeter monitor;
    MainFrame mainFrame, delayed;
    Outputs expansion;
    std::atomic<int> meters[8]{};
    std::atomic<float> nodeLevels[ports]{};
    bool delayedValid = false;
    int64_t previousFrame = -2, previousOut = -1;
    float pulse[12]{}, endSection = 0, endForm = 0, resetLeft = 0;
    bool high[12]{};
    int64_t lastTurn = 0;
    int lastPart = 0, sectionControl = -1;
    sc::SchmittGate capEdge, mutateEdge, nextEdge, freezeGate;
    std::atomic<bool> saveGesture{false};
    bool keepHigh = false;
    uint32_t variation = 0;
    sc::ui::CvModResult macro(int i) {
        return sc::ui::evaluateCvModulation(params[MacroBase+i].getValue(), params[Influence+i].getValue(),
            finite(inputs[MacroIn+i].getVoltage(), -10.f, 10.f), -10.f, 10.f, false);
    }
    int pulses = 1;
    bool clockConnected = false;
    std::atomic<bool> clockCableChanged{false};
    void onPortChange(const PortChangeEvent& e) override {
        sc::ModuleBase::onPortChange(e);
        if (e.type == engine::Port::INPUT && e.portId == ClockIn)
            clockCableChanged.store(true, std::memory_order_release);
    }
    std::atomic<bool> transport{false};
    Score() {

        Module::config(NumParams, NumIn, NumOut, 0);
        configSwitch(Run, 0, 1, 0, "Run", {"Stop", "Play"});
        configButton(Reset, "Reset");
        configButton(Keep, "Keep last gesture");
        leftExpander.producerMessage = &incoming[0];
        leftExpander.consumerMessage = &incoming[1];
        for (int i = 0; i < 8; ++i) {
            auto label = "Macro " + std::to_string(i + 1);
            configParam(Influence+i, -1.f, 1.f, 0.f, label + " influence", "%", 0.f, 100.f);
            configInput(MacroIn+i, label + " CV");
        }
        const char* labels[] = {"CV 2", "CV 3", "CV 4", "Transpose (1 V/oct)", "Keep last gesture",
                                "New variation", "Freeze position", "Section (0-10 V)", "Next section"};
        for (int i = 0; i < 9; ++i) configInput(CvBIn+i, labels[i]);
        for (int i = 0; i < 9; ++i)
            configOutput(PolyB+i, outputName(polyIndex(1+i/3)) +
                std::array<const char*,3>{" pitch", " gate", " velocity"}[i%3]);
        for (int i = 0; i < 3; ++i) configOutput(Cv2+i, outputName(cvIndex(i+1)));
        for (int i = 0; i < 4; ++i) configOutput(Trig1+i, outputName(trigIndex(i)));
        configOutput(RunOut, "Run gate");
        configOutput(ResetOut, "Reset trigger");
        configOutput(EosOut, "End of section");
        configOutput(EoaOut, "End of arrangement");
        for (int i = 0; i < 8; ++i)
            configParam(MacroBase + i, 0.f, 1.f, 1.f, "Macro " + std::to_string(i + 1), "%", 0.f, 100.f);
        for (int i = 0; i < NumParams; ++i)
            getParamQuantity(i)->randomizeEnabled = false;
        configInput(Pitch, "Poly 1 pitch (1 V/oct)");
        configInput(Gate, "Poly 1 gate");
        configInput(Vel, "Poly 1 velocity (0-10 V)");
        configInput(RunIn, "Run gate");
        configInput(ResetIn, "Reset");
        configInput(CvIn, "CV 1 (16 channels)");
        configInput(ClockIn, "Clock");
        configInput(PhaseIn, "Arrangement position (0-10 V for 0-100%)");
        configOutput(PitchOut, "Poly A pitch (1 V/oct)");
        configOutput(GateOut, "Poly A gate");
        configOutput(VelOut, "Poly A velocity");
        configOutput(CvOut, "CV 1 (0-10 V)");
        configOutput(ClockOut, "Clock");
        configOutput(EopOut, "End of phrase trigger");
        configOutput(PhraseOut, "Phrase position (0-10 V)");
        configOutput(FormOut, "Arrangement position (0-10 V)");
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        clearGraph();
    }
    void clearGraph() {
        edit.clearGraph();
        active.plan.compile(edit.graph);
    }
    void onAdd(const AddEvent&) override {
        net = Network::join();
        net->modules[id] = this;
    }
    void onRemove(const RemoveEvent&) override {
        if (net)
            net->modules.erase(id);
        net.reset();
    }
    void clear() {
        sectionControl = -1;
        variation = 0;
        std::fill_n(high, 12, false);
        std::fill_n(pulse, 12, 0.f);
        endSection = endForm = resetLeft = 0;
        live = {};
        for (auto& g : gates)
            g.reset();
        runtime = initialRuntime;
        recorder.reset();
        player = {};
        running = false;
        tick = 0;
        clock.restart();
        ramp.restart();
        eopLeft = 0;
    }
    void clearPlayback() {
        clear();
        frames[0] = frames[1] = Frame{};
        transport = false;
        held = 0;
        lanes = 0;
        for (auto& mask : meters) mask = 0;
        delayedValid = false;
        hasIn = false;
        hasOut = false;
        level = 0;
    }
    void onBypass(const BypassEvent&) override { clearPlayback(); }
    void onSampleRateChange(const SampleRateChangeEvent&) override { clear(); }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        setAccentIndex(sc::defaultAccentIndex(sc::ProductId::Audio));
        clearPlayback();
        // Unlike a transport restart, Initialize forgets the clock source and pending gestures.
        clock = {};
        drive = driven = Internal;
        pulses = 1;
        clockConnected = clockCableChanged = false;
        clockHeld = false;
        externalTempo = 0;
        eopSpan = 32;
        eopKind = eopTurn = lastTurn = lastPart = 0;
        wasReset = keepHigh = saveGesture = false;
        for (auto* gate : {&runGate, &resetGate, &clockGate, &capEdge, &mutateEdge, &nextEdge, &freezeGate})
            gate->reset();
        position = section = state = sounding = 0;
        for (auto& lane : heard) {
            lane.pitch = lane.velocity = 0;
            lane.attacks = 0;
        }
        for (auto& value : nodeLevels) value = 0;
        previousFrame = -2;
        previousOut = -1;
        mainFrame = delayed = {};
        expansion = {};
        std::fill_n(monitor.until, 8, 0);
        monitor.updates.send({});
        for (auto& output : outputs) output.clearVoltages();
        warning.clear();
        ++initialization;
        setClock({1, 1, 0});
        edit = {};
        draft.clear();
        pending = false;
        ++revision;
        active = {};
        clearGraph();
        kept = {};
        latest = {};
        loop = {};
        events = 0;
        config.receive();
        captured.receive();
        playback.receive();
    }
    bool apply(const Edit& next) {
        Config c;
        c.edit = next;
        if (auto msg = compileDocument(next, c.plan); !msg.empty()) {
            warning = msg;
            return false;
        }
        if (auto msg = validateProgram(next); !msg.empty()) {
            warning = msg;
            return false;
        }
        if (next.mode < Live || next.mode > InputB) {
            warning = "Invalid Score source";
            return false;
        }
        bool same = edit.graph == next.graph && edit.omn == next.omn && edit.tempo == next.tempo && edit.beat == next.beat && edit.swingUnit == next.swingUnit && edit.swing == next.swing &&
                    edit.meter == next.meter && edit.partMeter == next.partMeter && edit.sections == next.sections && edit.curves == next.curves &&
                    edit.mode == next.mode && edit.source == next.source && edit.remote == next.remote;
        edit = next;
        ++revision;
        if (!same)
            config.send(c);
        warning.clear();
        return true;
    }
    using ClockSettings = std::array<int, 3>;
    ClockSettings clockSettings() const { return {clockIn, clockOut, eopAt}; }
    void setClock(const ClockSettings& s) {
        clockIn = std::clamp(s[0], 1, 48);
        clockOut = std::clamp(s[1], 1, 48);
        eopAt = std::clamp(s[2], 0, 2);
    }
    void store(const Take& t) {
        kept = t;
        playback.send(t);
    }
    void keep() {
        if (auto t = captured.receive())
            latest = *t;
        if (!latest.size) {
            warning = "Release notes before Keep";
            return;
        }
        auto action = new history::ModuleChange;
        action->name = "Keep Score gesture";
        action->moduleId = id;
        action->oldModuleJ = toJson();
        store(latest);
        action->newModuleJ = toJson();
        APP->history->push(action);
        warning.clear();
    }
    json_t* dataToJson() override {
        auto root = sc::ModuleBase::dataToJson();
        auto& g = edit.graph;
        auto nodes = json_array();
        for (auto n : g.nodes)
            json_array_append_new(nodes, json_pack("[iiii]", n.op == Empty ? -1 : n.op, n.src, n.arg, n.aux));
        json_object_set_new(root, "graph", nodes);
        json_object_set_new(root, "settings",
                            json_pack("[iiiiI]", g.notes, g.cv, g.seed, edit.mode, json_int_t(edit.source)));
        json_object_set_new(root, "remote", json_integer(edit.remote));
        json_object_set_new(root, "schema", json_integer(4));
        json_object_set_new(root, "clock", json_pack("[iii]", clockIn.load(), clockOut.load(), eopAt.load()));
        auto coords = json_array(), labels = json_array();
        for (auto point : edit.pos)
            json_array_append_new(coords, json_pack("[ff]", double(point.x), double(point.y)));
        for (int i = 1; i <= slots; ++i)
            json_array_append_new(labels, json_string(edit.ids[i].c_str()));
        json_object_set_new(root, "positions", coords);
        json_object_set_new(root, "labels", labels);
        json_object_set_new(root, "program",
                            json_string((edit.textCode.empty() ? edit.print() : edit.textCode).c_str()));
        if (pending)
            json_object_set_new(root, "draft", json_string(draft.c_str()));
        auto notes = json_array();
        for (int i = 0; i < kept.size; ++i) {
            auto e = kept.events[i];
            auto row = json_pack("[iiiff]", e.start, e.end, e.lane, double(e.pitch), double(e.vel));
            if (e.slide)
                json_array_append_new(row, json_true());
            json_array_append_new(notes, row);
        }
        json_object_set_new(root, "take", json_pack("[iio]", kept.span, kept.rate, notes));
        return root;
    }
    void dataFromJson(json_t* root) override {
        Edit next;
        auto& g = next.graph;
        json_int_t source = -1;
        auto nodes = json_object_get(root, "graph");
        auto schema = json_integer_value(json_object_get(root, "schema"));
        if (schema < 1 || schema > 4 || (schema == 1 && json_array_size(nodes) != 6) ||
            json_unpack(json_object_get(root, "settings"), "[iiiiI]", &g.notes, &g.cv, &g.seed, &next.mode,
                        &source)) {
            warning = "Invalid document";
            return;
        }
        next.source = source;
        int in = 1, out = 1, eop = 0;
        if (json_unpack(json_object_get(root, "clock"), "[iii]", &in, &out, &eop))
            in = out = 1, eop = 0;
        if (auto r = json_object_get(root, "remote"))
            next.remote = json_integer_value(r);
        if (schema == 1) {
            for (int i = 0; i < 6; ++i) {
                auto& n = g.nodes[i];
                if (json_unpack(json_array_get(nodes, i), "[iii]", &n.op, &n.src, &n.arg) || n.op < 0 ||
                    n.op >= Omn) {
                    warning = "Invalid P3 node";
                    return;
                }
                if (n.src == 7)
                    n.src = bus;
            }
            if (g.cv == 7)
                g.cv = bus;
        } else {
            auto code = json_string_value(json_object_get(root, "program"));
            auto ids = json_object_get(root, "labels");
            auto coords = json_object_get(root, "positions");
            if (!code) {
                warning = "Missing score";
                return;
            }
            if (schema < 4 && std::string(code).find("poly-in") != std::string::npos) {
                warning = "Old poly-in numbers: migrate score";
                return;
            }
            for (int i = 1; i <= slots; ++i) {
                auto name = json_string_value(json_array_get(ids, i - 1));
                if (name)
                    next.ids[i] = name;
                // Schema 2 wrote the operation count of its build for an empty slot.
                auto op = json_integer_value(json_array_get(json_array_get(nodes, i - 1), 0));
                next.graph.nodes[i - 1].op = !name || op < 0 || (schema == 2 && op >= Latch) ? Empty : Held;
            }
            try {
                static_cast<Document&>(next) = Reader(next).read(code, true);
            } catch (const std::exception& e) {
                warning = e.what();
                return;
            }
            for (int i = 0; i < blocks; ++i) {
                double x, y;
                if (!json_unpack(json_array_get(coords, i), "[FF]", &x, &y) && std::abs(x) < 100000 &&
                    std::abs(y) < 100000)
                    next.pos[i] = {float(x), float(y)};
            }
        }
        auto savedDraft = json_string_value(json_object_get(root, "draft"));
        std::string nextDraft = savedDraft ? savedDraft : "";
        Take t;
        json_t* a = nullptr;
        if (json_unpack(json_object_get(root, "take"), "[iio]", &t.span, &t.rate, &a) || !json_is_array(a) ||
            json_array_size(a) > capacity) {
            warning = "Invalid take";
            return;
        }
        t.size = int(json_array_size(a));
        for (int i = 0; i < t.size; ++i) {
            auto& v = t.events[i];
            double p = 0, w = 0;
            if (json_unpack(json_array_get(a, i), "[iiiFF]", &v.start, &v.end, &v.lane, &p, &w)) {
                warning = "Invalid note";
                return;
            }
            v.slide = json_is_true(json_array_get(json_array_get(a, i), 5));
            v.pitch = float(p);
            v.vel = float(w);
        }
        if ((t.size || t.span) && !t.valid()) {
            warning = "Invalid take";
            return;
        }
        if (apply(next)) {
            sc::ModuleBase::dataFromJson(root);
            pending = savedDraft != nullptr;
            draft = std::move(nextDraft);
            setClock({in, out, eop});
            store(t);
        }
    }
    Notes sample(bool& fault) {
        int count = inputs[Pitch].getChannels(), ng = inputs[Gate].getChannels(),
            nv = inputs[Vel].getChannels();
        live.lanes = count;
        for (int i = 0; i < voices; ++i) {
            float p = inputs[Pitch].getVoltage(i);
            float gate = inputs[Gate].getVoltage(ng == 1 ? 0 : i);
            float vel = nv == 1 || i < nv ? inputs[Vel].getVoltage(nv == 1 ? 0 : i) : 8.f;
            bool usable = i < count && (ng == 1 || i < ng);
            if (usable && (!std::isfinite(p) || !std::isfinite(gate) || !std::isfinite(vel))) {
                usable = false;
                fault = true;
            }
            if (!usable) {
                gates[i].reset();
                live.mask &= ~(1 << i);
                live.down &= ~(1 << i);
                continue;
            }
            if (gates[i].process(gate)) {
                live.mask |= 1 << i;
                live.pitch[i] = std::clamp(p, -10.f, 10.f);
                live.velocity[i] = std::clamp(vel, 0.f, 10.f);
            }
            if (!gates[i].isHigh()) {
                live.mask &= ~(1 << i);
                live.down &= ~(1 << i);
            } else if (!(live.down & (1 << i))) {
                live.down |= 1 << i;
                live.pitch[i] = std::clamp(p, -10.f, 10.f);
                live.velocity[i] = std::clamp(vel, 0.f, 10.f);
            }
        }
        return live;
    }
    static float finite(float v, float lo, float hi) { return std::isfinite(v) ? std::clamp(v, lo, hi) : 0.f; }
    // Clock, end of phrase and both ramps share the position of the notes in this frame.
    void report(const Frame& f, float dt, int rate) {
        auto& plan = active.plan;
        if (!f.playing) {
            mainFrame.sync[0] = 0;
            mainFrame.sync[1] = 0;
            // Waiting for a clock is not the beginning. Hold the position.
            if (!f.stalled) {
                mainFrame.sync[2] = 0;
                mainFrame.sync[3] = 0;
            }
            eopLeft = 0;
            return;
        }
        const int kind = eopAt.load(std::memory_order_relaxed);
        const double span = f.signal.notes.span ? f.signal.notes.span : plan.meter.units();
        // Test the length that was running, so a change of phrase alone is not an end.
        auto turnOf = [&](double units) {
            if (kind == 0)
                return plan.turns(f.at.now, rate, units);
            int64_t turn = plan.turns(f.at.now, rate, plan.formUnits());
            return kind == 1 ? turn * 16 + plan.part(plan.barAt(f.at.now, rate)) : turn;
        };
        if (!f.first && kind == eopKind && turnOf(eopSpan) != eopTurn)
            eopLeft = .001f;
        eopTurn = turnOf(span);
        eopSpan = span;
        eopKind = kind;
        mainFrame.sync[1] = eopLeft > 0 ? 10.f : 0.f;
        eopLeft -= dt;
        double beats = double(f.at.now) * plan.tempo / (60. * rate) * clockOut;
        mainFrame.sync[0] = beats + 1e-9 - std::floor(beats + 1e-9) < .5 ? 10.f : 0.f;
        mainFrame.sync[2] = float(plan.phase(f.at.now, rate, span)) * 10;
        mainFrame.sync[3] = float(plan.phase(f.at.now, rate, plan.formUnits())) * 10;
    }
    void routeOutputs(const ProcessArgs& a, const Frame& f, bool frozen) {
        const auto& plan = active.plan;
        const auto& g = plan.graph;
        const float dt = a.sampleTime;
        auto& current = mainFrame;
        current.shift = expansion.shift = finite(inputs[TransIn].getVoltage(), -10, 10);
        if (!frozen) {
            for (int i = 0; i < polyCount; ++i) {
                const int src = g.route(polyIndex(i));
                auto& dest = i < 4 ? current.poly[i] : expansion.poly[i-4];
                const Notes empty{};
                const auto& n = f.playing && src >= 0 ? runtime.values[src].notes : empty;
                dest.play(n, f.first);
                if ((a.frame & 63) == 0) meters[i].store(n.mask, std::memory_order_relaxed);
            }
        }
        auto value = [&](int id) {
            return f.playing && id >= 0 ? finite(runtime.values[id].value, 0.f, 1.f) : 0.f;
        };
        for (int i = 0; i < valueCount; ++i) {
            auto& target = i < 4 ? static_cast<Outputs&>(current) : expansion;
            int k = i < 4 ? i : i - 4;
            if (!f.stalled) target.cv[k] = value(g.route(cvIndex(i))) * 10.f;
            const float v = value(g.route(trigIndex(i)));
            if (!high[i] && v >= .1f) pulse[i] = .001f;
            high[i] = v >= (high[i] ? .01f : .1f);
            if (!f.playing) pulse[i] = 0;
            target.trig[k] = pulse[i] > 0 ? 10.f : 0.f;
            if (pulse[i] > 0) pulse[i] -= dt;
        }
        if (f.playing) {
            int part = plan.part(plan.barAt(f.at.now, int(a.sampleRate)));
            int64_t turn = plan.turns(f.at.now, int(a.sampleRate), plan.formUnits());
            if (!f.first && turn != lastTurn) endForm = .001f;
            if (!f.first && (part != lastPart || turn != lastTurn)) endSection = .001f;
            lastTurn = turn;
            lastPart = part;
        } else endSection = endForm = 0;
        auto pulseOut = [dt](float& left) {
            if (left <= 0) return 0.f;
            left -= dt;
            return 10.f;
        };
        current.sync[4] = f.playing ? 10.f : 0.f;
        current.sync[5] = pulseOut(resetLeft);
        current.sync[6] = pulseOut(endSection);
        current.sync[7] = pulseOut(endForm);
        // Rack flips the receiving module's buffers between frames. Delay the local
        // jacks by that same frame only while an output expander is attached.
        auto* right = rightExpander.module;
        const bool linked = adjacent(right, outputModel);
        hasOut.store(linked, std::memory_order_relaxed);
        hasIn.store(adjacent(leftExpander.module, inputModel), std::memory_order_relaxed);
        if (linked) {
            auto& sink = right->leftExpander;
            auto& p = *static_cast<Packet<Outputs>*>(sink.producerMessage);
            p.frame = a.frame;
            p.source = id;
            p.data = expansion;
            sink.requestMessageFlip();
        }
        static const MainFrame silence{};
        const MainFrame& send = !linked ? current :
            delayedValid && previousFrame == a.frame-1 && previousOut == right->id ? delayed : silence;
        for (int i = 0; i < 4; ++i) {
            send.poly[i].write(&outputs[i ? PolyB + 3*(i-1) : PitchOut], send.shift);
            outputs[i ? Cv2+i-1 : CvOut].setVoltage(send.cv[i]);
            outputs[Trig1+i].setVoltage(send.trig[i]);
        }
        for (int i = 0; i < 8; ++i)
            outputs[i < 4 ? ClockOut+i : RunOut+i-4].setVoltage(send.sync[i]);
        monitor.sample(a,id,4,&send,nullptr,send.sync);
        if (linked) delayed = current;
        previousOut = linked ? right->id : -1;
        previousFrame = a.frame;
        delayedValid = linked;
    }
    void process(const ProcessArgs& a) override {
        if (auto c = config.receive()) {
            if (c->edit.mode != active.edit.mode && c->edit.mode == Loop)
                player = {};
            if ((c->edit.mode == Follow) != (active.edit.mode == Follow) || c->edit.source != active.edit.source)
                clear();
            else
                runtime.adopt(active.plan, c->plan, c->edit.mode != active.edit.mode);
            if (c->plan.tempo != active.plan.tempo || c->plan.formUnits() != active.plan.formUnits()) {
                if (drive == Internal && c->plan.tempo > 0 && active.plan.tempo > 0)
                    tick = int64_t(std::llround(double(tick) * active.plan.tempo / c->plan.tempo));
                clock.rebase();
                ramp.rebase();
            }
            active = *c;
        }
        if (auto t = playback.receive()) {
            loop = *t;
            player = {};
            if (active.edit.mode == Loop)
                clear();
        }
        int rate = int(a.sampleRate);
        auto& ed = active.edit;
        bool play = params[Run].getValue() > .5f;
        if (inputs[RunIn].isConnected()) {
            runGate.process(inputs[RunIn]);
            play = runGate.isHigh();
        } else
            runGate.reset();
        bool reset = params[Reset].getValue() > .5f;
        bool restart = resetGate.process(inputs[ResetIn]) || (reset && !wasReset);
        wasReset = reset;
        const bool keepButton = params[Keep].getValue() > .5f;
        if (capEdge.process(inputs[CaptureIn]) || (keepButton && !keepHigh)) saveGesture = true;
        keepHigh = keepButton;
        bool mutate = mutateEdge.process(inputs[MutateIn]);
        bool nextPart = nextEdge.process(inputs[NextIn]);
        freezeGate.process(inputs[FreezeIn].getNormalVoltage(0.f));
        Signal input;
        Moment at;
        int status = 0, hops = 0;
        const bool connected = inputs[ClockIn].isConnected();
        const int ppqn = clockIn.load(std::memory_order_relaxed);
        const bool newCable = clockCableChanged.load(std::memory_order_acquire) || connected != clockConnected;
        const bool newClock = newCable || pulses != ppqn;
        if (newClock) {
            clock.forgetSource();
            if (newCable) {
                clockCableChanged.store(false, std::memory_order_relaxed);
                clockGate.reset();
            }
            clockConnected = connected;
            pulses = ppqn;
        }
        clock.listen(clockGate.process(inputs[ClockIn]), a.sampleTime);
        int source = ed.mode == Follow ? Received
                     : inputs[PhaseIn].isConnected() ? Phased
                     : inputs[ClockIn].isConnected() ? Clocked
                                                     : Internal;
        // Positions counted at another pulse rate are meaningless, so start over.
        if (source != drive || (source == Clocked && newClock)) {
            drive = source;
            clear();
        }
        bool stalled = false;
        if (ed.mode == Follow) {
            auto it = net->modules.find(ed.source);
            const Frame* prev = it == net->modules.end() ? nullptr : &it->second->frames[(a.frame + 1) & 1];
            if (!prev || prev->stamp < 0 || prev->stamp != a.frame - 1) {
                play = false;
                status = 1;
            } else if (prev->hops >= 15) {
                play = false;
                status = 5;
            } else {
                play = prev->playing;
                stalled = prev->stalled;
                restart = prev->first && play;
                at = convert(prev->at, prev->tempo, active.plan.tempo);
                input = prev->signal;
                hops = prev->hops + 1;
            }
        }
        // This second, explicitly delayed CV edge never carries a clock or notes.
        if (ed.remote >= 0) {
            auto it = net->modules.find(ed.remote);
            const Frame* prev = it == net->modules.end() ? nullptr : &it->second->frames[(a.frame + 1) & 1];
            input.value = 0;
            if (!prev || prev->stamp < 0 || prev->stamp != a.frame - 1)
                status = 1;
            else if (prev->playing)
                input.value = prev->signal.value;
        }
        if (ed.mode == Loop && !loop.size) status = 2;
        if (restart || (!play && running && !stalled))
            clear();
        if (mutate) ++variation;
        if (restart) resetLeft = .001f;
        if (play && drive == Internal && active.plan.sections) {
            auto& plan = active.plan;
            int select = inputs[SectionIn].isConnected() ?
                std::min(plan.sections - 1, int(finite(inputs[SectionIn].getVoltage(), 0, 10)*.1f*plan.sections)) : -1;
            if (nextPart || (select >= 0 && select != sectionControl)) {
                int target = nextPart ? (plan.part(plan.barAt(tick, rate)) + 1) % plan.sections : select;
                tick = target ? framesAt(plan.boundaries[target]/8., plan.tempo, rate) : 0;
            }
            sectionControl = select;
        }
        const bool wanted = play;
        if (play && drive == Internal)
            at = {tick - 1, tick, tick + 1};
        else if (play && drive == Clocked)
            play = clock.step(pulses, active.plan.tempo, rate, at);
        else if (play && drive == Phased)
            ramp.step(finite(inputs[PhaseIn].getVoltage(), 0.f, 10.f) * .1, active.plan.formUnits(),
                      active.plan.tempo, rate, at);
        if (wanted && !play && drive == Clocked)
            status = 6;
        stalled = stalled || (wanted && !play && running);
        const bool freeze = play && freezeGate.isHigh() && running && !restart;
        if (freeze) {
            auto now = frames[(a.frame+1)&1].at.now;
            at = {now,now,now};
        }
        Frame& f = frames[a.frame & 1];
        f = {};
        f.stamp = a.frame;
        f.playing = play;
        f.at = at;
        f.tempo = active.plan.tempo;
        f.first = play && !running;
        f.stalled = stalled;
        f.hops = hops;
        if (freeze) {
            f.signal = frames[(a.frame+1)&1].signal;
            f.signal.notes.onset = 0;
        } else if (play) {
            tick = at.now;
            bool fault = false;
            auto& packet = *static_cast<Packet<ExternalInputs>*>(leftExpander.consumerMessage);
            auto* left = leftExpander.module;
            const auto* ext = adjacent(left,inputModel) && packet.current(a.frame,left->id) ? &packet.data : nullptr;
            if (ed.mode == InputA || ed.mode == InputB) {
                if (ext)
                    input.notes = ext->poly[ed.mode - InputA];
                else
                    status = 1;
            }
            auto local = sample(fault);
            if (ed.mode == Live)
                input.notes = local;
            // Direct physical reads include gates held across start/reset, without
            // fabricating a new onset on the performance source.
            local.mask = local.harmony();
            if (ed.mode == Demo)
                input.notes = demo(tick, rate);
            if (ed.mode == Loop && loop.size)
                input.notes = player.at(loop, tick, rate);
            if (recorder.step(input.notes, rate)) {
                captured.send(recorder.take);
                events = recorder.take.size;
            }
            if (recorder.overflow)
                status = 3;
            if (fault)
                status = 4;
            float macros[8];
            for (int i = 0; i < 8; ++i)
                macros[i] = macro(i).liveNorm;
            float cvs[voices]{};
            for (int i = 0; i < inputs[CvIn].getChannels(); ++i)
                cvs[i] = finite(inputs[CvIn].getVoltage(i), -10.f, 10.f) * .1f;
            float extra[3*voices]{};
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < inputs[CvBIn+j].getChannels(); ++i)
                    extra[j*voices+i] = finite(inputs[CvBIn+j].getVoltage(i), -10, 10)*.1f;
            int seed = active.plan.graph.seed;
            active.plan.graph.seed = int(unsigned(seed) + variation);
            f.signal = runtime.step(active.plan, input, at, rate, macros, cvs, ext, extra, &local, clockGate.isHigh());
            active.plan.graph.seed = seed;
            running = true;
            tick = at.now + 1;
        }
        report(f, a.sampleTime, rate);
        auto& n = f.signal.notes;
        for (unsigned rise = n.mask & (~sounding | n.onset), k = 0; rise; rise >>= 1, ++k)
            if (rise & 1) {
                heard[k].pitch.store(n.pitch[k], std::memory_order_relaxed);
                heard[k].velocity.store(n.velocity[k], std::memory_order_relaxed);
                heard[k].attacks.store(heard[k].attacks.load(std::memory_order_relaxed) + 1, std::memory_order_release);
            }
        sounding = n.mask;
        routeOutputs(a, f, freeze);
        if ((a.frame & 127) == 0) {
            for (int i = 1; i <= slots; ++i) {
                if (!active.plan.reached[i]) continue;
                auto& signal = runtime.values[i];
                float reading = active.plan.graph.type(i) == Poly ? float(signal.notes.count()) : 10.f*signal.value;
                nodeLevels[i].store(play ? reading : 0.f, std::memory_order_relaxed);
            }
            section = active.plan.part(active.plan.barAt(tick ? tick - 1 : 0, rate));
            position = tick;
            externalTempo = clock.period > 0 ? float(60. / (clock.period * pulses)) : 0.f;
            clockHeld = stalled && clock.count > 0;
            driven = drive;
            clockRate = rate;
            lanes = n.mask;
            held = n.count();
            level = outputs[CvOut].getVoltage() * .1f;
            transport = play;
            state = status;
        }
    }
};
#include "panel.hpp"
} // namespace score
void registerScore(rack::Plugin* p) {
    using namespace score;
    p->addModel(mainModel = rack::createModel<Score, Panel>("Score"));
    p->addModel(inputModel = rack::createModel<ScoreIn, InPanel>("ScoreIn"));
    p->addModel(outputModel = rack::createModel<ScoreOut, OutPanel>("ScoreOut"));
}
