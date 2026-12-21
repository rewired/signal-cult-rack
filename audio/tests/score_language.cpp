#include "../src/score/language.hpp"
#include <cassert>
#include <cstdio>
using namespace score;
int main() {
    Document p3;
    auto parsed = Reader(p3).read(p3.print());
    assert(parsed.graph == p3.graph);
    auto d = Reader(p3).read(example);
    Plan p;
    assert(compileDocument(d, p).empty());
    int a = d.graph.notes;
    assert(a > 0 && p.phrases[a].span == 32);
    assert(exportOmn(p, a) == "-q q c4 f e a3 mp e f3 mp q d3 mp");
    Runtime r;
    for (int t = 0; t < 96000; ++t) {
        auto n = r.step(p, {}, t, 48000).notes;
        int pitch = t < 48000 ? 0 : t < 60000 ? -3 : t < 72000 ? -7 : -10;
        bool active = t >= 24000 && t != 47999 && t != 59999 && t != 71999 && t != 95999;
        assert(bool(n.mask) == active);
        if (active)
            assert(std::abs(n.pitch[0] * 12 - pitch) < 1e-5);
    }
    assert(Reader(d).read(d.print()).graph == d.graph);
    for (auto invalid :
         {"(score \"x\" (out poly 1 bad))", "(score \"x\" (let a (omn \"q c4 trill\")))",
          "(score \"x\" (let a (count a)))", "(score \"x\" (let a (held a)))", "(score \"x\" (tempo 0))"}) {
        bool failed = false;
        try {
            Reader(d).read(invalid);
        } catch (const std::runtime_error&) {
            failed = true;
        }
        assert(failed);
    }
    auto chords = Reader(d).read(
        R"((score "Keys" (let chord (omn "q. d4f4a4 p stacc -s bb3 fs4")) (out poly 1 chord)))");
    assert(compileDocument(chords, p).empty());
    auto chord = chords.graph.notes;
    assert(p.render(chord, 0, 48000).mask == 7 && p.render(chord, 18000, 48000).mask == 0);
    assert(exportOmn(p, chord) == "q. d4f4a4 p stacc -s q. as3 p q. fs4 p");
    auto mixed = Reader(d).read(R"((score "Modulate"
    (let scale (multiply bus bus))
    (let shift (pitch-cv in scale))
    (out poly 1 shift)
    (out cv 1 (add scale scale))))");
    assert(compileDocument(mixed, p).empty());
    Runtime live;
    auto changed = live.step(p, {demo(0, 48000), .5f});
    assert(std::abs(changed.notes.pitch[0] - 5.f / 12) < 1e-6 && changed.value == .5f);
    assert(Reader(mixed).read(mixed.print()).graph == mixed.graph);
    auto wrong = mixed;
    wrong.graph.nodes[wrong.graph.notes - 1].aux = 0;
    assert(!compileDocument(wrong, p).empty());
    std::puts("Score: Answer, round trip, OMN, events and diagnostics passed");
}
