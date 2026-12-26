#include "../src/score/core.hpp"
#include <cassert>
#include <cstdio>

using namespace score;

void reference(int rate) {
    Recorder r;
    Plan plan;
    Runtime runtime;
    int done = 0;
    for (int i = 0; i <= rate; ++i) {
        auto n = demo(i, rate);
        auto result = runtime.step(plan, {n, 0});
        int expected = i < rate / 4 ? 3 : i < rate / 2 ? 2 : i < rate ? 1 : 0;
        assert(result.notes.count() == expected);
        assert(std::abs(result.value - expected / 3.f) < 1e-6f);
        done += r.step(n, rate);
    }
    assert(done == 1 && r.take.valid() && r.take.size == 3);
    auto kept = r.take;
    r.reset();
    assert(kept.events[0].end == rate && kept.events[1].end == rate / 4 && kept.events[2].end == rate / 2);
    Player p;
    for (int i = 0; i < kept.span * 2; ++i) {
        auto n = p.at(kept, i, rate);
        auto target = demo(i % kept.span, rate);
        assert(n.mask == target.mask);
        for (int k = 0; k < 3; ++k) {
            assert(n.velocity[k] == target.velocity[k]);
            assert(n.pitch[k] == target.pitch[k]);
        }
    }
}

void dense() {
    Notes n;
    n.lanes = voices;
    n.mask = 0xffff;
    for (int k = 0; k < voices; ++k) {
        n.pitch[k] = .023f;
        n.velocity[k] = float(k) / 2;
    }
    Recorder r;
    r.step(n, 48000);
    n.mask = 1;
    r.step(n, 48000);
    assert(r.step({}, 48000));
    assert(r.take.valid() && r.take.size == 16);
    assert(r.take.events[0].end == 2 && r.take.events[1].end == 1);
    assert(r.take.events[0].vel == 0 && r.take.events[15].vel == 7.5f);
    r.take.events[0].lane = 16;
    assert(!r.take.valid());
    for (int i = 0; i < 600; ++i) {
        n.mask = i % 2 ? 1 : 3;
        r.step(n, 48000);
    }
    assert(r.overflow && !r.step({}, 48000));
    r.step(n, 48000);
    assert(r.step({}, 48000) && r.take.valid());
}

void graph() {
    Plan p;
    Graph g;
    g.nodes[4].arg = -12;
    assert(!p.compile(g));
    Runtime r;
    auto input = demo(0, 48000);
    assert(std::abs(r.step(p, {input, 0}).notes.pitch[0] + 10.f / 12) < 1e-6);
    auto bad = g;
    bad.nodes[2].arg = 0;
    assert(p.compile(bad) && p.graph == g);
    bad = g;
    bad.nodes[1].src = 4;
    assert(p.compile(bad) && p.graph == g);
    bad = g;
    bad.nodes[2].src = 4;
    assert(p.compile(bad) && p.graph == g);
    // A previous-sample feedback path alternates between its initial zero and one.
    g.nodes[2] = {Invert, 6, 0};
    g.nodes[5] = {Delay, 4, 0};
    g.cv = 6;
    assert(!p.compile(g));
    r = Runtime{};
    for (int i = 0; i < 10; ++i)
        assert(r.step(p, {}).value == float(i % 2));
    g.nodes[4] = {Chance, 1, 50};
    assert(!p.compile(g));
    Runtime a, b;
    for (int i = 0; i < 1000; ++i) {
        auto x = a.step(p, {input, 0}).notes.mask;
        assert(x == a.step(p, {input, 0}).notes.mask);
        assert(x == b.step(p, {input, 0}).notes.mask);
        a.step(p, {});
        b.step(p, {});
    }
}
int main() {
    for (int rate : {44100, 48000, 96000})
        reference(rate);
    dense();
    graph();
    std::puts("Score: capture, replay, unison, capacity, graph, feedback and seeded chance passed");
}
