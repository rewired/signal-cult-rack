#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/drift/plugin.cpp"
#include "playing_drift.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>

#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        if (!(condition)) {                                                                                  \
            std::fprintf(stderr, "%s:%d failed %s\n", __FILE__, __LINE__, #condition);                       \
            std::exit(EXIT_FAILURE);                                                                         \
        }                                                                                                    \
    } while (false)

static void step(Drift& d, int frame, int rate = 48000) {
    d.process({float(rate), 1.f / rate, frame});
}

static void pulse(Drift& d, int frame, bool high, int rate) {
    d.inputs[0].channels = 1;
    d.inputs[0].setVoltage(high ? 10.f : 0.f);
    step(d, frame, rate);
}

static void transport(int rate, int bpm) {
    PlayingDrift d;
    d.put(Bpm, bpm);
    d.put(FormOn, 1);
    d.put(FormLoop, 0);
    d.put(ChordAt, 1);
    d.put(Ending, 1);
    int f = 0;
    while (d.val(Run) && f < rate * 3)
        step(d, f++, rate);
    CHECK(!d.val(Run) && d.waiting && d.clockCount == 0 && d.beat == 0);
    d.put(Run, 1);
    step(d, f++, rate);
    CHECK(d.v[0].line.head == 0 && d.clockCount == 1 && !d.waiting);
    d.put(FormOn, 1);
    d.put(ChordAt + 2, 3);
    d.perform(QueuePart | (2 << 4));
    d.inputs[4].channels = 1;
    d.inputs[4].setVoltage(5.f);
    d.put(Run, 0);
    d.put(Reset, 1);
    step(d, f++, rate);
    d.put(Reset, 0);
    d.put(Run, 1);
    step(d, f, rate);
    CHECK(d.formPos == 0 && d.nextPart == -1);
    CHECK(d.val(trackParamId(0, Seed)) == 500 && d.v[0].pending == -1);
}

static void clockGap(int rate, int gap) {
    PlayingDrift d;
    d.put(trackParamId(0, Rate), 20);
    const int beat = rate / 2, resume = beat * (1 + gap);
    for (int i = 0; i <= resume; ++i)
        pulse(d, i, i == 0 || i == beat || i == resume, rate);
    CHECK(std::abs(d.period - .5) < 1e-5);
    int start = d.v[0].line.index;
    for (int i = resume + 1; i < resume + beat; ++i)
        pulse(d, i, false, rate);
    CHECK(d.v[0].line.index == start + 3);
    // A real tempo change must lock after the second slow interval.
    for (int i = resume + beat; i <= resume * 2 - beat; ++i)
        pulse(d, i, i == resume * 2 - beat, rate);
    CHECK(std::abs(d.period - .5 * gap) < 1e-5);
    d.put(trackParamId(0, Length), 1);
    d.put(trackParamId(0, Rate), 0);
    d.resetPlayback();
    pulse(d, 0, true, rate);
    CHECK(d.outputs[3].getVoltage() == 10);
    for (int i = 1; i <= rate; ++i)
        pulse(d, i, false, rate);
    for (int jack : {1, 3, 32})
        CHECK(d.outputs[jack].getVoltage() == 0);
}

static void form() {
    PlayingDrift d;
    d.put(FormOn, 1);
    d.put(LoopThrough, 2);
    d.put(ChordAt, 1);
    d.put(ChordAt + 2, 3);
    for (int i = 0; i < 10; ++i) {
        d.advanceForm();
        CHECK(d.formPos == 0);
    }
    d.perform(FinishLoop);
    d.advanceForm();
    CHECK(d.formPos == 2);
    d.rewindForm();
    d.put(JumpAt, 3);
    d.advanceForm();
    d.advanceForm();
    CHECK(d.formPos == 2);
    d.rewindForm();
    d.put(ChordAt, 0);
    d.advanceForm();
    CHECK(d.formPos == -1);
    d.put(ChordAt, 1);
    d.put(SceneAt, 1);
    d.storeScene(0);
    d.put(Bpm, 140);
    d.put(MacroInput, 4);
    d.inputs[WeightIn].channels = 1;
    d.inputs[WeightIn].setVoltage(1.875f);
    step(d, 0);
    CHECK(d.val(Bpm) == 120 && !d.launch(1));
}

