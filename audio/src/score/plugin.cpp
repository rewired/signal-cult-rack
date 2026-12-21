#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include "language.hpp"
#include <map>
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

enum Mode { Live, Demo, Loop, Follow };
constexpr const char* modes[] = {"Local poly", "D-F-A demo", "Kept loop", "Receive"};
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
    int64_t stamp = -1, time = 0;
    bool playing = false;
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

struct Score : sc::ModuleBase {
    enum { Run, Reset, MacroBase, NumParams = MacroBase + 8 };
    enum { Pitch, Gate, Vel, RunIn, ResetIn, NumIn };
    enum { PitchOut, GateOut, VelOut, CvOut, NumOut };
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
    unsigned revision = 0;
    std::atomic<int64_t> position{0};
    std::atomic<int> clockRate{48000};
    int64_t tick = 0;
    sc::SchmittGate gates[voices], runGate, resetGate;
    Notes live;
    bool running = false, wasReset = false;
    std::atomic<int> section{0};
    std::atomic<int> lanes{0}, held{0}, state{0}, events{0};
    std::atomic<float> level{0};
    std::atomic<bool> transport{false};
    Score() {

        Module::config(NumParams, NumIn, NumOut, 0);
        configSwitch(Run, 0, 1, 0, "Run", {"Stop", "Play"});
        configButton(Reset, "Reset");
        for (int i = 0; i < 8; ++i)
            configParam(MacroBase + i, 0.f, 1.f, 1.f, "Macro " + std::to_string(i + 1), "%", 0.f, 100.f);
        for (int i = 0; i < NumParams; ++i)
            getParamQuantity(i)->randomizeEnabled = false;
        configInput(Pitch, "Pitch (1 V/oct)");
        configInput(Gate, "Gate");
        configInput(Vel, "Velocity (0-10 V)");
        configInput(RunIn, "Run gate");
        configInput(ResetIn, "Reset");
        configOutput(PitchOut, "Pitch (1 V/oct)");
        configOutput(GateOut, "Gate");
        configOutput(VelOut, "Velocity");
        configOutput(CvOut, "Graph value (0-10 V)");
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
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
        live = {};
        for (auto& g : gates)
            g.reset();
        runtime = initialRuntime;
        recorder.reset();
        player = {};
        running = false;
        tick = 0;
    }
    void onBypass(const BypassEvent&) override {
        clear();
        frames[0] = frames[1] = Frame{};
        transport = false;
        held = 0;
        lanes = 0;
        level = 0;
    }
    void onSampleRateChange(const SampleRateChangeEvent&) override { clear(); }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        clear();
        edit = {};
        draft.clear();
        pending = false;
        ++revision;
        active = {};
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
        if (next.mode < Live || next.mode > Follow)
            return false;
        bool same = edit.graph == next.graph && edit.omn == next.omn && edit.tempo == next.tempo &&
                    edit.sections == next.sections && edit.curves == next.curves &&
                    edit.mode == next.mode && edit.source == next.source && edit.remote == next.remote;
        edit = next;
        ++revision;
        if (!same)
            config.send(c);
        warning.clear();
        return true;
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
            json_array_append_new(nodes, json_pack("[iiii]", n.op, n.src, n.arg, n.aux));
        json_object_set_new(root, "graph", nodes);
        json_object_set_new(root, "settings",
                            json_pack("[iiiiI]", g.notes, g.cv, g.seed, edit.mode, json_int_t(edit.source)));
        json_object_set_new(root, "remote", json_integer(edit.remote));
        json_object_set_new(root, "schema", json_integer(2));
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
            json_array_append_new(
                notes, json_pack("[iiiff]", e.start, e.end, e.lane, double(e.pitch), double(e.vel)));
        }
        json_object_set_new(root, "take", json_pack("[iio]", kept.span, kept.rate, notes));
        return root;
    }
    void dataFromJson(json_t* root) override {
        sc::ModuleBase::dataFromJson(root);
        Edit next;
        auto& g = next.graph;
        json_int_t source = -1;
        auto nodes = json_object_get(root, "graph");
        auto schema = json_integer_value(json_object_get(root, "schema"));
        if ((schema != 1 && schema != 2) || (schema == 1 && json_array_size(nodes) != 6) ||
            json_unpack(json_object_get(root, "settings"), "[iiiiI]", &g.notes, &g.cv, &g.seed, &next.mode,
                        &source)) {
            warning = "Invalid document";
            return;
        }
        next.source = source;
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
            for (int i = 1; i <= slots; ++i) {
                auto name = json_string_value(json_array_get(ids, i - 1));
                if (name)
                    next.ids[i] = name;
                next.graph.nodes[i - 1].op =
                    !name || json_integer_value(json_array_get(json_array_get(nodes, i - 1), 0)) == Empty
                        ? Empty
                        : Held;
            }
            try {
                static_cast<Document&>(next) = Reader(next).read(code);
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
        pending = savedDraft;
        draft = savedDraft ? savedDraft : "";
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
            v.pitch = float(p);
            v.vel = float(w);
        }
        if ((t.size || t.span) && !t.valid()) {
            warning = "Invalid take";
            return;
        }
        if (apply(next))
            store(t);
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
                continue;
            }
            if (gates[i].process(gate)) {
                live.mask |= 1 << i;
                live.pitch[i] = std::clamp(p, -10.f, 10.f);
                live.velocity[i] = std::clamp(vel, 0.f, 10.f);
            }
            if (!gates[i].isHigh())
                live.mask &= ~(1 << i);
        }
        return live;
    }
    void process(const ProcessArgs& a) override {
        if (auto c = config.receive()) {
            if (c->edit.mode != active.edit.mode || c->edit.source != active.edit.source)
                clear();
            else
                runtime = initialRuntime;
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
        Signal input;
        int status = 0, hops = 0;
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
                restart = prev->time == 0 && play;
                tick = prev->time;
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
        if (ed.mode == Loop && !loop.size) {
            play = false;
            status = 2;
        }
        if (restart || (!play && running))
            clear();
        Frame& f = frames[a.frame & 1];
        f = {};
        f.stamp = a.frame;
        f.playing = play;
        f.time = tick;
        f.hops = hops;
        if (play) {
            running = true;
            bool fault = false;
            if (ed.mode == Live)
                input.notes = sample(fault);
            if (ed.mode == Demo)
                input.notes = demo(tick, rate);
            if (ed.mode == Loop)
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
                macros[i] = params[MacroBase + i].getValue();
            f.signal = runtime.step(active.plan, input, tick, rate, macros);
            ++tick;
        }
        auto& n = f.signal.notes;
        int count = std::max(1, n.lanes);
        for (int port = 0; port < 3; ++port)
            outputs[port].setChannels(count);
        for (int i = 0; i < count; ++i) {
            outputs[PitchOut].setVoltage(n.pitch[i], i);
            outputs[GateOut].setVoltage((n.mask & (1 << i)) ? 10.f : 0.f, i);
            outputs[VelOut].setVoltage(n.velocity[i], i);
        }
        outputs[CvOut].setVoltage(f.signal.value * 10);
        if ((a.frame & 127) == 0) {
            section = active.plan.part(active.plan.barAt(tick ? tick - 1 : 0, rate));
            position = tick;
            clockRate = rate;
            lanes = n.mask;
            held = n.count();
            level = f.signal.value;
            transport = play;
            state = status;
        }
    }
};
#include "panel.hpp"
} // namespace score
void registerScore(rack::Plugin* p) {
    p->addModel(rack::createModel<score::Score, score::Panel>("Score"));
}
