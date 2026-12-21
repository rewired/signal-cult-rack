#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace score {
constexpr int voices = 16, capacity = 256;
struct Notes {
    int lanes = 0;
    uint16_t mask = 0;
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
            if (!((prev ^ n.mask) & bit))
                continue;
            if (n.mask & bit) {
                if (take.size == capacity) {
                    overflow = true;
                    break;
                }
                active[k] = take.size;
                take.events[take.size++] = {elapsed, 0, k, n.pitch[k], n.velocity[k]};
            } else
                take.events[active[k]].end = elapsed;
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
    Notes state;
    Notes at(const Take& t, int64_t frame, int rate) {
        if (!t.span)
            return {};
        int pos = int((frame * int64_t(t.rate) / rate) % t.span);
        if (pos < last) {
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
    OpCount,
    Empty = OpCount
};
constexpr const char* names[] = {"Held",       "Transpose",   "Chance %", "Count", "Divide",
                                 "Clamp 0..1", "Delay +1",    "1 - x",    "OMN",   "Reverse",
                                 "Add CV",     "Multiply CV", "Pitch CV", "Curve", "Section", "Macro", "Empty"};
constexpr int slots = 24, bus = slots + 1, ports = bus + 1;
struct Node {
    int op = Empty, src = -1, arg = 0, aux = -1;
    bool source() const { return op == Omn || op == Curve || op == Section || op == Macro; }
    bool dual() const { return op == SumCV || op == ProductCV || op == ShiftCV; }
    Type type() const { return op < Count || op == Omn || op == Reverse || op == ShiftCV ? Poly : Value; }
    Type input() const { return op <= Count || op == Reverse || op == ShiftCV ? Poly : Value; }
    bool operator==(const Node& n) const {
        return op == n.op && src == n.src && arg == n.arg && aux == n.aux;
    }
};
struct Graph {
    // IDs 0 = note inlet, 1..24 = stable slots, 25 = remote value.
    std::array<Node, slots> nodes{
        {{Held, 0, 0}, {Count, 1, 0}, {Divide, 2, 3}, {Clamp, 3, 0}, {Transpose, 1, 0}, {Delay, 4, 0}}};
    int notes = 5, cv = 4, seed = 1984;
    Type type(int id) const { return id == 0 ? Poly : id == bus ? Value : nodes[id - 1].type(); }
    bool operator==(const Graph& g) const {
        return nodes == g.nodes && notes == g.notes && cv == g.cv && seed == g.seed;
    }
};
// A beat is eight units. Each onset group shares one duration and a velocity.
struct Group {
    int end = 0;
    int count = 0;
    int8_t pitch[voices]{};
    int velocity = 65;
    bool shortGate = false;
};
struct Phrase {
    int first = 0, size = 0, span = 0;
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
    int sections = 0, ends[16]{};
    Envelope curves[ports]{};
    double barAt(int64_t frame, int rate) const {
        const int64_t unit = int64_t(rate) * 240;
        const int64_t length = sections ? ends[sections - 1] : 1;
        return double(frame * tempo % (unit * length)) / unit;
    }
    int part(double bar) const {
        int i = 0;
        while (i + 1 < sections && bar >= ends[i])
            ++i;
        return i;
    }
    Graph graph;
    int order[slots]{}, length = 0;
    int tempo = 120;
    Group groups[capacity]{};
    int used = 0;
    Phrase phrases[ports]{};
    const char* compile(const Graph& g) {
        auto valid = [&](int i) {
            return i == -1 || i == 0 || i == bus || (i > 0 && i <= slots && g.nodes[i - 1].op != Empty);
        };
        if (!valid(g.notes) || !valid(g.cv))
            return "Missing output source";
        int expected = 0;
        for (auto n : g.nodes) {
            if (n.op == Empty)
                continue;
            ++expected;
            if (n.op < 0 || n.op >= OpCount || !valid(n.src) || n.arg < -48 || n.arg > 100 ||
                (n.op == Divide && n.arg <= 0) || (n.op == Chance && n.arg < 0) ||
                (n.source() && n.src != -1) || (n.op == Macro && (n.arg < 1 || n.arg > 8)))
                return "Invalid operation, source or amount";
            if (!valid(n.aux) || (n.aux != -1 && (!n.dual() || g.type(n.aux) != Value)))
                return "Second inlet needs a value";
            if (n.src != -1 && g.type(n.src) != n.input())
                return "Port type mismatch";
        }
        if ((g.notes != -1 && g.type(g.notes) != Poly) || (g.cv != -1 && g.type(g.cv) != Value))
            return "Wrong output type";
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
        return nullptr;
    }
    Plan() { compile(Graph{}); }
    Notes render(int id, int64_t frame, int rate) const {
        auto p = phrases[id];
        if (!p.size)
            return {};
        int64_t unit = int64_t(rate) * 60;
        int64_t t = (frame * tempo * 8) % (unit * p.span);
        int lo = p.first, hi = lo + p.size;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (groups[mid].end * unit <= t)
                lo = mid + 1;
            else
                hi = mid;
        }
        auto& e = groups[lo];
        int start = lo == p.first ? 0 : groups[lo - 1].end;
        int64_t end = e.end * unit;
        // A one-sample low separates repeated attacks, even at non-integral beat boundaries.
        bool high = e.shortGate ? 2 * t < (start + e.end) * unit : t + tempo * 8 < end;
        Notes n;
        n.lanes = e.count;
        if (high)
            n.mask = uint16_t((1u << e.count) - 1);
        for (int k = 0; k < e.count; ++k) {
            n.pitch[k] = e.pitch[k] / 12.f;
            n.velocity[k] = e.velocity * .1f;
        }
        return n;
    }
};
struct Signal {
    Notes notes;
    float value = 0;
};
struct Runtime {
    Signal values[ports]{};
    float memory[ports]{};
    unsigned serial[ports]{};
    uint16_t previous[ports]{}, pass[ports]{};
    static unsigned random(unsigned x) {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        return x ^ (x >> 16);
    }
    Signal step(const Plan& plan, const Signal& in, int64_t frame = 0, int rate = 48000,
                const float* macros = nullptr) {
        values[0] = in;
        values[bus].value = in.value;
        auto& g = plan.graph;
        double bar = plan.barAt(frame, rate);
        for (int j = 0; j < plan.length; ++j) {
            int id = plan.order[j];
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
                out.notes = plan.render(id, frame, rate);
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
                    if ((mask & ~previous[id]) & (1 << k)) {
                        auto draw = random(unsigned(g.seed) ^ random(id) ^ random(++serial[id]));
                        if (int(draw % 100) < n.arg)
                            pass[id] |= 1 << k;
                    }
                previous[id] = mask;
                out.notes.mask = pass[id];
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