static void capture() {
    for (int gain : {5, 50, 100, 150, 200}) {
        for (int offset : {-20, 0, 10, 100}) {
            PlayingDrift d;
            d.put(trackParamId(0, Offset), offset);
            d.put(trackParamId(0, Gain), gain);
            d.put(Scale, 12);
            d.pattern[0].cell[0] = Cell{140}.pack();
            for (int pass = 0; pass < 3; ++pass) {
                d.resetPlayback();
                step(d, 0);
                CHECK(std::abs(d.outputs[0].getVoltage() - std::min(10.f, gain * .01f + offset * .1f)) <
                      .0001f);
                CHECK(Cell::unpack(d.tape[0][0]).pitch == 140);
                d.recordedBars = 1;
                d.barStart = 64;
                d.lengths[0] = 16;
                d.recallBars(0);
                CHECK(Cell::unpack(d.pattern[0].cell[0]).pitch == 140);
            }
        }
    }
    PlayingDrift d;
    d.put(Scale, 12);
    d.pattern[0].cell[0] = Cell{128}.pack();
    d.pattern[0].cell[1] = Cell{140}.pack();
    d.pattern[0].art[1] = Articulation{0, 0, 0, 0, 0, 0, 7}.pack();
    for (int i = 0; i <= 24000; ++i)
        step(d, i);
    CHECK(d.outputs[0].getVoltage() == 0 && Cell::unpack(d.tape[0][4]).pitch == 140);
    d.recordedBars = 2;
    d.barStart = 128;
    d.lengths[0] = d.lengths[1] = 16;
    d.takeCommand(0, Grab);
    CHECK(Cell::unpack(d.takes[0].cells[4]).pitch == 140);
    d.put(RecordExternal, 1);
    d.resetPlayback();
    d.inputs[ChordIn].channels = 2;
    d.inputs[FillIn].channels = 1;
    int frame = 0;
    for (float v : {0.f, 1.1f, .8f, 1.1f, .1f, 1.f}) {
        d.inputs[FillIn].setVoltage(v);
        step(d, frame++);
    }
    for (int t : {0, 1})
        CHECK(Cell::unpack(d.tape[t][0]).repeats == 2);
}

static void takesAndReset() {
    PlayingDrift d;
    step(d, 0);
    d.v[0].count = 12;
    d.v[0].noteEvent.tied = d.v[0].noteEvent.hit = true;
    d.takes[0].ready = true;
    d.takes[0].queued = Audition;
    d.switchTakes();
    d.readControls(0);
    CHECK(!d.v[0].noteEvent.tied && !d.v[0].count);
    for (int i = 0; i <= 31 * 6000; ++i) {
        step(d, i + 1);
        CHECK((d.outputs[3].getVoltage() > 0) == (i == 31 * 6000));
    }
    d.takes[0].queued = Original;
    d.switchTakes();
    CHECK(!d.v[0].eos && !d.v[0].count);
    d.put(Hold, 1);
    d.put(FillButton, 1);
    step(d, 200000);
    CHECK(d.frozen && d.filling && d.view[0].gate);
    d.resetPlayback();
    CHECK(!d.frozen && !d.filling && !d.view[0].gate);
    step(d, 200001);
    CHECK(d.frozen && d.filling && d.view[0].gate && d.outputs[1].getVoltage() == 10);
}

