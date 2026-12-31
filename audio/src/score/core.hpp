#pragma once
#include <algorithm>
#include <array>
#include "../shared/arp.hpp"
#include "../../../shared/kit/cpp/include/sc/meter.hpp"
#include "../../../shared/kit/cpp/include/sc/rhythm.hpp"
#include <cmath>
#include <cstdint>

namespace score {
constexpr int voices = 16, capacity = 256;
// Three neighbouring positions in frames at the written tempo. An external clock can repeat or skip some.
struct Moment {
    int64_t last = -1, now = 0, next = 1;
    bool backward = false;
};
struct Notes {
    double span = 0; // Length of the phrase behind these notes in OMN units, zero for live input.
    // Attacks behind a written phrase since the start, -1 for live input.
    int64_t order = -1;
    int lanes = 0;
    // onset marks every attack, slide those that continue an open gate on purpose, marc the accents.
    uint16_t mask = 0, onset = 0, marc = 0, slide = 0;
    // Keys that were already down at the start or a reset. They are no attacks, but they are harmony.
    uint16_t down = 0;
    uint16_t harmony() const { return mask | down; }
    float pitch[voices]{}, velocity[voices]{};
    int count() const {
        int n = 0;
        for (unsigned bits = mask; bits; bits &= bits - 1)
            ++n;
        return n;
    }
};
inline Notes demo(int64_t frame, int rate) {
    Notes n;
    n.lanes = 3;
    int pos = frame % (rate * 2);
    n.mask = (pos < rate ? 1 : 0) | (pos < rate / 4 ? 2 : 0) | (pos < rate / 2 ? 4 : 0);
    n.pitch[0] = 2.f / 12;
    n.pitch[1] = 5.f / 12;
    n.pitch[2] = 9.f / 12;
    n.velocity[0] = 8;
    n.velocity[1] = 5;
    n.velocity[2] = 7;
    return n;
}
struct Event {
    int start = 0, end = 0, lane = 0;
    float pitch = 0, vel = 0;
    bool slide = false;
};
struct Take {
    std::array<Event, capacity> events{};
    int size = 0, span = 0, rate = 48000;
    bool valid() const {
        if (size < 1 || size > capacity || rate < 1000 || rate > 1000000 || span < 2 || span > rate * 61)
            return false;
        int ends[voices]{};
        for (int i = 0; i < size; ++i) {
            auto e = events[i];
            if (e.lane < 0 || e.lane >= voices || e.start < ends[e.lane] || e.end <= e.start ||
                e.end >= span || (i && e.start < events[i - 1].start) || !std::isfinite(e.pitch) ||
                std::abs(e.pitch) > 10 || !std::isfinite(e.vel) || e.vel < 0 || e.vel > 10)
                return false;
            ends[e.lane] = e.end;
        }
        return true;
    }
};
// Capture one gesture, retaining separate lanes even for unisons.
struct Recorder {
    Take take;
    int active[voices]{}, elapsed = 0;
    uint16_t prev = 0;
    bool overflow = false;
    void reset() {
        prev = 0;
        elapsed = 0;
        take.size = take.span = 0;
        overflow = false;
    }
    bool step(const Notes& n, int rate) {
        if (!prev && !n.mask)
            return false;
        if (!prev) {
            reset();
            take.rate = rate;
        }
        if (elapsed >= 60 * rate || take.rate != rate)
            overflow = true;
        for (int k = 0; k < voices && !overflow; ++k) {
            int bit = 1 << k;
            const bool retrigger = (prev & n.mask & n.onset & bit) != 0;
            if (!retrigger && !((prev ^ n.mask) & bit))
                continue;
            if (prev & bit)
                take.events[active[k]].end = elapsed;
            if (n.mask & bit) {
                if (take.size == capacity) {
                    overflow = true;
                    break;
                }
                active[k] = take.size;
                take.events[take.size++] = {elapsed, 0, k, n.pitch[k], n.velocity[k],
                                            retrigger && (n.slide & bit)};
            }
        }
        prev = n.mask;
        if (overflow)
            return false;
        if (!n.mask) {
            take.span = elapsed + std::max(1, rate / 2);
            return true;
        }
        ++elapsed;
        return false;
    }
};
struct Player {
    int cursor = 0, last = -1, ends[voices]{};
    int eventId[voices]{};
    Notes state;
    Notes at(const Take& t, int64_t frame, int rate) {
        if (!t.span)
            return {};
        int pos = int((frame * int64_t(t.rate) / rate) % t.span);
        const bool backwards = pos < last;
        const auto previousMask = state.mask;
        state.onset = state.slide = 0;
        if (backwards) {
            cursor = 0;
            state = {};
        }
        last = pos;
        while (cursor < t.size && t.events[cursor].start <= pos) {
            auto e = t.events[cursor++];
            state.lanes = std::max(state.lanes, e.lane + 1);
            state.mask |= 1 << e.lane;
            state.pitch[e.lane] = e.pitch;
            state.velocity[e.lane] = e.vel;
            ends[e.lane] = e.end;
            if (pos < e.end) {
                const int bit = 1 << e.lane;
                if (!(previousMask & bit) || eventId[e.lane] != cursor) {
                    state.onset |= bit;
                    if ((previousMask & bit) && (backwards ? t.events[eventId[e.lane] - 1].slide : e.slide))
                        state.slide |= bit;
                }
                eventId[e.lane] = cursor;
            }
        }
        for (int i = 0; i < state.lanes; ++i)
            if (ends[i] <= pos)
                state.mask &= ~(1 << i);
        return state;
    }
};

enum Type { Poly, Value };
enum Op {
    Held,
    Transpose,
    Chance,
    Count,
    Divide,
    Clamp,
    Delay,
    Invert,
    Omn,
    Reverse,
    SumCV,
    ProductCV,
    ShiftCV,
    Curve,
    Section,
    Macro,
    Latch,
    Key,
    Fit,
    Arp,
    Weave,
    Mutate,
    Stutter,
    During,
    Mix,
    Level,
    Flash,
    Accents,
    Cv,
    Phase,
    Form,
    PolyInput, GateInput, ClockInput,
    OpCount,
    Empty = OpCount
};
constexpr const char* names[] = {"Held",       "Transpose",   "Chance %", "Count", "Divide",
                                 "Clamp 0..1", "Delay +1",    "1 - x",    "OMN",   "Reverse",
                                 "Add CV",     "Multiply CV", "Pitch CV", "Curve", "Section", "Macro",
                                 "Latch",      "Key",         "Fit",      "Arp",   "Weave",
                                 "Mutate",     "Stutter",     "During",   "Mix",   "Level",
                                 "Flash",      "Accents",     "CV In",    "Phase", "Form", "Poly In", "Gate In", "Clock", "Empty"};
constexpr int slots = 24, bus = slots + 1, ports = bus + 1;
struct Arpeggio {
    static constexpr int Written = -1, Custom = 16;
    int mode = Written, octaves = 1, offset = 0, length = 0;
    std::array<uint8_t, 16> steps{};
    bool operator==(const Arpeggio& a) const {
        return mode == a.mode && octaves == a.octaves && offset == a.offset && length == a.length && steps == a.steps;
    }
    bool valid() const {
        if (mode < Written || mode > Custom || octaves < 1 || octaves > 3 || offset < 0 || offset > 15)
            return false;
        if (mode != Custom) return length == 0;
        if (length < 1 || length > 16) return false;
        for (int i = 0; i < length; ++i)
            if (!steps[i] || steps[i] > 9) return false;
        return true;
    }
    int index(int step, int chord, unsigned seed) const {
        const int n = chord * octaves;
        if (n <= 1) return 0;
        int j = step + offset;
        if (mode == Custom && length) return (steps[j % length] - 1) % n;
        return scarp::arpIndex(mode, j, n, seed);
    }
};
struct Node {
    int op = Empty, src = -1, arg = 0, aux = -1, channel = 1;
    Arpeggio arp{};
    int localMeter = 0;
    bool source() const {
        return op == Omn || op == Curve || op == Section || op == Macro || op == Form || op == ClockInput || signalInput();
    }
    bool paired() const {
        return op == Latch || op == Key || op == Fit || op == Arp || op == Weave || op == During || op == Mix;
    }
    bool dual() const {
        return op == SumCV || op == ProductCV || op == ShiftCV || op == Mutate || op == Stutter || paired();
    }
    bool optional() const { return op == Latch || op == During; }
    bool signalInput() const { return op == Cv || op == PolyInput || op == GateInput; }
    bool requiresInputBank() const {
        return op == GateInput || (op == PolyInput && arg > 1) || (op == Cv && arg > 4);
    }
    bool numbered() const {
        return op == Divide || op == Chance || op == Transpose || op == Macro || op == Mutate || op == Flash ||
               signalInput();
    }
    int least() const {
        return op == Divide || op == Macro || op == Mutate || op == Flash || signalInput() ? 1 : op == Chance ? 0 : -48;
    }
    int most() const { return op == Macro || op == GateInput ? 8 : op == PolyInput ? 3 : op == Cv ? 12 : op == Mutate ? 64 : 100; }
    Type type() const {
        return op == PolyInput || op < Count || op == Omn || op == Reverse || op == ShiftCV || (op >= Latch && op <= Mix) ? Poly
                                                                                                      : Value;
    }
    Type input() const { return op <= Count || op == Reverse || op == ShiftCV || op >= Latch ? Poly : Value; }
    Type second() const { return paired() ? Poly : Value; }
    bool operator==(const Node& n) const {
        return op == n.op && src == n.src && arg == n.arg && aux == n.aux && channel == n.channel && arp == n.arp && localMeter == n.localMeter;
    }
};
// Endpoints 0 and 1 retain the original graph and saved position IDs.
constexpr int polyCount = 8, valueCount = 12, endpoints = 32;
constexpr int polyIndex(int n) { return n == 0 ? 0 : n + 1; }
constexpr int cvIndex(int n) { return n == 0 ? 1 : 8 + n; }
constexpr int trigIndex(int n) { return 20 + n; }
constexpr bool noteEndpoint(int i) { return i != 1 && i <= 8; }
struct Graph {
    // IDs 0 = note inlet, 1..24 = stable slots, 25 = remote value.
    std::array<Node, slots> nodes{
        {{Held, 0, 0}, {Count, 1, 0}, {Divide, 2, 3}, {Clamp, 3, 0}, {Transpose, 1, 0}}};
    int notes = 5, cv = 4, seed = 1984;
    std::array<int, endpoints - 2> extra = [] {
        std::array<int, endpoints - 2> a{};
        a.fill(-1);
        return a;
    }();
    int& route(int i) { return i == 0 ? notes : i == 1 ? cv : extra[i - 2]; }
    int route(int i) const { return i == 0 ? notes : i == 1 ? cv : extra[i - 2]; }
    Type type(int id) const { return id == 0 ? Poly : id == bus ? Value : nodes[id - 1].type(); }
    bool operator==(const Graph& g) const {
        return nodes == g.nodes && notes == g.notes && cv == g.cv && extra == g.extra && seed == g.seed;
    }
};
// A beat is eight units. Each onset group shares one duration and a velocity.
struct Group {
    double end = 0;
    int accent = 0;
    int count = 0;
    int8_t pitch[voices]{};
    int velocity = 65;
    int rank = 0; // Attacks before this group in its phrase.
    bool shortGate = false, legato = false, tremolo = false, marcato = false;
};
struct Phrase {
    int first = 0, size = 0;
    double span = 0;
    int attacks = 0, written = 0;
    int localMeter = 0; // Effective cycle, including transformations of written phrases.
};
struct Envelope {
    int count = 0;
    std::array<int, 16> bars{};
    std::array<float, 16> levels{};
    bool operator==(const Envelope& b) const {
        return count == b.count && bars == b.bars && levels == b.levels;
    }
    float at(double bar) const {
        if (!count)
            return 0;
        for (int i = 1; i < count; ++i)
            if (bar < bars[i]) {
                double mix = (bar - bars[i - 1]) / (bars[i] - bars[i - 1]);
                return levels[i - 1] + mix * (levels[i] - levels[i - 1]);
            }
        return levels[count - 1];
    }
};
struct Plan {
    sc::Meter meter{}, signatures[16]{};
    int boundaries[17]{};
    struct Point { sc::Meter signature; int64_t bar, place; };
    Point locate(int64_t u) const {
        if (!sections) return {meter,u/meter.units(),u%meter.units()};
        const int length = boundaries[sections];
        int pos = int(u % length), i = 0;
        while (i+1 < sections && pos >= boundaries[i+1]) ++i;
        int local = pos-boundaries[i], width = signatures[i].units();
        return {signatures[i],u/length*ends[sections-1]+(i ? ends[i-1] : 0)+local/width,local%width};
    }
    int grid(int u) const {
        auto p = locate(u);
        return !p.place ? 2 : p.signature.group(int(p.place/2)) ? 1 : 0;
    }
    // Sections with the same name share the index of the first one.
    int sections = 0, ends[16]{}, name[16]{};
    Envelope curves[ports]{};
    int swing = 50, swingUnit = 2, width[ports]{};
    double cycle[ports]{};
    // The arrangement, or the longest phrase behind the note output without sections.
    double formUnits() const {
        double own = 0;
        for (int i = 0; i < polyCount; ++i) {
            int id = graph.route(polyIndex(i));
            if (id >= 0) own = std::max(own, cycle[id]);
        }
        return sections ? boundaries[sections] : meter != sc::Meter{} ? meter.units() : own ? own : meter.units();
    }
    // Unswung position from 0 to just below 1.
    double phase(int64_t frame, int rate, double units) const {
        const double length = rate * 60. * units;
        return std::fmod(frame * tempo * 8, length) / length;
    }
    int64_t turns(int64_t frame, int rate, double units) const {
        return frame * tempo * 8 / (int64_t(rate) * 60 * units);
    }
    // Position in OMN units times 60 * rate. Swing delays the second sixteenth of each eighth.
    int64_t clock(int64_t frame, int rate) const {
        int64_t raw = frame * tempo * 8;
        if (swing == 50 || raw <= 0)
            return raw;
        const int64_t step = int64_t(rate) * 60 * swingUnit, pair = step * 2, late = pair * swing / 100;
        int64_t x = raw % pair;
        return raw - x + (x < late ? x * step / late : step + (x - late) * step / (pair - late));
    }
    double barAt(int64_t frame, int rate) const {
        const int64_t scale = int64_t(rate)*60;
        int64_t raw = frame*tempo*8;
        auto p = locate(raw/scale);
        return double(p.bar % (sections ? ends[sections-1] : 1)) +
            (p.place + double(raw%scale)/scale)/p.signature.units();
    }
    int part(double bar) const {
        int i = 0;
        while (i + 1 < sections && bar >= ends[i])
            ++i;
        return i;
    }
    Graph graph;
    int order[slots]{}, length = 0;
    // The part of the order that reaches an output. Everything else rests.
    int live[slots]{}, liveCount = 0;
    bool reached[ports]{};
    double tempo = 120;
    Group groups[capacity]{};
    int used = 0;
    Phrase phrases[ports]{};
    const char* compile(const Graph& g) {
        auto valid = [&](int i) {
            return i == -1 || i == 0 || i == bus || (i > 0 && i <= slots && g.nodes[i - 1].op != Empty);
        };
        for (int i = 0; i < endpoints; ++i) {
            const int id = g.route(i);
            if (!valid(id)) return "Missing output source";
            if (id >= 0 && g.type(id) != (noteEndpoint(i) ? Poly : Value)) return "Wrong output type";
        }
        int expected = 0;
        for (auto n : g.nodes) {
            if (n.op == Empty)
                continue;
            ++expected;
            if (n.op < 0 || n.op >= OpCount || !valid(n.src) || n.arg < -48 || n.arg > 100 ||
                n.channel < 1 || n.channel > (n.op == Cv ? voices : 1) ||
                (n.op == Arp && !n.arp.valid()) ||
                (n.numbered() && (n.arg < n.least() || n.arg > n.most())) ||
                (n.op == During && n.arg < 0) || (n.source() && n.src != -1))
                return "Invalid operation, source or amount";
            if (!valid(n.aux) || (n.aux != -1 && (!n.dual() || g.type(n.aux) != n.second())))
                return n.second() == Poly ? "Second inlet needs notes" : "Second inlet needs a value";
            if (n.src != -1 && g.type(n.src) != n.input())
                return "Port type mismatch";
        }
        int sorted[slots]{}, nSorted = 0;
        bool ready[ports]{};
        ready[0] = ready[bus] = true;
        for (int pass = 0; pass < slots; ++pass)
            for (int id = 1; id <= slots; ++id) {
                auto n = g.nodes[id - 1];
                if (n.op != Empty && !ready[id] && (n.aux < 0 || ready[n.aux]) &&
                    (n.src == -1 || ready[n.src] || n.op == Delay)) {
                    ready[id] = true;
                    sorted[nSorted++] = id;
                }
            }
        if (nSorted != expected)
            return "Cycle needs a Delay";
        graph = g;
        length = nSorted;
        used = 0;
        std::fill_n(phrases, ports, Phrase{});
        std::copy_n(sorted, length, order);
        // Follow both inlets backwards. A Delay can close a loop, so visit each node once.
        std::fill_n(reached, ports, false);
        int open[ports]{}, waiting = 0;
        auto visit = [&](int id) {
            if (id > 0 && id <= slots && !reached[id]) {
                reached[id] = true;
                open[waiting++] = id;
            }
        };
        for (int i = 0; i < endpoints; ++i) visit(g.route(i));
        while (waiting) {
            auto n = g.nodes[open[--waiting] - 1];
            visit(n.src);
            visit(n.aux);
        }
        liveCount = 0;
        for (int i = 0; i < length; ++i)
            if (reached[order[i]])
                live[liveCount++] = order[i];
        return nullptr;
    }
    Plan() { compile(Graph{}); }
    Notes render(int id, int64_t frame, int rate) const {
        return render(id, warp({frame - 1, frame, frame + 1}, rate), rate);
    }
    // The three swung positions are the same for every phrase in a step.
    Moment warp(const Moment& at, int rate) const {
        return {clock(at.last, rate), clock(at.now, rate), clock(at.next, rate), at.backward};
    }
    Notes render(int id, const Moment& at, int rate) const {
        auto p = phrases[id];
        if (!p.size)
            return {};
        int64_t unit = int64_t(rate) * 60;
        // Compare neighbouring frames, so every boundary yields exactly one low sample or onset.
        const int local = p.localMeter;
        const auto lane = sc::Meter::unpack(local);
        int64_t pos = local ? at.now % (unit * lane.units()) : at.now;
        auto boundary = [unit](double u){ return int64_t(std::llround(u * unit)); };
        const auto period = boundary(p.span);
        if (period <= 0)
            return {};
        int64_t t = pos % period;
        int64_t next = t + at.next - at.now;
        int64_t last = t + at.last - at.now;
        int lo = p.first, hi = lo + p.size;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (boundary(groups[mid].end) <= t)
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo >= p.first + p.size)
            lo = p.first + p.size - 1;
        auto& e = groups[lo];
        int64_t start = lo == p.first ? 0 : boundary(groups[lo - 1].end), end = boundary(e.end);
        bool first = last < start || last >= end, high = next < end;
        if (e.shortGate)
            high = 2 * t < start + end;
        else if (e.tremolo) {
            int64_t into = t - start;
            high = 2 * (into % unit) < unit;
            first = first || into / unit != (last - start) / unit;
        } else if (e.legato)
            high = true;
        Notes n;
        n.lanes = e.count;
        n.span = local ? lane.units() : p.span;
        n.order = pos / period * p.attacks + e.rank;
        const auto all = uint16_t((1u << e.count) - 1);
        if (high)
            n.mask = all;
        if (first)
            n.onset = n.mask;
        const int preceding = at.backward ? (lo + 1 == p.first + p.size ? p.first : lo + 1)
                                          : (lo == p.first ? p.first + p.size - 1 : lo - 1);
        if (groups[preceding].legato)
            n.slide = n.onset;
        if (e.marcato)
            n.marc = all;
        // Articulate group starts once per written attack, including through Arp.
        auto accentAt = (pos - t + start)/unit;
        auto metric = local ? Point{lane,0,accentAt} : locate(accentAt);
        int lift = !((pos-t+start)%unit) && metric.signature != sc::Meter{} && !(metric.place%2) &&
                   metric.signature.group(int(metric.place/2)) ? (metric.place ? 6 : 12) : 0;
        for (int k = 0; k < e.count; ++k) {
            n.pitch[k] = e.pitch[k] / 12.f;
            n.velocity[k] = std::clamp(e.velocity + e.accent + lift + (e.marcato ? 20 : 0),1,100) * .1f;
        }
        return n;
    }
};
// Synths need an edge for every attack. A clock that arrives early leaves no gap, so make one.
struct GateEdge {
    uint16_t high = 0;
    uint16_t step(const Notes& n) {
        uint16_t gates = n.mask & ~(n.onset & ~n.slide & high);
        high = gates;
        return gates;
    }
};
// Envelopes still ring after a gate. Keep their pitch, velocity and channel through rests.
struct OutputLanes {
    int channels = 1;
    float pitch[voices]{}, velocity[voices]{};
    GateEdge edge;
    void start() { channels = 1; }
    uint16_t step(const Notes& n) {
        channels = std::max(channels, n.lanes);
        for (int k = 0; k < n.lanes; ++k)
            if (n.mask & (1 << k)) {
                pitch[k] = n.pitch[k];
                velocity[k] = n.velocity[k];
            }
        return edge.step(n);
    }
};
struct Signal {
    Notes notes;
    float value = 0;
};
struct ExternalInputs {
    Notes poly[2]{};
    float cv[128]{}, gate[8]{};
};
struct Runtime {
    Signal values[ports]{};
    float memory[ports]{};
    unsigned serial[ports]{};
    uint16_t previous[ports]{}, pass[ports]{};
    // Everything a note processor remembers between attacks.
    struct Cell {
        float pitch[voices]{}, pool[voices]{}, velocity[voices]{};
        uint16_t held = 0;
        int size = 0, index = -1, wait = 0;
        double phase = 0, period = 0;
        float level = 0;
    } cells[ports]{};
    // Retain unrelated live state and parameter edits. A rewired path must
    // forget old lane assignments, held chords and pending rolls.
    void adopt(const Plan& before, const Plan& after, bool sourceChanged = false) {
        bool changed[ports]{};
        changed[0] = sourceChanged;
        for (int i = 1; i <= slots; ++i) {
            const auto& a = before.graph.nodes[i - 1];
            const auto& b = after.graph.nodes[i - 1];
            changed[i] = !(a.arp == b.arp) || !before.reached[i] || a.op != b.op || a.src != b.src || a.aux != b.aux ||
                         (b.signalInput() && (a.arg != b.arg || a.channel != b.channel));
        }
        // Delay can close a cycle, so propagate until stable, at most once per slot.
        for (int pass = 0; pass < after.liveCount; ++pass) {
            bool more = false;
            for (int j = 0; j < after.liveCount; ++j) {
                const int i = after.live[j];
                const auto& n = after.graph.nodes[i - 1];
                if (!changed[i] && ((n.src >= 0 && changed[n.src]) || (n.aux >= 0 && changed[n.aux])))
                    changed[i] = more = true;
            }
            if (!more)
                break;
        }
        for (int i = 1; i <= slots; ++i)
            if (changed[i]) {
                values[i] = {};
                memory[i] = 0;
                serial[i] = 0;
                previous[i] = pass[i] = 0;
                cells[i] = {};
            }
    }
    static void gather(Cell& c, const Notes& n) {
        c.size = 0;
        for (int k = 0; k < n.lanes; ++k) {
            if (!(n.harmony() & (1 << k)))
                continue;
            int at = c.size++;
            for (; at > 0 && c.pool[at - 1] > n.pitch[k]; --at) {
                c.pool[at] = c.pool[at - 1];
                c.velocity[at] = c.velocity[at - 1];
            }
            c.pool[at] = n.pitch[k];
            c.velocity[at] = n.velocity[k];
        }
    }
    // Doubled notes count once as chord tones.
    static void unique(Cell& c) {
        int kept = 0;
        for (int k = 0; k < c.size; ++k)
            if (!kept || c.pool[k] - c.pool[kept - 1] > .5f / 12)
                c.pool[kept++] = c.pool[k];
        c.size = kept;
    }
    static int wrap(int a, int b) { return (a % b + b) % b; }
    // Written pitch to sounding pitch. An empty pool leaves the phrase as written.
    static float voice(int op, const Cell& c, float pitch) {
        if (!c.size)
            return pitch;
        if (op == Key)
            return std::clamp(pitch + c.pool[0], -10.f, 10.f);
        if (op == Fit) {
            float best = pitch, gap = 99;
            for (int k = 0; k < c.size; ++k) {
                float up = c.pool[k] - pitch;
                up -= std::floor(up + .5f - 1e-4f);
                if (std::abs(up) < gap - 1e-4f || (std::abs(up) < gap + 1e-4f && up < 0)) {
                    gap = std::abs(up);
                    best = pitch + up;
                }
            }
            return std::clamp(best, -10.f, 10.f);
        }
        // White keys count chord tones upwards from the lowest. A black key adds a semitone.
        constexpr int step[] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}, sharp[] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
        int semi = int(std::floor(pitch * 12 + .5f)), k = wrap(semi, 12), octave = (semi - k) / 12;
        return std::clamp(c.pool[step[k] % c.size] + step[k] / c.size + octave + sharp[k] / 12.f, -10.f, 10.f);
    }
    static unsigned random(unsigned x) {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        return x ^ (x >> 16);
    }
    Signal step(const Plan& plan, const Signal& in, int64_t frame = 0, int rate = 48000,
                const float* macros = nullptr) {
        return step(plan, in, Moment{frame - 1, frame, frame + 1}, rate, macros);
    }
    Signal step(const Plan& plan, const Signal& in, const Moment& at, int rate, const float* macros = nullptr,
                const float* cvs = nullptr, const ExternalInputs* ext = nullptr, const float* extraCv = nullptr,
                const Notes* local = nullptr, bool clockHigh = false) {
        const int64_t frame = at.now;
        values[0] = in;
        values[bus].value = in.value;
        auto& g = plan.graph;
        double bar = plan.barAt(frame, rate);
        const Moment swung = plan.warp(at, rate);
        const double unit = double(swung.now) / (60. * rate);
        const double advance =
            (at.last < 0 ? 1 : std::abs(at.now - at.last)) * (plan.tempo * 8 / (60. * rate));
        auto draw = [&](int id, unsigned a, unsigned b) {
            return random(unsigned(g.seed) ^ random(id) ^ random(a * 7919u + b));
        };
        for (int j = 0; j < plan.liveCount; ++j) {
            int id = plan.live[j];
            auto n = g.nodes[id - 1];
            auto& out = values[id];
            const Signal silent{};
            const auto& src = n.src < 0 ? silent : values[n.src];
            float mod = n.aux < 0 ? 0 : values[n.aux].value;
            switch (n.op) {
            case Curve:
                out.value = plan.curves[id].at(bar);
                break;
            case Section:
                out.value = plan.sections < 2 ? 0.f : float(plan.part(bar)) / (plan.sections - 1);
                break;
            case Macro:
                out.value = macros ? macros[n.arg - 1] : 1.f;
                break;
            case PolyInput:
                out.notes = n.arg == 1 ? (local ? *local : Notes{}) : ext ? ext->poly[n.arg - 2] : Notes{};
                break;
            case GateInput:
                out.value = ext ? ext->gate[n.arg - 1] : 0.f;
                break;
            case ClockInput:
                out.value = clockHigh ? 1.f : 0.f;
                break;
            case Cv:
                if (n.arg == 1)
                    out.value = cvs ? cvs[n.channel - 1] : 0.f;
                else if (n.arg <= 4)
                    out.value = extraCv ? extraCv[(n.arg - 2) * voices + n.channel - 1] : 0.f;
                else
                    out.value = ext ? ext->cv[(n.channel - 1) * 8 + n.arg - 5] : 0.f;
                break;
            case Phase: {
                double span = src.notes.span ? src.notes.span : plan.meter.units();
                out.value = float(plan.phase(frame, rate, span));
                break;
            }
            case Form:
                out.value = float(plan.phase(frame, rate, plan.formUnits()));
                break;
            case SumCV:
                out.value = std::clamp(src.value + mod, -16.f, 16.f);
                break;
            case ProductCV:
                out.value = std::clamp(src.value * mod, -16.f, 16.f);
                break;
            case ShiftCV:
                out.notes = src.notes;
                for (int k = 0; k < out.notes.lanes; ++k)
                    out.notes.pitch[k] = std::clamp(
                        out.notes.pitch[k] + std::round(std::clamp(mod, 0.f, 1.f) * 12) / 12.f, -10.f, 10.f);
                break;
            case Omn:
            case Reverse:
                out.notes = plan.render(id, swung, rate);
                break;
            case Held:
                out.notes = src.notes;
                break;
            case Transpose:
                out.notes = src.notes;
                for (int i = 0; i < out.notes.lanes; ++i)
                    out.notes.pitch[i] = std::clamp(out.notes.pitch[i] + n.arg / 12.f, -10.f, 10.f);
                break;
            case Chance: {
                out.notes = src.notes;
                auto mask = src.notes.mask;
                pass[id] &= mask;
                for (int k = 0; k < voices; ++k)
                    if ((mask & (~previous[id] | src.notes.onset)) & (1 << k)) {
                        auto value = random(unsigned(g.seed) ^ random(id) ^ random(++serial[id]));
                        pass[id] &= ~(1 << k);
                        if (int(value % 100) < n.arg)
                            pass[id] |= 1 << k;
                    }
                previous[id] = mask;
                out.notes.down = 0;
                out.notes.mask = pass[id];
                break;
            }
            case Latch: {
                // The newest hand position wins. A short wait ignores fingers leaving a chord unevenly.
                auto& c = cells[id];
                auto mask = src.notes.harmony();
                bool fresh = mask & (~previous[id] | src.notes.onset);
                if (mask != previous[id])
                    c.wait = !fresh && mask ? rate / 16 : 0;
                previous[id] = mask;
                if (c.wait && !--c.wait)
                    fresh = true;
                if (fresh)
                    gather(c, src.notes);
                if (!c.size) {
                    out.notes = n.aux < 0 ? Notes{} : values[n.aux].notes;
                    break;
                }
                out.notes = {};
                out.notes.lanes = c.size;
                out.notes.mask = uint16_t((1u << c.size) - 1);
                out.notes.onset = out.notes.slide = fresh ? out.notes.mask : 0;
                for (int k = 0; k < c.size; ++k) {
                    out.notes.pitch[k] = c.pool[k];
                    out.notes.velocity[k] = c.velocity[k];
                }
                break;
            }
            case Key:
            case Fit:
            case Arp: {
                auto& c = cells[id];
                const Notes& harmony = n.aux < 0 ? silent.notes : values[n.aux].notes;
                out.notes = src.notes;
                uint16_t rise = src.notes.mask & (~previous[id] | src.notes.onset);
                previous[id] = src.notes.mask;
                const uint16_t chord = harmony.harmony();
                if (chord && (rise || harmony.onset || chord != c.held)) {
                    gather(c, harmony);
                    unique(c);
                }
                c.held = chord;
                // A sounding note keeps its pitch. New harmony arrives with the next attack.
                const bool pattern = n.op == Arp && n.arp.mode != Arpeggio::Written;
                if (pattern && rise) {
                    if (src.notes.order >= 0)
                        c.index = int(src.notes.order % 1000000000);
                    else
                        c.index = (c.index + 1) % 1000000000;
                }
                for (int k = 0; k < out.notes.lanes; ++k) {
                    if (rise & (1 << k)) {
                        if (pattern && c.size) {
                            int pos = n.arp.index(c.index, c.size, unsigned(g.seed));
                            c.pitch[k] = std::clamp(c.pool[pos % c.size] + pos / c.size, -10.f, 10.f);
                        } else c.pitch[k] = voice(n.op, c, src.notes.pitch[k]);
                    }
                    out.notes.pitch[k] = c.pitch[k];
                }
                break;
            }
            case Weave: {
                auto& c = cells[id];
                const auto& p = plan.phrases[n.aux < 0 ? 0 : n.aux];
                bool fresh = src.notes.mask & (~previous[id] | src.notes.onset);
                previous[id] = src.notes.mask;
                // A written rhythm has a fixed place for every colour, also after scrubbing or an edit.
                if (fresh && p.attacks && n.src > 0 && plan.phrases[n.src].size && src.notes.order >= 0) {
                    int want = int(src.notes.order % p.attacks);
                    for (c.index = 0; c.index < p.size; ++c.index)
                        if (plan.groups[p.first + c.index].count && plan.groups[p.first + c.index].rank == want)
                            break;
                } else if (fresh && p.size)
                    for (int guard = 0; guard < p.size; ++guard) {
                        c.index = (c.index + 1) % p.size;
                        if (plan.groups[p.first + c.index].count)
                            break;
                    }
                out.notes = {};
                out.notes.span = src.notes.span;
                if (c.index < 0 || c.index >= p.size)
                    break;
                auto& colour = plan.groups[p.first + c.index];
                float strength = 0;
                for (int k = 0; k < src.notes.lanes; ++k)
                    if (src.notes.mask & (1 << k))
                        strength = std::max(strength, src.notes.velocity[k]);
                out.notes.lanes = colour.count;
                const auto all = uint16_t((1u << colour.count) - 1);
                out.notes.mask = src.notes.mask ? all : 0;
                out.notes.onset = fresh ? all : 0;
                out.notes.slide = src.notes.slide ? out.notes.onset : 0;
                out.notes.marc = src.notes.marc ? all : 0;
                for (int k = 0; k < colour.count; ++k) {
                    out.notes.pitch[k] = colour.pitch[k] / 12.f;
                    out.notes.velocity[k] = strength;
                }
                break;
            }
            case Mutate: {
                // One variation per block of bars. Raising the amount only adds changes to the same variation.
                auto& c = cells[id];
                out.notes = src.notes;
                uint16_t rise = src.notes.mask & (~previous[id] | src.notes.onset);
                previous[id] = src.notes.mask;
                if (rise) {
                    int64_t at = int64_t(unit + .01);
                    auto metric = plan.locate(at);
                    unsigned place = unsigned(metric.place), block = unsigned(metric.bar / n.arg);
                    auto chance = draw(id, block, place), kind = random(chance) % 100;
                    pass[id] |= rise;
                    float shift = 0;
                    if (place && chance % 1000 < std::clamp(mod, 0.f, 1.f) * 1000) {
                        if (kind < 35)
                            shift = 1;
                        else if (kind < 55)
                            shift = -1;
                        else if (kind < 75)
                            shift = 7 / 12.f;
                        else
                            pass[id] &= ~rise;
                    }
                    // Notes that are still sounding on other lanes keep their pitch.
                    for (int k = 0; k < out.notes.lanes; ++k)
                        if (rise & (1 << k))
                            c.pitch[k] = shift;
                }
                out.notes.down = 0;
                out.notes.mask &= pass[id];
                for (int k = 0; k < out.notes.lanes; ++k)
                    out.notes.pitch[k] = std::clamp(out.notes.pitch[k] + c.pitch[k], -10.f, 10.f);
                break;
            }
            case Stutter: {
                auto& c = cells[id];
                bool fresh = src.notes.mask & (~previous[id] | src.notes.onset);
                previous[id] = src.notes.mask;
                if (fresh) {
                    auto metric = plan.locate(int64_t(unit + .01));
                    auto chance = draw(id, unsigned(metric.bar), unsigned(metric.place));
                    constexpr double periods[] = {2, 4 / 3., 1, 1, .5};
                    c.period = chance % 1000 < std::clamp(mod, 0.f, 1.f) * 1000 ? periods[random(chance) % 5] : 0;
                    c.phase = 0;
                    values[id].notes = src.notes;
                }
                if (!c.period) {
                    out.notes = src.notes;
                    break;
                }
                // A roll replaces the written gate until the next attack, for one beat at most.
                double turn = c.phase / c.period, before = (c.phase - advance) / c.period;
                bool step = fresh || std::floor(turn) != std::floor(before);
                bool high = c.phase < 8 && turn - std::floor(turn) < .5;
                out.notes.mask = high ? (fresh ? src.notes.mask : c.held) : 0;
                if (fresh)
                    c.held = src.notes.mask;
                out.notes.onset = step && high ? out.notes.mask : 0;
                out.notes.slide = 0;
                c.phase += advance;
                break;
            }
            case During: {
                auto& c = cells[id];
                int choice = plan.sections == 0 || plan.name[plan.part(bar)] == plan.name[n.arg];
                const Notes& chosen = choice ? src.notes : n.aux < 0 ? silent.notes : values[n.aux].notes;
                out.notes = chosen;
                if (choice != c.index)
                    out.notes.onset = chosen.mask, out.notes.slide = 0;
                c.index = choice;
                break;
            }
            case Mix: {
                const Notes& upper = n.aux < 0 ? silent.notes : values[n.aux].notes;
                // Written chords reserve their maximum width through rests.
                // Live cables reserve only the channels that are still present.
                const int base = std::max(src.notes.lanes, n.src < 0 ? 0 : plan.width[n.src]);
                const int extra = std::min(upper.lanes, voices - base);
                Notes mixed{};
                for (int k = 0; k < src.notes.lanes; ++k) {
                    mixed.pitch[k] = src.notes.pitch[k];
                    mixed.velocity[k] = src.notes.velocity[k];
                }
                for (int k = 0; k < extra; ++k) {
                    mixed.pitch[base + k] = upper.pitch[k];
                    mixed.velocity[base + k] = upper.velocity[k];
                }
                mixed.span = std::max(src.notes.span, upper.span);
                mixed.lanes = std::max(base + extra, std::min(voices, plan.width[id]));
                mixed.mask = uint16_t(src.notes.mask | unsigned(upper.mask) << base);
                mixed.down = uint16_t(src.notes.down | unsigned(upper.down) << base);
                mixed.onset = uint16_t(src.notes.onset | unsigned(upper.onset) << base);
                mixed.slide = uint16_t(src.notes.slide | unsigned(upper.slide) << base);
                // A reassigned channel may still carry the previous part's gate.
                auto& priorBase = cells[id].index;
                if (priorBase >= 0 && priorBase != base) {
                    const unsigned moved = mixed.mask & out.notes.mask & (0xffffu << std::min(priorBase, base));
                    mixed.onset |= moved;
                    mixed.slide &= ~moved;
                }
                priorBase = base;
                mixed.marc = uint16_t(src.notes.marc | unsigned(upper.marc) << base);
                out.notes = mixed;
                break;
            }
            case Level:
            case Flash:
            case Accents: {
                uint16_t rise = src.notes.mask & (~previous[id] | src.notes.onset);
                previous[id] = src.notes.mask;
                if (n.op == Accents)
                    rise &= src.notes.marc;
                auto& level = cells[id].level;
                if (n.op != Level)
                    level *= float(std::max(0., 1 - 3 * advance / (n.op == Flash ? n.arg : 8)));
                if (rise) {
                    level = 0;
                    for (int k = 0; k < src.notes.lanes; ++k)
                        if (rise & (1 << k))
                            level = std::max(level, src.notes.velocity[k] * .1f);
                }
                out.value = level;
                break;
            }
            case Count:
                out.value = src.notes.count();
                break;
            case Divide:
                out.value = src.value / n.arg;
                break;
            case Clamp:
                out.value = std::clamp(src.value, 0.f, 1.f);
                break;
            case Delay:
                out.value = memory[id];
                break;
            case Invert:
                out.value = std::clamp(1.f - src.value, -16.f, 16.f);
                break;
            }
        }
        for (int i = 1; i <= slots; ++i)
            if (g.nodes[i - 1].op == Delay)
                memory[i] = g.nodes[i - 1].src < 0 ? 0 : values[g.nodes[i - 1].src].value;
        return {g.notes < 0 ? Notes{} : values[g.notes].notes,
                g.cv < 0 ? 0.f : std::clamp(values[g.cv].value, 0.f, 1.f)};
    }
};
} // namespace score
