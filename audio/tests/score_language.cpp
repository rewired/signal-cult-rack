#include "../src/score/diagnostics.hpp"
#include "../src/score/send.hpp"
#include <cassert>
#include <cstdio>
using namespace score;
int main() {
    Document p3;
    Diagnostics initial;
    initial.check(p3.print(), p3, false, false, true);
    assert(initial.items.empty());
    Document blank;
    blank.clearGraph();
    auto code = blank.print();
    assert(code.find("(let ") == string::npos && code.find("(out ") == string::npos);
    auto restored = Reader(p3).read(code, true);
    for (int i = 0; i < blocks; ++i) assert(!restored.present(i));
    initial.check(code, restored, false, false, true);
    assert(initial.items.empty());
    auto direct = Reader(restored).read(R"((score "Direct" (out poly A in)))");
    assert(direct.present(0) && direct.present(notesJack) && direct.graph.notes == 0);
    initial.check(R"((score "Unwired" (out poly A none)))", restored, false, false);
    assert(!initial.errors && initial.warnings == 1);
    auto unused = p3;
    unused.graph.nodes[5] = {Delay, 4, 0};
    initial.check(unused.print(), unused, false, false, true);
    assert(!initial.errors && initial.warnings == 1);
    for (auto op : {"x", "(transpose 12 x)", "(held x)", "(reverse x)", "(reverse (transpose 12 x))"}) {
        auto doc = Reader(p3).read(string(R"((score "Local" (let x (omn "e c4 stacc d4 stacc e4 stacc f4 stacc" (meter 3 8))) (out poly A )") + op + "))");
        Plan plan;
        assert(compileDocument(doc, plan).empty());
        int id = plan.graph.notes;
        assert(plan.cycle[id] == 12 && plan.formUnits() == 12);
        auto first = plan.render(id, 0, 48000);
        auto repeat = plan.render(id, 36000, 48000);
        assert(first.span == 12 && repeat.onset && repeat.pitch[0] == first.pitch[0]);
        Transfer copy;
        assert(copy.read(plan).empty() && copy.localMeter == sc::Meter::standard(3, 8).pack());
    }
    {
        auto mixedMeter = Reader(p3).read(R"((score "Five" (meter 5 8 (group 3 2))
          (section a 2) (section b 1 (meter 7 8))
          (let x (omn "e c4 d4 e4 f4" (meter 3 8))) (out poly A x)))");
        Plan test;
        assert(compileDocument(mixedMeter,test).empty());
        assert(test.formUnits()==68 && test.grid(12)==1 && test.grid(8)==0);
        assert(test.barAt(120000,48000)==2 && test.barAt(204000,48000)==0);
        assert(test.render(test.graph.notes,36000,48000).pitch[0]==0);
        auto copy = Reader(mixedMeter).read(mixedMeter.print());
        assert(copy.meter==mixedMeter.meter && copy.partMeter==mixedMeter.partMeter && copy.graph==mixedMeter.graph);
        for(auto bad:{"5 8 (group 2 2)","0 8","5 0","4 3","16 2","7 8 (group 0 7)"}) {
            bool refused = false;
            try { Reader(p3).read(string("(score \"x\" (meter ")+bad+"))"); }
            catch(const std::runtime_error&) { refused=true; }
            assert(refused);
        }
    }
    {
        Diagnostics report;
        auto check = [&](std::string code) { report.check(code, p3, false, false); };
        check(u8"(score \"Hülle\"\n  (let vol (makro 1))\n  (let level (macro 9))\n  (out cv 1 vol))");
        assert(report.errors == 2 && report.items[0].row == 2 && report.items[0].column == 13);
        assert(report.items[0].message.find("macro?") != std::string::npos);
        check("(score \"A\" (out poly F (poly-in 3)))");
        assert(!report.errors && !report.warnings && report.items.size() == 2);
        check("(score \"A\" (let spare (macro 3)))");
        assert(!report.errors && report.warnings == 2);
        check("(score \"A\" (out cv 1 (count in)))");
        assert(!report.errors && report.warnings == 1);
        check("(score \"A\" (out poly A (macro 1)))");
        assert(report.errors == 1);
        check("(score \"A\" (out poly A in)");
        assert(report.errors == 1);
        check("(score \"A\" (out cv 1 (macro 1)))");
        assert(report.items.empty());
    }
    {
        const std::string text = u8R"((score "Hülle"
  // (let gain (macro 8))
  (let gain
    (macro 2))
  (out cv 1 (multiply gain (macro 1)))
  (out cv 2 (macro 1))))";
        Reader reader(p3);
        auto parsed = reader.read(text);
        auto slice = [&](int id) {
            auto r = reader.ranges[id];
            assert(r.valid());
            return text.substr(r.begin, r.end - r.begin);
        };
        assert(slice(parsed.find("gain")) == "(macro 2)");
        assert(slice(ports + cvIndex(0)) == "(out cv 1 (multiply gain (macro 1)))");
        int a = parsed.graph.nodes[parsed.graph.cv - 1].aux;
        int b = parsed.graph.route(cvIndex(1));
        assert(a != b && slice(a) == "(macro 1)" && slice(b) == "(macro 1)");
        assert(reader.ranges[a].begin < reader.ranges[b].begin);
    }
    {
        auto io = Reader(p3).read(R"((score "Banks"
            (let chord (poly-in 3)) (let ctl (cv-in 12 16)) (let hit (gate-in 8))
            (let local (cv-in 4 16)) (out poly H chord) (out cv 12 ctl)
            (out cv 4 local) (out trig 12 hit)))");
        Plan plan;
        assert(compileDocument(io, plan).empty());
        auto round = Reader(p3).read(io.print());
        assert(round.graph == io.graph && round.exposed == io.exposed);
        assert(round.graph.route(polyIndex(7)) > 0 && round.graph.route(trigIndex(11)) > 0);
        for (auto line : {"(out poly 1 none)", "(out poly I none)", "(out poly AA none)",
                          "(let a (poly-in 0))", "(let a (cv-in 0))", "(let a (cv-in 13))",
                          "(let a (cv-in 7 0))", "(let a (cv-in 7 17))", "(let a (cv 1))",
                          "(let a (ext-cv 1))", "(out poly 9 none)", "(out cv 13 none)", "(out trig 0 none)",
                          "(out trig 2 none) (out trig 2 none)", "(let a (poly-in 4))",
                          "(let a (gate-in 9))", "(let a (ext-cv 129))", "(let a (cv-b 0))",
                          "(let a (gate-in 1)) (out poly E a)"}) {
            bool failed = false;
            try {
                auto invalid = Reader(p3).read(std::string("(score \"Bad\" ") + line + ")");
                failed = !compileDocument(invalid, plan).empty();
            } catch (...) { failed = true; }
            assert(failed);
        }
    }
    {
        Document previous;
        auto banks = Reader(previous).read(R"((score "Independent"
           (let one (poly-in 1)) (let two (poly-in 2)) (let three (poly-in 3))
           (out poly A one) (out poly B two) (out poly C three) (out poly F in)
           (out cv 1 (cv-in 1)) (out cv 2 (cv-in 4 16))
           (out cv 3 (cv-in 7 3)) (out cv 4 (cv-in 12 16))
           (out trig 2 (gate-in 8)) (out trig 3 (clock))))");
        Plan plan;
        assert(compileDocument(banks, plan).empty());
        assert(Reader(previous).read(banks.print()).graph == banks.graph);
        ExternalInputs ext{};
        Notes local{};
        local.pitch[0] = 1;
        ext.poly[0].pitch[0] = 2;
        ext.poly[1].pitch[0] = 3;
        ext.cv[18] = .7f;
        ext.cv[127] = .9f;
        ext.gate[7] = 1;
        float first[voices]{.1f}, extra[3*voices]{};
        extra[47] = .4f;
        Runtime rt;
        Signal source{};
        for (int i = 0; i < 4; ++i) {
            source.notes.pitch[0] = float(i);
            rt.step(plan, source, Moment{i-1,i,i+1}, 48000, nullptr, first, &ext, extra, &local, true);
            auto route = [&](int id) { return rt.values[plan.graph.route(id)]; };
            for (int k = 0; k < 3; ++k)
                assert(route(polyIndex(k)).notes.pitch[0] == k+1);
            assert(route(polyIndex(5)).notes.pitch[0] == i);
            assert(route(cvIndex(0)).value == .1f && route(cvIndex(1)).value == .4f);
            assert(route(cvIndex(2)).value == .7f && route(cvIndex(3)).value == .9f);
            assert(route(trigIndex(1)).value == 1 && route(trigIndex(2)).value == 1);
        }
    }
    Transfer copy;
    auto check = [&](std::string notes) {
        Plan plan;
        auto doc = Reader(p3).read("(score \"Test\" (let a (omn \"" + notes + "\")) (out poly A a))");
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
         {"(score \"x\" (out poly A bad))", "(score \"x\" (let a (omn \"q c4 trill\")))",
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
        R"((score "Keys" (let chord (omn "q. d4f4a4 p stacc -s bb3 fs4")) (out poly A chord)))");
    assert(compileDocument(chords, p).empty());
    auto chord = chords.graph.notes;
    assert(p.render(chord, 0, 48000).mask == 7 && p.render(chord, 18000, 48000).mask == 0);
    assert(exportOmn(p, chord) == "q. d4f4a4 p stacc -s q. as3 p q. fs4 p");
    auto mixed = Reader(d).read(R"((score "Modulate"
    (let scale (multiply bus bus))
    (let shift (pitch-cv in scale))
    (out poly A shift)
    (out cv 1 (add scale scale))))");
    assert(compileDocument(mixed, p).empty());
    Runtime live;
    auto changed = live.step(p, {demo(0, 48000), .5f});
    assert(std::abs(changed.notes.pitch[0] - 5.f / 12) < 1e-6 && changed.value == .5f);
    assert(Reader(mixed).read(mixed.print()).graph == mixed.graph);
    string arpStart = R"((score "Steps" (tempo 120) (let beat (omn "q c4 c4 c4 c4")) (let harmony (omn "w c4e4g4")) (out poly A (arp beat harmony )";
    for (auto mode : arpWords) {
        auto a = Reader(d).read(arpStart + mode + " 2 0)))");
        assert(compileDocument(a, p).empty());
        assert(Reader(a).read(a.print()).graph == a.graph);
    }
    auto motif = Reader(d).read(arpStart + "(pattern 1 3 2 4) 2 0)))");
    assert(Reader(motif).read(motif.print()).graph == motif.graph);
    assert(compileDocument(motif, p).empty());
    Runtime playing;
    int frame = 0;
    for (int pitch : {0, 7, 4, 12}) {
        auto n = playing.step(p, {}, frame, 48000).notes;
        assert(n.mask == 1 && std::abs(n.pitch[0] * 12 - pitch) < .001f);
        frame += 24000;
    }
    for (auto bad : {"(pattern)", "(pattern 10)", "(pattern 0)", "up 4", "down 1 16", "unknown"}) {
        bool failed = false;
        try { Reader(d).read(arpStart + bad + ")))"); } catch (const std::runtime_error&) { failed = true; }
        assert(failed);
    }
    auto wrong = mixed;
    wrong.graph.nodes[wrong.graph.notes - 1].aux = 0;
    assert(!compileDocument(wrong, p).empty());
    std::puts("Score: Answer, round trip, OMN, events and diagnostics passed");
}