static void linkedChain(bool stopClock, bool external) {
    auto chain = std::make_unique<PlayingDrift[]>(4);
    auto& leader = chain[0];
    leader.put(StopClock, stopClock);
    for (int k = 0; k < 4; ++k) {
        chain[k].put(trackParamId(1, Rate), 20);
        chain[k].put(trackParamId(2, Rate), 6);
    }
    leader.put(Bpm, 60);
    leader.storeScene(1);
    leader.put(Bpm, 120);
    leader.requested = 1;
    for (int k = 1; k < 4; ++k) {
        chain[k].put(LinkLeft, 1);
        chain[k - 1].rightExpander.module = &chain[k];
        chain[k].leftExpander.module = &chain[k - 1];
    }
    chain[3].storeScene(1);
    chain[3].activeScene = -1;
    for (int i = 0; i <= 4200; ++i) {
        leader.put(Hold, (i >= 250 && i < 1280) || (i >= 1500 && i < 1700));
        leader.put(Reset, i == 2800);
        if (external)
            pulse(leader, i, i % 500 == 0, 1000);
        else
            step(leader, i, 1000);
        for (int k = 1; k < 4; ++k) {
            auto& link = chain[k].leftExpander;
            std::swap(link.consumerMessage, link.producerMessage);
            step(chain[k], i + k, 1000);
            CHECK(chain[k].period == leader.period && chain[k].clockCount == leader.clockCount);
            CHECK(chain[k].outputs[32].getVoltage() == leader.outputs[32].getVoltage());
            for (int t = 0; t < 3; ++t) {
                CHECK(chain[k].v[t].line.head == leader.v[t].line.head);
                CHECK(std::abs(chain[k].v[t].phase - leader.v[t].phase) < 1e-8);
            }
        }
    }
    CHECK(chain[3].activeScene == 1);
    for (int k = 0; k < 4; ++k)
        chain[k].leftExpander.module = chain[k].rightExpander.module = nullptr;
}

static void earlySeedAndLinkLoss() {
    PlayingDrift d;
    d.put(trackParamId(0, Length), 2);
    d.pattern[0].cell[0] = Cell{128, 0, 0, 0, 5, -5}.pack();
    d.pattern[0].cell[1] = 1;
    for (int f = 0; f <= 1000; ++f) {
        if (f == 600)
            d.perform(RecallSeed | (500 << 8));
        step(d, f, 1000);
        if (f >= 600 && f < 1000)
            CHECK(!d.view[0].gate);
    }
    CHECK(d.view[0].gate && d.v[0].line.lastSeed == 500);
    auto follower = std::make_unique<Drift>();
    follower->put(Run, 1);
    follower->put(LinkLeft, 1);
    follower->leftExpander.module = &d;
    d.rightExpander.module = follower.get();
    step(*follower, 0);
    CHECK(!follower->v[0].started);
    d.processBypass({1000, .001f, 1001});
    auto& link = follower->leftExpander;
    std::swap(link.consumerMessage, link.producerMessage);
    step(*follower, 1002, 1000);
    CHECK(!follower->v[0].started && !follower->outputs[32].getVoltage());
    d.rightExpander.module = link.module = nullptr;
    step(*follower, 1003, 1000);
    CHECK(follower->v[0].started);
}

static void snapshotAndQueue() {
    PlayingDrift d;
    for (int i = 0; i < 256; ++i)
        CHECK(d.send(QueuePart, i % 8));
    CHECK(!d.send(SaveScene, 1));
    for (int i = 0; i < 256; ++i) {
        d.perform(d.commands.shift());
        CHECK(d.nextPart == i % 8);
    }
    CHECK(d.send(SaveScene, 1));
    auto store = [&](int n) {
        d.put(GrooveTime, n);
        d.put(music(0, Energy), n);
        d.pattern[0].art[0] = n << 7;
        d.storeScene(0);
    };
    store(1);
    std::thread writer([&] {
        for (int i = 0; i < 1000; ++i)
            store(1 + i % 80);
    });
    for (int i = 0; i < 20; ++i) {
        auto json = d.dataToJson();
        auto row = [&](const char* name, int j) { return json_array_get(json_object_get(json, name), j); };
        CHECK(json_array_size(row("scenes", 0)) == sceneSize);
        auto n = json_integer_value(json_array_get(row("sceneGrooves", 0), 8));
        CHECK(n > 0 && n == json_integer_value(json_array_get(row("scenePhrasing", 0), 0)));
        CHECK(n == json_integer_value(json_array_get(row("motifs", 8), Energy)));
        json_decref(json);
    }
    writer.join();
}

