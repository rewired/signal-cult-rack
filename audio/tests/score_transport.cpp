// External clock, position ramp, tempo conversion and values for the panel outputs.
#include "../src/score/language.hpp"
#include "../src/score/transport.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <vector>
using namespace score;
struct Rig {
    Plan plan;
    std::unique_ptr<Runtime> run = std::make_unique<Runtime>();
    uint16_t before = 0;
    int lows = 0;
    explicit Rig(const string& code) {
        auto doc = Reader(Document{}).read("(score \"T\" " + code + ")");
        assert(compileDocument(doc, plan).empty());
        assert(Reader(doc).read(doc.print()).graph == doc.graph);
    }
    // Returns the pitch of a new attack or -99.
    int feed(const Moment& at, int rate, const float* cvs = nullptr) {
        auto n = run->step(plan, {}, at, rate, nullptr, cvs).notes;
        bool rise = n.mask & (~before | n.onset);
        lows += before && !n.mask;
        before = n.mask;
        return rise ? int(std::lround(n.pitch[0] * 12)) : -99;
    }
};
int main() {
    const char* scale = "(tempo 120) (let a (omn \"s c4 d4 e4 f4 g4 a4 b4 c5\")) (out poly A a)";
    const std::vector<int> notes{0, 2, 4, 5, 7, 9, 11, 12};
    for (int rate : {44100, 48000, 96000})
        for (int perBeat : {1, 2, 4, 24})
            for (double bpm : {63., 119.7, 120., 174.}) {
                Rig r(scale);
                ClockFollower clock;
                double pulse = rate * 60. / bpm / perBeat, next = std::lround(pulse) - 200, start = next;
                // The clock usually runs before Score starts, so its tempo is known.
                clock.listen(true, 1. / rate);
                for (int64_t s = 1; s < std::lround(pulse); ++s)
                    clock.listen(false, 1. / rate);
                clock.listen(true, 1. / rate);
                for (int i = 0; i < 200; ++i)
                    clock.listen(false, 1. / rate);
                int64_t last = -1;
                std::vector<double> hits;
                int wrong = 0;
                for (int64_t s = 0; s < int64_t(rate * 60. / bpm * 10.1); ++s) {
                    bool tick = s >= next;
                    if (tick)
                        next += pulse;
                    clock.listen(tick, 1. / rate);
                    Moment at;
                    if (!clock.step(perBeat, 120, rate, at)) {
                        assert(s < start);
                        continue;
                    }
                    assert(at.now >= last && at.last == last && at.next > at.now);
                    last = at.now;
                    int p = r.feed(at, rate);
                    if (p != -99) {
                        wrong += p != notes[hits.size() % 8];
                        hits.push_back((s - start) / (rate * 60. / bpm) * 4);
                    }
                }
                assert(!wrong && hits.size() >= 35);
                for (size_t i = 0; i < hits.size(); ++i)
                    assert(std::abs(hits[i] - double(i)) < .01);
                assert(r.lows >= int(hits.size()) - 1);
            }
    {
        // Clock and Score start together at another tempo. The first beat uses the written tempo.
        Rig r(scale);
        ClockFollower clock;
        std::vector<int> played;
        for (int64_t s = 0; s < 20690 * 4; ++s) { // 139.2 BPM against 120
            clock.listen(s % 20690 == 0, 1. / 48000);
            Moment at;
            assert(clock.step(1, 120, 48000, at));
            int p = r.feed(at, 48000);
            if (p != -99)
                played.push_back(p);
            if (s == 20690)
                assert(played.back() == 7);
        }
        assert(played.size() >= 15 && played.back() == 12);
    }
    {
        // An early pulse still gives every note its own gate. Slides stay open.
        for (bool slide : {false, true}) {
            Rig r(slide ? "(tempo 120) (let a (omn \"s c4 leg d4 leg e4 leg f4 leg\")) (out poly A a)"
                        : "(tempo 120) (let a (omn \"s c4 d4 e4 f4\")) (out poly A a)");
            ClockFollower clock;
            GateEdge edge;
            bool high = false;
            int gates = 0;
            for (int s = 0, next = 0, k = 0; s < 24000 * 16; ++s) {
                bool tick = s == next;
                if (tick)
                    next += 24000 + (k++ % 2 ? 90 : -90);
                clock.listen(tick, 1. / 48000);
                Moment at;
                assert(clock.step(1, 120, 48000, at));
                bool open = edge.step(r.run->step(r.plan, {}, at, 48000).notes);
                gates += open && !high;
                high = open;
            }
            assert(gates == (slide ? 1 : 64));
        }
    }
    {
        // A missing clock waits at the next pulse, then falls silent. It resumes with the next beat.
        Rig r(scale);
        ClockFollower clock;
        Moment at;
        std::vector<int> played;
        auto run = [&](int samples, bool pulse) {
            bool alive = false;
            for (int i = 0; i < samples; ++i) {
                clock.listen(pulse && !i, 1. / 48000);
                alive = clock.step(1, 120, 48000, at);
                int p = alive ? r.feed(at, 48000) : -99;
                if (p != -99)
                    played.push_back(p);
            }
            return alive;
        };
        assert(!run(1000, false));
        assert(run(24000, true) && run(24000, true) && run(20000, false));
        assert(!run(24000, false));
        assert(played == notes);
        // The pause is not the new tempo.
        double known = clock.period;
        assert(run(100, true) && played.size() == 9 && played.back() == 0);
        assert(clock.period == known);
        // A lasting change arrives with the second long interval.
        run(59900, false);
        run(60000, true);
        assert(clock.period == known);
        run(1, true);
        assert(std::abs(clock.period - 1.25) < .001);
        run(200, false);
        // Reset returns to the start and waits. A pulse at the same moment counts as the first beat.
        clock.restart();
        assert(!run(100, false));
        clock.listen(true, 1. / 48000);
        clock.restart();
        assert(clock.step(1, 120, 48000, at) && at.now == 0);
    }
    {
        // Two rounds of a ramp, then backwards, then a halt.
        Rig r(scale);
        PhaseFollower ramp;
        Moment at;
        std::vector<int> played;
        auto to = [&](double from, double end, int steps) {
            for (int i = 0; i < steps; ++i) {
                double x = from + (end - from) * i / steps;
                ramp.step(x - std::floor(x), r.plan.formUnits(), 120, 48000, at);
                int p = r.feed(at, 48000);
                if (p != -99)
                    played.push_back(p);
            }
        };
        assert(r.plan.formUnits() == 16);
        to(0, 2, 30000);
        assert(played.size() == 16 && ramp.round == 1);
        for (int i = 0; i < 16; ++i)
            assert(played[i] == notes[i % 8]);
        played.clear();
        to(1.999, 1.0, 30000);
        assert((played == std::vector<int>{11, 9, 7, 5, 4, 2, 0}) ||
               (played == std::vector<int>{12, 11, 9, 7, 5, 4, 2, 0}));
        played.clear();
        for (int i = 0; i < 48000; ++i) {
            ramp.step(.3, 16, 120, 48000, at);
            int p = r.feed(at, 48000);
            if (p != -99)
                played.push_back(p);
        }
        assert(played.size() <= 1 && r.before);
        // One millivolt of noise on a resting ramp, exactly on a note boundary.
        played.clear();
        unsigned noise = 1;
        for (int i = 0; i < 48000; ++i) {
            noise = Runtime::random(noise + i);
            ramp.step(.5 + (int(noise % 2001) - 1000) * 1e-7, 16, 120, 48000, at);
            int p = r.feed(at, 48000);
            if (p != -99)
                played.push_back(p);
        }
        assert(played.size() <= 1);
        // A new tempo in the document does not stop the ramp or the clock.
        ramp.rebase();
        ramp.step(.51, 16, 240, 48000, at);
        assert(at.now == framesAt((ramp.round + .51) * 2, 240, 48000));
    }
    {
        // Receivers inherit the pace of their source.
        for (int64_t s = 0; s < 200000; ++s) {
            auto m = convert({s - 1, s, s + 1}, 172, 86);
            assert(m.now == s * 2);
            auto n = convert({s - 1, s, s + 1}, 86, 172);
            assert(n.now == s / 2 && n.last <= n.now);
            auto same = convert({s - 1, s, s + 1}, 120, 120);
            assert(same.last == s - 1 && same.now == s && same.next == s + 1);
        }
    }
    // Every downbeat, a receiver at any tempo has the new chord before it attacks.
    for (int own : {83, 90, 120, 174}) {
        Rig source("(tempo 139) (let a (omn \"w d4 e4\")) (out poly A a)");
        Rig receiver("(tempo " + std::to_string(own) + ") (let a (key (omn \"q c4\") in)) (out poly A a)");
        Signal wire;
        Moment then{};
        std::vector<int> played;
        for (int s = 0; s < 48000 * 14; ++s) {
            if (s) {
                auto n = receiver.run->step(receiver.plan, wire, convert(then, 139, own), 48000).notes;
                if (n.mask & (~receiver.before | n.onset))
                    played.push_back(int(std::lround(n.pitch[0] * 12)));
                receiver.before = n.mask;
            }
            then = {s - 1, s, s + 1};
            wire = source.run->step(source.plan, {}, then, 48000);
        }
        assert(played.size() >= 32);
        for (size_t i = 0; i < played.size(); ++i)
            assert(played[i] == (i / 4 % 2 ? 4 : 2));
    }
    {
        Rig r("(tempo 120) (section A 1) (section B 3) (let a (omn \"q c4 d4\")) (let b (omn \"h e4 -h\"))"
              " (out poly A (during A a b)) (out cv 1 (phase a))");
        assert(r.plan.formUnits() == 128);
        for (int f : {0, 12000, 36000, 95999, 96000, 144000}) {
            r.run->step(r.plan, {}, f, 48000);
            auto s = r.run->step(r.plan, {}, f, 48000);
            assert(std::abs(s.value - std::fmod(f / 48000., 1.)) < 1e-5);
            assert(s.notes.span == (f < 96000 ? 16 : 32));
            assert(std::abs(r.plan.phase(f, 48000, r.plan.formUnits()) - f / 384000.) < 1e-9);
        }
        assert(r.plan.turns(95999, 48000, 16) == 1 && r.plan.turns(96000, 48000, 16) == 2);
    }
    {
        Rig r("(let a (omn \"q c4\")) (out poly A a) (out cv 1 (multiply (cv-in 1 2) (form)))");
        float cvs[voices]{0, .5f};
        auto s = r.run->step(r.plan, {}, Moment{11999, 12000, 12001}, 48000, nullptr, cvs);
        assert(std::abs(s.value - .25f) < 1e-6);
        assert(r.run->step(r.plan, {}, Moment{12000, 12001, 12002}, 48000).value == 0);
    }
    for (auto bad : {"(let a (cv-in 1 0))", "(let a (cv-in 1 17))", "(let a (phase (cv-in 1 1)))"}) {
        bool failed = false;
        try {
            Reader(Document{}).read(string("(score \"Bad\" ") + bad + ")");
        } catch (const std::runtime_error&) {
            failed = true;
        }
        assert(failed);
    }
    std::puts("Score: clock, position ramp, tempo conversion and CV passed");
}
