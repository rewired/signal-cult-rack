// Random graphs, clocks and live edits. Looks for crashes, broken lanes and values outside their range.
#include "../src/score/language.hpp"
#include "../src/score/transport.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
using namespace score;
int main(int argc, char** argv) {
    const int rounds = argc > 1 ? std::atoi(argv[1]) : 400;
    std::mt19937 dice(argc > 2 ? std::atoi(argv[2]) : 1);
    auto roll = [&](int n) { return int(dice() % unsigned(n)); };
    const char* phrases[] = {"q c4", "-w", "s c4 stacc d4 leg e4 trem -e f4 marc", "h c3e3g3 ff -q. s b5 pp",
                             "e. c4d4e4f4g4a4b4c5d5e5f5g5a5b5c6d6", "w c0 c9", "s. c4 -s q cs4eb4 leg"};
    int played = 0, refused = 0;
    auto run = std::make_unique<Runtime>();
    auto active = std::make_unique<Plan>();
    for (int round = 0; round < rounds; ++round) {
        Document d;
        d.graph.nodes.fill(Node{});
        d.tempo = 20 + roll(381);
        d.swing = 50 + roll(26);
        for (int i = roll(5); i; --i)
            d.sections.emplace_back(roll(2) ? "A" : "B", 1 + roll(3));
        const int count = 1 + roll(slots);
        for (int i = 1; i <= count; ++i) {
            Node n;
            n.op = roll(OpCount);
            n.arg = n.numbered() ? n.least() + roll(n.most() - n.least() + 1) : n.op == During ? roll(4) : 0;
            auto pick = [&](Type type) {
                for (int tries = 0; tries < 20; ++tries) {
                    int id = roll(i + 1);
                    if (id == i)
                        id = type == Poly ? 0 : bus;
                    if (d.graph.type(id) == type)
                        return id;
                }
                return -1;
            };
            if (!n.source())
                n.src = pick(n.input());
            if (n.dual())
                n.aux = pick(n.second());
            d.graph.nodes[i - 1] = n;
            if (n.op == Omn)
                d.omn[i] = phrases[roll(7)];
            if (n.op == Curve)
                d.curves[i] = {2, {0, 1}, {roll(2) * 1.f, .5f}};
        }
        d.graph.notes = d.graph.cv = -1;
        for (int i = count; i >= 0; --i) {
            if (d.graph.type(i) == Poly && d.graph.notes < 0)
                d.graph.notes = i;
            if (d.graph.type(i) == Value && d.graph.cv < 0)
                d.graph.cv = i;
        }
        auto plan = std::make_unique<Plan>();
        if (!compileDocument(d, *plan).empty()) {
            ++refused;
            continue;
        }
        // Repeated sections are written by name, so compare their first index.
        for (auto& n : d.graph.nodes)
            if (n.op == During)
                n.arg = plan->name[n.arg];
        // Text and graph describe the same score.
        auto copy = Reader(d).read(d.print());
        assert(copy.graph == d.graph && copy.sections == d.sections && copy.swing == d.swing);
        run->adopt(*active, *plan);
        active = std::move(plan);
        const int rate = roll(2) ? 48000 : 8000 + roll(184000);
        ClockFollower clock;
        PhaseFollower ramp;
        OutputLanes lanes;
        int64_t frame = roll(1 << 30);
        float macros[8], cvs[voices];
        Signal in;
        const int drive = roll(3);
        for (int s = 0; s < 3000; ++s) {
            if (roll(100) == 0) {
                in.notes.lanes = roll(17);
                const unsigned all = (1u << in.notes.lanes) - 1;
                in.notes.mask = dice() & all;
                in.notes.down = dice() & all;
                for (int k = 0; k < voices; ++k) {
                    in.notes.pitch[k] = roll(201) * .1f - 10;
                    in.notes.velocity[k] = roll(101) * .1f;
                }
                in.value = roll(33) - 16.f;
                for (auto& v : macros)
                    v = roll(101) * .01f;
                for (auto& v : cvs)
                    v = roll(201) * .01f - 1;
            }
            Moment at;
            bool play = true;
            if (drive == 0)
                at = {frame - 1, frame, frame + 1}, frame += roll(50) ? 1 : roll(100000);
            else if (drive == 1) {
                clock.listen(roll(300) == 0, 1. / rate);
                play = clock.step(1 + roll(2) * 23, d.tempo, rate, at);
            } else
                ramp.step(roll(20) ? ramp.previous < 0 ? .5 : ramp.previous + (roll(5) - 2) * 1e-3 : roll(1001) * .001,
                          active->formUnits(), d.tempo, rate, at);
            if (!play)
                continue;
            assert(at.now >= 0);
            auto out = run->step(*active, in, at, rate, macros, cvs);
            assert(out.value >= 0 && out.value <= 1);
            assert(out.notes.lanes >= 0 && out.notes.lanes <= voices);
            assert(!(out.notes.mask >> out.notes.lanes));
            auto gates = lanes.step(out.notes);
            assert(!(gates & ~out.notes.mask) && lanes.channels <= voices);
            for (int k = 0; k < voices; ++k)
                assert(std::abs(lanes.pitch[k]) <= 10 && lanes.velocity[k] >= 0 && lanes.velocity[k] <= 10);
        }
        ++played;
    }
    assert(played > refused / 4);
    std::printf("Score: %d random scores passed, %d refused by the compiler\n", played, refused);
}