static void asymmetric() {
    PlayingDrift d;
    d.put(Bpm,120);
    d.put(Run,1);
    d.put(FormOn,1);
    d.put(ChordAt,1);
    d.put(ChordAt+1,2);
    d.put(BarsAt,1);
    d.put(BarsAt+1,1);
    d.meters[0]=sc::Meter{5,8,9}.pack();
    d.meters[2]=sc::Meter::standard(7,8).pack();
    d.meters[9]=sc::Meter::standard(3,8).pack();
    for (int f=0;f<=144000;++f) {
        step(d,f);
        if (f==36000) CHECK(d.lanePos[0]==0 && d.barStep==6);
        if (f==59999) CHECK(d.recordedBars==0);
        if (f==60000) CHECK(d.recordedBars==1 && d.formPos==1 && d.barStep==0);
    }
    CHECK(d.recordedBars==2 && d.historyLength(1)==14 && d.historyLength(2)==10);
    d.put(CaptureBars,2);
    d.recallBars(1);
    CHECK(d.val(trackParamId(1,Length))==24);
    json_t* saved=d.dataToJson();
    d.dataFromJson(saved);
    json_decref(saved);
    CHECK(d.meters[0]==sc::Meter::unpack(d.meters[0]).pack() && d.meters[2] && d.meters[9]);
}
static void rhythmClock(int rate) {
    PlayingDrift d;
    d.put(Bpm,120);
    d.meters[0]=sc::Meter{7,8,21}.pack();
    sc::Rhythm r;
    CHECK(r.parse("@bar:Xxxxx"));
    d.rhythms[0].store(r);
    d.swingGrid=4;
    auto state=d.dataToJson();
    d.rhythms[0].store({});
    d.dataFromJson(state);
    json_decref(state);
    CHECK(d.rhythms[0].load().code()=="@bar:Xxxxx" && d.swingGrid==4);
    int prev=-1,hits=0;
    for(int f=0;f<=7*rate+4;++f) {
        pulse(d,f,f%(rate/2)==0,rate);
        int head=d.v[0].line.head;
        if(prev==head) continue;
        if(std::abs(f-hits*rate*.35)>2) std::fprintf(stderr,"rate %d event %d at %d head %d\n",rate,hits,f,head);
        CHECK(head==hits%5 && std::abs(f-hits*rate*.35)<=2);
        prev=head;
        ++hits;
    }
    CHECK(hits==21);
    sc::Rhythm longGrid;
    CHECK(longGrid.parse("@s+:"+std::string(63,'x')+"X"));
    d.rhythms[0].store(longGrid);
    d.put(trackParamId(0,Length),64);
    d.readControls(0);
    CHECK(d.v[0].line.p[Length]==64 && d.runningRhythm[0].level(63)==1);
    auto saved=d.dataToJson();
    d.rhythms[0].store({});
    d.dataFromJson(saved);
    json_decref(saved);
    CHECK(d.rhythms[0].load()==longGrid);
    d.put(trackParamId(0,Length),26);
    d.readControls(0);
    CHECK(d.v[0].line.p[Length]==26);
    longGrid.follow=false;
    d.rhythms[0].store(longGrid);
    d.readControls(0);
    CHECK(d.v[0].line.p[Length]==64);
    d.rhythms[0].store({});
    d.readControls(0);
    CHECK(d.v[0].line.p[Length]==26);
    CHECK(sc::Rhythm::legacy(1115441).code()=="@e:XxXxx");
    d.rhythmBeat=1;
    CHECK(std::abs(d.bpmPeriod()-1./3)<1e-8);
}
static void localClock(int rate) {
    for (int count : {3, 5, 7}) {
        PlayingDrift d;
        d.put(Bpm, 120);
        sc::Rhythm r;
        CHECK(r.parse("@q:xxxxxxxx"));
        d.rhythms[0].store(r);
        d.meters[9] = sc::Meter::standard(count, 8).pack();
        const int beat = rate / 2, bar = count * beat / 2;
        for (int f = 0; f <= 3 * bar + beat + 4; ++f) {
            pulse(d, f, f % beat == 1, rate);
            if (f < 1) continue;
            int pos = (f - 1) % bar;
            if (pos % beat > 2 && pos % beat < beat - 2 && pos < bar - 2)
                CHECK(d.v[0].line.head == pos / beat);
        }
    }
}

