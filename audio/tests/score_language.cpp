#include "../src/score/language.hpp"
#include "../src/score/send.hpp"
#include <cassert>
#include <cstdio>
using namespace score;
int main() {
    Document p3;
    Transfer copy;
    auto check = [&](std::string notes) {
        Plan plan;
        auto doc = Reader(p3).read("(score \"Test\" (let a (omn \"" + notes + "\")) (out poly 1 a))");
        assert(compileDocument(doc, plan).empty());
        return copy.read(plan);
    };
    assert(check("e c4 f stacc e4 stacc g4 stacc b4 stacc a4 stacc g4 stacc d4 stacc e4 stacc").empty());
    assert(copy.width == 1 && copy.steps == 8 && copy.units == 4 && copy.rows[7].velocity == 80);
    assert(check("e c4e4g4 stacc -e d4 stacc").empty());
    assert(copy.width == 3 && copy.rows[1].count == 0 && copy.rows[0].pitch[2] == 7);
    assert(check("e c4d4e4f4g4a4b4c5 stacc").empty() && copy.width == 8);
    assert(check("e c4d4e4f4g4a4b4c5d5 stacc").find("8 voices") != std::string::npos);
    assert(check("q c4").find("stacc") != std::string::npos);
    assert(!check("e c4 stacc q d4 stacc").empty());
    assert(!check("-q").empty());
    std::string longLine = "s";
    for (int i = 0; i < 64; ++i)
        longLine += " c4 stacc";
    assert(check(longLine).empty());
    assert(!check(longLine + " c4 stacc").empty());
    auto timeline = Reader(p3).read(R"((score "P6" (tempo 120)
        (section Morning 1) (section Night 2)
        (let line (curve (0 0) (1 1) (3 0)))
        (let section (current-section))
        (out cv 1 (multiply line (macro 8)))))");
    Plan clock;
    assert(compileDocument(timeline, clock).empty());
    assert(timeline == Reader(timeline).read(timeline.textCode));
    auto rebuilt = Reader(timeline).read(timeline.print());
    assert(rebuilt.curves == timeline.curves && rebuilt.sections == timeline.sections);
    // Only connected parts are calculated.
    auto wired = timeline;
    wired.graph.cv = timeline.find("section");
    Plan parts;
    assert(compileDocument(wired, parts).empty());
    Runtime player, index;
    float knobs[8]{};
    knobs[7] = .5f;
    for (int rate : {44100, 48000, 96000}) {
        assert(player.step(clock, {}, 0, rate, knobs).value == 0.f);
        assert(player.step(clock, {}, rate, rate, knobs).value == .25f);
        assert(player.step(clock, {}, 2 * rate, rate, knobs).value == .5f);
        assert(index.step(parts, {}, 2 * rate, rate).value == 1.f);
        assert(player.step(clock, {}, 4 * rate, rate, knobs).value == .25f);
        assert(player.step(clock, {}, 6 * rate, rate, knobs).value == 0.f);
        assert(index.step(parts, {}, 6 * rate, rate).value == 0.f);
    }
    for (auto invalid : {"(macro 0)", "(macro 9)", "(curve (0 1) (1 1.1))", "(curve (0 0) (0 1))",
                         "(curve (0 0) (2 1))", "(curve (1 1))"}) {
        try {
            Reader(p3).read(string(R"((score "Bad" (out cv 1 )") + invalid + "))");
            assert(false);
        } catch (const std::runtime_error&) {}
    }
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
