// Boundary, persistence and state-transition tests for Score.
#include "../src/score/language.hpp"
#include "../src/score/transport.hpp"
#include <cassert>
#include <cstdio>

using namespace score;

static void persistence() {
    Document d;
    d.graph.nodes[6] = {Omn};
    d.omn[7] = "-q\r\n\t-q\n-q";
    assert(validateProgram(d).empty());
    const auto restored = Reader(d).read(d.print());
    assert(restored.omn[7] == flatOmn(d.omn[7]));
    string legacy = d.print();
    legacy.replace(legacy.find("-q  "), 4, "-q\r\n");
    const auto recovered = Reader(d).read(legacy, true);
    assert(Reader(recovered).read(recovered.textCode).omn == restored.omn);
    Plan plan;
    assert(compileDocument(restored, plan).empty() && plan.phrases[7].size == 3);
    const auto code = "//" + string(32680, 'x') + "\n(score \"test\" (let unused (macro 1)))";
    auto edited = Reader(d).read(code);
    assert(validateProgram(edited).empty());
    edited.textCode.clear();
    assert(Reader(edited).read(edited.print(), true).graph == edited.graph);
    assert(validateProgram(edited).find("32 KB") != string::npos);
    d.comments = "//\n";
    d.comments.insert(2, maxProgramBytes - d.print().size(), 'x');
    assert(d.print().size() == maxProgramBytes && validateProgram(d).empty());
    d.comments.insert(2, 1, 'x');
    assert(!validateProgram(d).empty());
}

static void transport(int rate) {
    Plan p;
    PhaseFollower ramp;
    Moment at;
    for (double phase : {0., .499, .499, .75, .99999, 1., 1.}) {
        ramp.step(phase, 32, 120, rate, at);
        assert(p.turns(at.now, rate, 32) == 0);
        if (phase == 1.) {
            assert(at.now == 2 * rate - 1);
            Plan receiver;
            receiver.tempo = 60;
            auto received = convert(at, 120, 60);
            assert(receiver.phase(received.now, rate, 32) > .9999);
        }
    }
    ramp.step(0., 32, 120, rate, at);
    assert(p.turns(at.now, rate, 32) == 1);
    ramp.step(1., 32, 120, rate, at);
    assert(at.backward && convert(at, 120, 60).backward && at.now == 2 * rate - 1);

    p.phrases[1] = {0, 3, 32, 3};
    for (int i = 0; i < 3; ++i) {
        p.groups[i].count = 1;
        p.groups[i].end = 16 + 8 * i;
    }
    ramp.restart();
    ramp.step(0., 32, 120, rate, at);
    for (int i = 0; i < 5; ++i) {
        ramp.step(.5 - 1. / rate, 32, 120, rate, at);
        assert(p.render(1, p.warp(at, rate), rate).mask == 1);
    }
    p.groups[2].legato = true;
    const auto reverse = p.warp({rate, rate - 1, rate - 1, true}, rate);
    assert(!p.render(1, reverse, rate).slide);
    p.groups[1].legato = true;
    assert(p.render(1, reverse, rate).slide);

    ClockFollower c;
    c.listen(true, 0);
    c.listen(true, .5);
    c.restart();
    assert(c.period == .5);
    c.forgetSource();
    assert(!c.step(24, 120, rate, at));
    c.listen(true, 0);
    assert(c.step(24, 120, rate, at) && at.now == 0);
    c.listen(false, .019);
    assert(c.step(24, 120, rate, at) && at.now == framesAt(.038, 120, rate));
}

static void gestures() {
    Notes n;
    n.lanes = n.mask = n.onset = 1;
    Recorder r;
    for (int i = 0; i < 3; ++i) {
        n.slide = i == 2;
        n.velocity[0] = float(i + 1);
        assert(!r.step(n, 48000));
        auto hold = n;
        hold.onset = hold.slide = 0;
        assert(!r.step(hold, 48000));
    }
    assert(r.step({}, 48000) && r.take.valid() && r.take.size == 3);
    Player player;
    GateEdge edge;
    for (int i = 0; i <= 6; ++i) {
        auto played = player.at(r.take, i, 48000);
        assert(played.onset == (i < 6 && i % 2 == 0));
        assert(played.slide == (i == 4));
        assert(edge.step(played) == (i != 2 && i < 6));
    }
    assert(player.at(r.take, 5, 48000).onset);
    assert(!player.at(r.take, 4, 48000).onset);
    assert(player.at(r.take, 3, 48000).slide);
}

static void polyphony() {
    Graph g;
    g.nodes.fill(Node{});
    g.nodes[0] = {Held, 0};
    g.nodes[1] = {Mix, 1, 0, 1};
    g.notes = 2;
    g.cv = -1;
    Plan p;
    assert(!p.compile(g));
    Runtime r;
    Signal in;
    in.notes.mask = 1;
    in.notes.lanes = 16;
    assert(r.step(p, in).notes.mask == 1);
    in.notes.lanes = 1;
    assert(r.step(p, in).notes.mask == 3);
    in.notes.lanes = 2;
    in.notes.down = 2;
    auto mixed = r.step(p, in).notes;
    assert(mixed.mask == 5 && mixed.down == 10);
    g.nodes[0] = {Omn};
    g.nodes[1] = {Weave, 0, 0, 1};
    assert(!p.compile(g));
    p.phrases[1] = {0, 1, 8, 1};
    p.groups[0].count = 1;
    p.groups[0].end = 8;
    in.notes.velocity[0] = 2;
    in.notes.velocity[1] = 9;
    Runtime weave;
    assert(weave.step(p, in).notes.velocity[0] == 2);
    g.nodes[0] = {Held, 0};
    g.nodes[1] = {Latch, 1};
    assert(!p.compile(g));
    Runtime latch;
    assert(latch.step(p, in).notes.mask);
    g.nodes[0].src = -1;
    Plan next;
    assert(!next.compile(g));
    latch.adopt(p, next);
    assert(!latch.step(next, in).notes.mask);
}

void reverseTupletBoundary() {
    Document base;
    auto doc = Reader(base).read(
        R"((score "RevTuplet" (let x (omn "q7t c4 d4 e4 f4 g4 a4 b4")) (out poly A (reverse x))))");
    Plan plan;
    string err = compileDocument(doc, plan);
    assert(err.empty());
    // Find the reversed phrase and verify its last group aligns with span.
    for (int id = 0; id < int(std::size(plan.phrases)); ++id) {
        const auto& p = plan.phrases[id];
        if (!p.size)
            continue;
        assert(plan.groups[p.first + p.size - 1].end == p.span);
        for (int rate : {44100, 48000, 96000}) {
            const int64_t unit = int64_t(rate) * 60;
            const int64_t period = int64_t(std::llround(p.span * unit));
            assert(period > 0);
            auto n = plan.render(id, Moment{period - 2, period - 1, period, false}, rate);
            assert(n.lanes > 0);
        }
    }
}

int main() {
    persistence();
    for (int rate : {44100, 48000, 88200, 96000, 192000})
        transport(rate);
    gestures();
    polyphony();
    reverseTupletBoundary();
    const string line = u8"ä—音😀";
    assert(columns(line, 0, int(line.size())) == 4);
    for (int i = 0; i < int(line.size()); i = nextChar(line, i))
        assert(prevChar(line, nextChar(line, i)) == i);
    for (int i = 0; i < 8; ++i)
        assert(singleMacro(1u << i));
    assert(!singleMacro(0) && !singleMacro(129));
    std::puts("Score: persistence, transport, capture, polyphony and editor passed");
}