static void keepRhythm() {
    PlayingDrift d;
    sc::Rhythm r;
    CHECK(r.parse("@q:x--x"));
    const int local = sc::Meter::standard(3, 8).pack();
    d.meters[9] = local;
    d.rhythms[0].store(r);
    d.put(Bpm, 120);
    for (int i = 0; i < 200000; ++i) step(d, i);
    d.takeCommand(0, Grab);
    d.switchTakes();
    auto checkGrid = [&]() {
        d.readControls(0);
        auto& line = d.v[0].line;
        CHECK(line.p[Length] == 32 && d.speedFor(0, line.p[Rate]) == 4);
    };
    CHECK(d.takes[0].playing);
    checkGrid();
    d.takeCommand(0, Keep);
    checkGrid();
    CHECK(!d.rhythms[0].load().form && !d.takes[0].playing && !d.meters[9]);
    for (int i = 0; i < 32; ++i) CHECK(d.playedCell(0, i) == d.takes[0].cells[i]);
    d.takeCommand(0, UndoTake);
    CHECK(d.rhythms[0].load() == r && d.meters[9] == local);
    d.takeCommand(0, Grab);
    d.takeCommand(0, Keep);
    sc::Rhythm replacement;
    CHECK(replacement.parse("@et:Xxx"));
    d.rhythms[0].store(replacement);
    d.meters[9] = sc::Meter::standard(5, 8).pack();
    d.takeCommand(0, UndoTake);
    CHECK(d.rhythms[0].load() == replacement && d.meters[9] == sc::Meter::standard(5, 8).pack());
    d.put(CaptureBars, 2);
    d.recallBars(0);
    checkGrid();
    CHECK(!d.rhythms[0].load().form && !d.meters[9]);
    auto state = d.dataToJson();
    d.rhythms[0].store(r);
    d.dataFromJson(state);
    json_decref(state);
    CHECK(!d.rhythms[0].load().form && !d.meters[9]);
}

static void checkTrackDefaults(Drift& d) {
    auto compare = [&](int first, int id) {
        auto* reference = d.getParamQuantity(first);
        auto* q = d.getParamQuantity(id);
        CHECK(reference && q);
        float expected = reference->defaultValue;
        float actual = d.params[id].getValue();
        if (q->defaultValue != expected || actual != expected) {
            std::fprintf(stderr, "%s: default %g, value %g, expected %g from %s\n",
                         q->name.c_str(), q->defaultValue, actual, expected, reference->name.c_str());
            std::exit(EXIT_FAILURE);
        }
    };
    for (int t = 0; t < 8; ++t) {
        for (int c = 0; c < trackParamCount; ++c)
            if (c != Seed) // Each track starts with its own random sequence.
                compare(trackParamId(0, c), trackParamId(t, c));
        for (int c = 0; c < ExtraCount; ++c)
            compare(extra(0, c), extra(t, c));
        for (int c = 0; c < MusicalCount; ++c)
            compare(music(0, c), music(t, c));
        for (int base : {RoleAt, ReplyAt, PhraseAt, RangeLow, RangeHigh})
            compare(base, base + t);
        for (int base : grooveIds)
            compare(base, base + t);
    }
}

