// Harmony, independent streams, variation, form and articulation.
#include "../src/score/examples.hpp"
#include "../src/score/language.hpp"
#include "../src/score/send.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
using namespace score;
struct Hit {
    double at;
    int lane;
    int pitch;
    float velocity;
    bool operator==(const Hit& b) const {
        return std::abs(at - b.at) < 1e-9 && lane == b.lane && pitch == b.pitch && velocity == b.velocity;
    }
};
struct Lab {
    Document doc;
    Plan plan;
    std::unique_ptr<Runtime> run = std::make_unique<Runtime>();
    int rate = 48000;
    int64_t frame = 0;
    uint16_t before = 0;
    Lab(const string& code, int r = 48000) : rate(r) {
        doc = Reader(Document{}).read("(score \"T\" (tempo 120) " + code + ")");
        assert(compileDocument(doc, plan).empty());
        auto again = Reader(doc).read(doc.print());
        assert(again.graph == doc.graph && again.swing == doc.swing && again.sections == doc.sections);
    }
    // Times in sixteenths. Knob sets macro 1.
    std::vector<Hit> play(double steps, Notes in = {}, float knob = 0) {
        float macros[8]{knob, knob, knob, knob, knob, knob, knob, knob};
        std::vector<Hit> hits;
        double per = rate * 60. / plan.tempo / 4;
        for (int64_t end = frame + int64_t(steps * per); frame < end; ++frame) {
            auto n = run->step(plan, {in, 0}, frame, rate, macros).notes;
            uint16_t rise = n.mask & (~before | n.onset);
            for (int k = 0; k < voices; ++k)
                if (rise & (1 << k))
                    hits.push_back({frame / per, k, int(std::lround(n.pitch[k] * 12)), n.velocity[k]});
            before = n.mask;
        }
        return hits;
    }
};
static Notes chord(std::initializer_list<int> keys) {
    Notes n;
    for (int k : keys) {
        n.pitch[n.lanes] = k / 12.f;
        n.velocity[n.lanes] = 8;
        n.mask |= 1 << n.lanes++;
    }
    return n;
}
static std::vector<int> pitches(const std::vector<Hit>& hits) {
    std::vector<int> out;
    for (auto& h : hits)
        out.push_back(h.pitch);
    return out;
}
using V = std::vector<int>;
int main() {
    {
        sc::Rhythm r;
        assert(r.parse("@s:"+string(64,'x')));
        for(int i=0;i<64;++i) r.set(i,i%4);
        sc::Rhythm copy;
        assert(copy.parse(r.code()) && copy==r);
        copy.rotate(1);
        assert(copy.level(0)==3 && copy.level(32)==3);
        copy.rotate(-1);
        assert(copy==r);
        assert(!copy.parse("@s:"+string(65,'X')));
        for(int n=1;n<=64;++n) for(int h=0;h<=n;++h) {
            r.size=n; r.fill(h);
            int hits=0;
            for(int j=0;j<n;++j) hits+=r.level(j)==0;
            assert(hits==h);
        }
        assert(r.parse("@s:Xxox-"));
        r.duplicate(); assert(r.code()=="@s:Xxox-Xxox-");
        Lab full("(let a (omn \"@s:"+string(63,'x')+"- e c4 d4\")) (out poly A a)");
        auto ph=full.plan.phrases[full.doc.graph.notes];
        assert(ph.written==2 && ph.size==64 && full.play(64).size()==63);
        Lab follow("(let a (omn \"@s+:X- e c4 d4 f4 g4\")) (out poly A a)");
        assert(follow.play(4).size()==3);
        Lab shortGrid("(let a (omn \"@s:X- e c4 d4 f4 g4\")) (out poly A a)");
        assert(shortGrid.play(4).size()==2);
    }
    {
        assert(duration("q..")==14 && duration("z.")==1.5 && duration("e5")==0);
        Lab pulse(R"code((meter 7 8 (group 2 2 3)) (let a (omn "(tuplet 3 7 e c4 g4 d4)")) (out poly A a))code");
        auto hits=pulse.play(14*4);
        assert(hits.size()==12);
        for(int i=0;i<12;++i) assert(std::abs(hits[i].at-i*14./3)<.0002);
        Lab beat(R"((beat q.) (swing-grid e) (let a (omn "et e5 f5 g5 -et z.. d5")) (out poly A a))");
        assert(beat.plan.tempo==180 && beat.plan.swingUnit==4);
        Lab tied(R"((meter 5 8) (let a (omn "h c4 q d4 ~ e d4 e f4")) (out poly A a))");
        assert(tied.play(16).size()==3);
        Lab mask(R"((meter 7 8) (let a (omn "@bar:Xox-x e c4 d4 g4 a4 b4")) (out poly A a))");
        auto h=mask.play(14);
        assert(h.size()==4 && h[0].velocity>h[1].velocity);
        for(auto f:{"et","e5t","e7t","e9t"}) {
            int n=f[1]=='t'?3:f[1]-'0';
            string body=f;
            for(int i=0;i<n;++i) body+=" e5";
            Lab run("(let a (omn \""+body+"\")) (out poly A a)");
            assert(int(run.play(n==3?4:n==9?16:8).size())==n);
        }
    }
    for (int rate : {44100, 48000, 96000}) {
        // Written harmony first, then the hand, then still the hand after release.
        Lab key("(let r (latch in (omn \"w d4\"))) (let a (key (omn \"q c3 e3\") r)) (out poly A a)", rate);
        assert(pitches(key.play(8)) == (V{-10, -6}));
        assert(pitches(key.play(8, chord({5}))) == (V{-7, -3}));
        assert(pitches(key.play(8)) == (V{-7, -3}));
    }
    {
        // A chord change waits for the next attack.
        Lab hold("(let a (key (omn \"h c4\") in)) (out poly A a)");
        assert(pitches(hold.play(4, chord({0}))) == V{0});
        assert(hold.play(3.9, chord({7})).empty());
        assert(pitches(hold.play(.2, chord({7}))) == V{7});
    }
    {
        // Uneven release keeps the chord. Holding on to one key selects it after 62.5 ms.
        Lab latch("(let l (latch in)) (out poly A l)");
        latch.play(1, chord({2, 5, 9}));
        auto rest = chord({2, 5, 9});
        rest.mask = 1;
        latch.play(.1, rest);
        latch.play(4);
        assert(latch.before == 7);
        latch.play(1, chord({2, 5, 9}));
        latch.play(2, rest);
        assert(latch.before == 1);
    }
    {
        Lab arp("(let a (arp (omn \"s c4 d4 e4 f4 c5 cs4 c3 g4\") in)) (out poly A a)");
        assert(pitches(arp.play(8, chord({9, 2, 5}))) == (V{2, 5, 9, 14, 14, 3, -10, 17}));
        Lab fit("(let a (fit (omn \"s c4 d4 e4 g4 b4 c3\") in)) (out poly A a)");
        assert(pitches(fit.play(6, chord({2, 5, 9}))) == (V{2, 2, 5, 5, 9, -10}));
    }
    {
        // Four attacks and five colours meet again after twenty attacks. Rests consume no colour.
        Lab weave("(let a (weave (omn \"q c4 ff e c4 mp c4 h c4\") (omn \"q d4 f4 -q a4 c5 e5\"))) (out poly A a)");
        auto hits = weave.play(16 * 6);
        assert(hits.size() == 24);
        const V colours{2, 5, 9, 12, 16};
        for (int i = 0; i < 24; ++i)
            assert(hits[i].pitch == colours[i % 5] && hits[i].velocity == (i % 4 ? 5.f : 10.f));
        Lab wide("(let a (weave (omn \"q c4\") (omn \"q d4 f4a4 \"))) (out poly A a)");
        assert(pitches(wide.play(8)) == (V{2, 5, 9}));
    }
    {
        // Zero is the original. One variation repeats for its block and is reproducible.
        const char* code = "(let a (mutate (omn \"s c4 stacc d4 stacc e4 stacc f4 stacc\") (macro 1) 2)) (out poly A a)";
        Lab dry(code), wet(code), again(code);
        assert(pitches(dry.play(8)) == (V{0, 2, 4, 5, 0, 2, 4, 5}));
        auto first = wet.play(16, {}, .5f), second = wet.play(16, {}, .5f), third = wet.play(16, {}, .5f);
        assert(pitches(first) == pitches(second) && pitches(second) != pitches(third));
        assert(first[0].pitch == 0 && pitches(first) != (V{0, 2, 4, 5, 0, 2, 4, 5, 0, 2, 4, 5, 0, 2, 4, 5}));
        assert(pitches(again.play(48, {}, .5f)).size() == first.size() * 2 + third.size());
    }
    {
        Lab roll("(let a (stutter (omn \"q c4 stacc\") (macro 1))) (out poly A a)");
        assert(roll.play(16).size() == 4);
        assert(roll.play(16, {}, 1).size() >= 12);
        assert(roll.play(16).size() <= 5);
    }
    {
        // Sections switch material in both directions and loop.
        Lab form("(section A 1) (section B 1) (let a (during A (omn \"h c4\") (omn \"h g4\"))) (out poly A a)");
        assert(pitches(form.play(48)) == (V{0, 0, 7, 7, 0, 0}));
        // Mixed parts keep their lanes, even through rests and unequal chords.
        Lab mix("(let a (mix (omn \"q c4e4 -q\") (omn \"e g4\"))) (out poly A a)");
        for (auto& h : mix.play(16))
            assert(h.pitch == 7 ? h.lane == 2 : h.lane < 2);
    }
    {
        // leg keeps the gate up but reports the attack. trem repeats every 32nd. marc is louder.
        Lab leg("(let a (omn \"q c4 leg d4 marc e4 trem -q\")) (out poly A a)");
        auto hits = leg.play(16);
        assert(hits.size() == 10 && hits[1].at == 4 && hits[1].velocity == 8.5f && hits[3].at == 8.5);
        Plan& p = leg.plan;
        assert(exportOmn(p, leg.doc.graph.notes) == "q c4 mf leg q d4 mf marc q e4 mf trem -q");
        int lows = 0;
        for (int f = 0; f < 24000; ++f)
            lows += !p.render(leg.doc.graph.notes, f, 48000).mask;
        assert(!lows);
        Transfer copy;
        assert(!copy.read(p).empty());
    }
    for (int rate : {44100, 48000, 96000}) {
        Lab swing("(swing 66) (let a (omn \"s c4\")) (out poly A a)", rate);
        auto hits = swing.play(16);
        assert(hits.size() == 16);
        for (int i = 0; i < 16; ++i)
            assert(std::abs(hits[i].at - (i + (i % 2 ? .32 : 0))) < .01);
    }
    {
        Lab cv("(let a (omn \"q c4 ff marc c4 pp\")) (out poly A a) (out cv 1 (accents a))");
        cv.play(.01);
        assert(cv.run->values[cv.doc.graph.cv].value > .95f);
        cv.play(4.5);
        assert(cv.run->values[cv.doc.graph.cv].value < .1f);
    }
    {
        // Editing one part keeps a played chord in an untouched latch.
        Lab live("(let l (latch in (omn \"w c4\"))) (let a (key (omn \"q c4\") l)) (out poly A a)");
        live.play(1, chord({4}));
        auto next = Reader(live.doc).read(
            "(score \"T\" (let l (latch in (omn \"w c4\"))) (let a (key (omn \"q d4\") l)) (out poly A a))");
        Plan plan;
        assert(compileDocument(next, plan).empty());
        live.run->adopt(live.plan, plan);
        live.plan = plan;
        live.play(4);
        assert(pitches(live.play(4)) == V{6});
    }
    {
        // Keys that are down at the start are harmony without being attacks.
        Lab ready("(let a (key (omn \"q c4\") (latch in (omn \"w d4\")))) (out poly A a)");
        auto keys = chord({5, 9});
        keys.down = keys.mask;
        keys.mask = 0;
        assert(pitches(ready.play(8, keys)) == (V{5, 5}));
        assert(pitches(ready.play(4)) == V{5});
        Lab direct("(let a (arp (omn \"q c4 d4\") in)) (out poly A a)");
        assert(pitches(direct.play(8, keys)) == (V{5, 9}));
        // Doubled chord tones count once.
        Lab twice("(let a (arp (omn \"s c4 d4 e4\") in)) (out poly A a)");
        assert(pitches(twice.play(3, chord({0, 0, 4}))) == (V{0, 4, 12}));
    }
    {
        // A written rhythm finds its colour at any position, in any order.
        Lab map("(let a (weave (omn \"q c4 -e e c4\") (omn \"q c4 -q d4 e4\"))) (out poly A a)");
        auto at = [&](int step) {
            int64_t f = step * 6000 + 50;
            map.run->step(map.plan, {}, Moment{-1, f, f + 1}, 48000);
            auto n = map.run->step(map.plan, {}, Moment{f, f + 1, f + 2}, 48000).notes;
            return int(std::lround(n.pitch[0] * 12));
        };
        const V forward{at(0), at(6), at(8), at(14), at(16), at(22), at(24)};
        assert(forward == (V{0, 2, 4, 0, 2, 4, 0}));
        assert(at(14) == 0 && at(6) == 2 && at(22) == 4 && at(0) == 0);
    }
    {
        // Unconnected parts rest. They start fresh once an edit connects them.
        const string parts = "(let a (omn \"q c4\")) (let b (weave (omn \"q c4\") (omn \"q d4 e4 f4\")))"
                             " (let c (delay (add (level b) c))) ";
        Lab idle(parts + "(out poly A a)");
        assert(idle.plan.length == 7 && idle.plan.liveCount == 1);
        idle.play(8);
        int b = idle.doc.find("b");
        assert(idle.run->cells[b].index == -1);
        auto next = Reader(idle.doc).read("(score \"T\" (tempo 120) " + parts + "(out poly A b) (out cv 1 c))");
        Plan plan;
        assert(compileDocument(next, plan).empty() && plan.liveCount == 6);
        idle.run->adopt(idle.plan, plan);
        idle.plan = plan;
        assert(pitches(idle.play(12)) == (V{5, 2, 4}));
        // Back to rest and in again.
        Plan away;
        assert(compileDocument(idle.doc, away).empty());
        idle.run->adopt(plan, away);
        idle.run->adopt(away, plan);
        assert(idle.run->cells[b].index == -1);
    }
    {
        // A variation on one lane leaves held notes on other lanes alone.
        Lab held("(let a (mutate (mix (omn \"w c3\") (omn \"s c5 stacc\")) (macro 1) 1)) (out poly A a)");
        float knobs[8]{1};
        float before = 0;
        for (int f = 0; f < 95000; ++f) {
            auto n = held.run->step(held.plan, {}, f, 48000, knobs).notes;
            assert(!f || n.pitch[0] == before);
            before = n.pitch[0];
        }
    }
    {
        // A repeated section name plays the same part again.
        Lab form("(section A 1) (section B 1) (section A 1) (let a (during A (omn \"w c4\") (omn \"w g4\")))"
                 " (out poly A a)");
        assert(pitches(form.play(48)) == (V{0, 7, 0}));
    }
    {
        // Pitch, velocity and channels survive rests, so envelope tails stay in tune.
        Lab rests("(let a (omn \"q c3e3g3 ff -q d3 -q\")) (out poly A a)");
        OutputLanes out;
        for (int f = 0; f < 96000; ++f) {
            auto gates = out.step(rests.plan.render(rests.doc.graph.notes, f, 48000));
            assert(out.channels == 3 && out.pitch[2] == -5.f / 12 && out.velocity[0] == 10);
            assert(bool(gates) == (f % 48000 < 23999));
            assert(out.pitch[0] == (f < 48000 ? -1.f : -10.f / 12));
        }
    }
    for (auto bad : {"(let a (during X (omn \"q c4\")))", "(let a (weave (omn \"q c4\") in))", "(swing 80)",
                     "(let a (omn \"q c4 leg stacc\"))", "(let a (mutate in (macro 1) 0))", "(let a (key in (macro 1)))"}) {
        bool failed = false;
        try {
            Reader(Document{}).read(string("(score \"Bad\" ") + bad + ")");
        } catch (const std::runtime_error& e) {
            failed = true;
        }
        assert(failed);
    }
    for (auto& e : examples) {
        auto doc = Reader(Document{}).read(e.code);
        Plan plan;
        assert(compileDocument(doc, plan).empty());
        assert(Reader(doc).read(doc.print()).graph == doc.graph);
        for (int i = 1; i <= slots; ++i)
            if (doc.graph.nodes[i - 1].op == Omn)
                std::printf("%-14s %-8s %g beats\n", e.name, doc.ids[i].c_str(), plan.phrases[i].span / 8.);
        auto run = std::make_unique<Runtime>();
        int attacks = 0;
        uint16_t before = 0;
        for (int f = 0; f < 48000 * 8; ++f) {
            auto n = run->step(plan, {}, f, 48000).notes;
            attacks += bool(n.mask & (~before | n.onset));
            before = n.mask;
            for (int k = 0; k < n.lanes; ++k)
                assert(std::isfinite(n.pitch[k]) && std::abs(n.pitch[k]) <= 5);
        }
        assert(attacks > 8);
    }
    std::puts("Score: harmony, streams, variation, form, articulation and examples passed");
}