static void initializeDrift() {
    auto module = std::make_unique<Drift>();
    auto fresh = std::make_unique<Drift>();
    Drift& d = *module;
    checkTrackDefaults(d);
    step(d, 0);
    CHECK(!d.val(Run) && d.waiting && !d.running);
    for (int t = 0; t < 8; ++t) {
        CHECK(!d.val(trackParamId(t, Chance)) && !d.liveGate[t]);
        CHECK(rates[d.val(trackParamId(t, Rate))] == 1.);
        for (int j = 0; j < 64; ++j)
            CHECK(d.view[t].notes[j] == 999 && !d.pattern[t].cell[j]);
    }
    for (auto* q : d.paramQuantities)
        if (q)
            d.params[q->paramId].setValue(q->defaultValue == q->maxValue ? q->minValue : q->maxValue);
    d.cvRightBanks = 1;
    d.commands.push(1);
    d.activeScene = d.requested = d.copied = 4;
    d.recordedBars = 12;
    d.meters[0] = 123;
    d.rhythmBeat = d.swingGrid = 2;
    for (int t = 0; t < 8; ++t) {
        d.bank[t].valid = true;
        d.pattern[t].cell[63] = 123;
        d.motifs[t].length = 1;
        d.takes[t].ready = d.takes[t].playing = d.takes[t].undo = true;
        d.view[t].ghost[63] = 7;
        d.view[t].pending = 123;
    }
    d.onReset({});
    checkTrackDefaults(d);
    CHECK(!d.cvRightBanks && d.commands.empty() && d.waiting && !d.recordedBars);
    CHECK(d.activeScene == -1 && d.requested == -1 && d.copied == -1);
    CHECK(d.barStep == -1 && d.quarterPhase == -1 && d.beat == 0);
    for (auto* q : d.paramQuantities) {
        if (!q) continue;
        CHECK(d.params[q->paramId].getValue() == q->defaultValue);
        CHECK(fresh->params[q->paramId].getValue() == q->defaultValue);
    }
    for (int t = 0; t < 8; ++t) {
        CHECK(!d.takes[t].ready && !d.takes[t].playing && !d.takes[t].undo);
        CHECK(d.view[t].ghost[63] == 999 && d.view[t].pending == -1);
    }
    auto actual = d.dataToJson(), expected = fresh->dataToJson();
    CHECK(json_equal(actual, expected));
    json_decref(actual);
    json_decref(expected);
    step(d, 17);
    CHECK(d.waiting && !d.val(Run) && !d.outputs[32].getVoltage());
    d.put(Run, 1);
    step(d, 18);
    CHECK(!d.waiting && d.barStep == 0);
    // Exercise every preview slot and a full 64-step cycle with external clock.
    for (int t = 0; t < 8; ++t)
        d.put(trackParamId(t, Length), 64);
    for (int frame = 19; frame < 19 + 160 * 256; ++frame) {
        pulse(d, frame, frame % 256 == 0, 48000);
        for (int t = 0; t < 8; ++t) {
            CHECK(d.v[t].line.head == d.v[0].line.head);
            CHECK(d.v[t].count == d.v[0].count);
            CHECK(!d.liveGate[t] && !d.outputs[BusOut + 1].getVoltage(t));
            CHECK(!d.outputs[BusOut + 3].getVoltage(t));
        }
    }
    for (int t = 0; t < 8; ++t) {
        CHECK(d.view[t].n == 64 && d.v[t].started);
        for (int j = 0; j < 64; ++j)
            CHECK(d.view[t].notes[j] == 999 && !d.pattern[t].cell[j]);
    }
    // A written note must work immediately without unmuting or enabling generation.
    d.onReset({});
    d.inputs[0].channels = 0;
    d.pattern[0].cell[0] = 128;
    d.put(trackParamId(1, Chance), 100);
    d.put(Run, 1);
    step(d, 50000);
    CHECK(d.liveGate[0] && d.liveGate[1] && !d.liveGate[2]);
    CHECK(d.view[0].notes[0] != 999 && d.view[0].notes[1] == 999);
    CHECK(d.view[1].notes[0] != 999 && d.view[2].notes[0] == 999);

    d.put(trackParamId(1, Rate), 11); // Explicit half speed must survive patch reload.
    auto savedParams = d.paramsToJson();
    auto savedData = d.dataToJson();
    fresh->paramsFromJson(savedParams);
    fresh->dataFromJson(savedData);
    json_decref(savedParams);
    json_decref(savedData);
    step(*fresh, 0);
    CHECK(rates[fresh->val(trackParamId(1, Rate))] == .5);
    CHECK(rates[fresh->val(trackParamId(0, Rate))] == 1.);
    CHECK(fresh->running && fresh->val(trackParamId(1, Chance)) == 100);
    CHECK(fresh->liveGate[0] && fresh->liveGate[1] && !fresh->liveGate[2]);
}

static void polyExpanders() {
    using namespace driftio;
    InUnit left;
    PlayingDrift host;
    OutUnit right;
    Model hostType, inType, outType;
    host.model = hostModel = &hostType;
    left.model = inputModel = &inType;
    right.model = outputModel = &outType;
    host.id = 1;
    left.id = 2;
    right.id = 3;
    host.leftExpander.module = &left;
    left.rightExpander.module = &host;
    host.rightExpander.module = &right;
    right.leftExpander.module = &host;
    for (auto& o : host.outputs)
        o.channels = 1;
    for (auto& o : right.outputs)
        o.channels = 1;
    auto flip = [](auto& e) {
        if (e.messageFlipRequested) {
            std::swap(e.producerMessage, e.consumerMessage);
            e.messageFlipRequested = false;
        }
    };
    int frame = 0;
    auto tick = [&]() {
        Module::ProcessArgs args{48000, 1.f / 48000, frame++};
        left.process(args);
        host.process(args);
        right.process(args);
        flip(host.leftExpander);
        flip(right.leftExpander);
    };
    host.inputs[ExternalRun].channels = 1;
    left.inputs[ChanceCV].channels = 8;
    left.inputs[ChanceCV].setVoltage(-10, 6);
    host.inputs[MuteIn + 2].channels = 1;
    right.params[7].setValue(Muted);
    left.inputs[FillGate].channels = 8;
    left.inputs[FillGate].setVoltage(10, 4);
    right.params[6].setValue(FillState);
    for (int i = 0; i < 80; i++)
        tick();
    CHECK(host.hasIn && host.hasOut && left.connected && right.connected);
    CHECK(!host.running && host.v[6].line.p[Chance] == 0 && host.v[5].line.p[Chance] == 78);
    CHECK(right.outputs[6].getVoltage(4) == 10 && !right.outputs[6].getVoltage(3));
    host.inputs[ExternalRun].setVoltage(10);
    host.inputs[MuteIn + 2].setVoltage(10);
    host.inputs[RollIn + 3].channels = 1;
    tick();
    host.inputs[RollIn + 3].setVoltage(10);
    tick();
    CHECK(host.running && host.v[3].pending >= 0 && host.v[2].pending < 0);
    CHECK(right.outputs[7].getVoltage(2) == 10 && !right.outputs[7].getVoltage(1));
    for (int t = 0; t < 8; t++) {
        CHECK(right.outputs[t].getChannels() == 8);
        for (int c = 0; c < 4; c++) {
            CHECK(host.outputs[BusOut + c].getChannels() == 8);
            CHECK(host.outputs[BusOut + c].getVoltage(t) ==
                  host.outputs[c == 3 ? VelOut + t : 4 * t + c].getVoltage());
        }
    }
    host.inputs[ExternalRun].setVoltage(0);
    host.leftExpander.module = host.rightExpander.module = nullptr;
    left.rightExpander.module = right.leftExpander.module = nullptr;
    tick();
    CHECK(!host.running && !host.hasIn && !host.hasOut && !left.connected && !right.connected);
    CHECK(right.outputs[7].getVoltage(2) == 0);
    hostModel = inputModel = outputModel = nullptr;
}

int main() {
    asymmetric();
    Context context;
    contextSet(&context);
    random::init();
    context.engine = new engine::Engine;
    initializeDrift();
    polyExpanders();
    for (int rate : {44100, 48000, 96000}) {
        localClock(rate);
        rhythmClock(rate);
        for (int bpm : {120, 127})
            transport(rate, bpm);
        for (int gap : {2, 4})
            clockGap(rate, gap);
    }
    keepRhythm();
    form();
    capture();
    takesAndReset();
    for (bool stop : {false, true})
        for (bool ext : {false, true})
            linkedChain(stop, ext);
    earlySeedAndLinkLoss();
    snapshotAndQueue();
    contextSet(nullptr);
    std::puts("PASS Drift transport, clock recovery, FORM, capture, takes, linked HOLD, queue and snapshots");
}
