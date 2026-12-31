#include "../shared/plugin.hpp"
#include "../shared/panel.hpp"
#include <atomic>
#include <thread>
#include "line.hpp"
#include <sc/meter_menu.hpp>
#include <sc/rhythm_editor.hpp>
using namespace rack;
using namespace drift;
std::string controlName(int c) {
    if (c > Humanize)
        return spec[c].name;
    std::string full = spec[c].name;
    if (c == CycleChance)
        full += ", probability of skipping a cycle";
    std::string label = panelNames[c];
    return string::uppercase(full) == label ? full : label + " (" + full + ")";
}
enum {
    Run,
    Hold,
    Reset,
    Roll,
    All,
    Bpm,
    Root,
    Scale,
    Weight,
    Selected,
    Solo,
    Target,
    Poly,
    Color,
    Bipolar,
    StopClock,
    Base
};
constexpr int trackParamCount = Count + 8;
int trackParamId(int t, int c) {
    return Base + t * trackParamCount + c;
}
#include "performance.hpp"
struct Voice {
    int fx[ExtraCount]{}, repeatCount = 1, velocity = 0;
    bool odd = false;
    unsigned visits[64]{};
    bool previous = false, earlyBlocked = false, fillPending = false;
    void resetRules() {
        std::fill_n(visits, 64, 0u);
        previous = earlyBlocked = fillPending = false;
        earlyHead = -1;
        earlyAt = 2.f;
    }
    int gateOverride = 0, earlyHead = -1;
    int flamMs = 0;
    bool legato = false, hasPitch = false, onset = false, uneven = false;
    int glideMs = 0;
    float glideFrom = 0, glidePos = 1, edges[9]{};
    float pulsePhase(float phase) const {
        if (!uneven || phase < 0 || phase >= 1)
            return phase * repeatCount;
        int i = 0;
        while (i + 1 < repeatCount && phase >= edges[i + 1])
            ++i;
        return i + (phase - edges[i]) / (edges[i + 1] - edges[i]);
    }
    float graceStart = 0, mainStart = 0;
    unsigned nextNoise = 0;
    float earlyAt = 2.f;
    float vel = 0;
    Line line;
    double phase = 0, edgePhase = 0;
    int lastRate = -1;
    int pending = -1, count = 0, chordWait = 0;
    bool seedDue() const { return pending >= 0 && (!line.index || line.freeWalk()); }
    float capturePitch = 0;
    float pitch = 0, start = 0, current = 0, end = 0, next = 0;
    Line::Event noteEvent{};
    bool tieIn = false, eos = false, started = false;
};
struct View {
    std::atomic<int> why[64]{}, ghost[64]{};
    std::atomic<int> head{-1}, pending{-1}, n{16}, notes[64]{}, live[8]{}, vel[64]{}, hits[64]{}, oct{0},
        humanize{0};
    std::atomic<bool> gate{false}, sleeping{false};
    View() { clear(); }
    void clear() {
        head = pending = -1;
        n = 16;
        oct = humanize = 0;
        gate = sleeping = false;
        for (auto& x : ghost)
            x = 999;
        for (auto& x : why)
            x = Unheard;
        for (auto& x : notes)
            x = 999;
        for (auto& x : live)
            x = 0;
        for (auto& x : vel)
            x = 0;
        for (auto& x : hits)
            x = 1;
    }
};
#include "poly.hpp"
struct Drift : sc::ui::CvBankModule {
    struct SeedQuantity : engine::ParamQuantity {
        int track = 0;
        std::string getString() override {
            auto text = engine::ParamQuantity::getString();
            int next = static_cast<Drift*>(module)->view[track].pending.load();
            if (next >= 0)
                text += " (active)\nNext seed: " + std::to_string(next);
            return text;
        }
    };
    std::atomic<bool> hasIn{false}, hasOut{false}, running{false};
    const driftio::Incoming emptyInput{};
    const driftio::Incoming* incoming = &emptyInput;
    sc::SchmittGate runGate, rollJack[8], resetJack[8], clockJack[8];
    int lastPolySeed[8]{};
    bool trackFill(int t) const { return filling.load() || incoming->get(driftio::FillGate, t) >= 1; }
    struct OutputState {
        dsp::PulseGenerator pitch, roll, ratchet;
        float lastPitch = 0, random = 0;
        int lastPart = -1;
        bool gate = false;
    } events[8];
    Voice v[8];
    View view[8];
    dsp::SchmittTrigger clockTrig, rstTrig, rollTrig;
    dsp::BooleanTrigger resetButton, oneButton, allButton;
    double elapsed = 0, period = .5, beat = 0;
    bool needsRefresh = true;
    bool external = false, locked = false, waiting = true;
    bool measured = false, following = false;
    bool lastFrozen = false, lastFilling = false;
    int lastBpm = -1, lastScaleMask = -1;
    double cachedBpmPeriod = .5;
    bool liveGate[8]{};
    bool hasEarlyTiming[8]{};
    int seedCV = -1, seedTrack = -1;
    std::atomic<bool> frozen{false}, filling{false};
    // Parameter values also index tables and fixed-size track buffers.
    int val(int i) {
        const auto* q = paramQuantities[i];
        float x = params[i].getValue();
        return int(std::round(std::isfinite(x) ? std::clamp(x, q->minValue, q->maxValue) : q->defaultValue));
    }
    inline bool flag(int i) {
        return params[i].getValue() >= .5f;
    }
    double bpmPeriod() {
        int bpm = val(Bpm);
        if (bpm != lastBpm) {
            lastBpm = bpm;
            cachedBpmPeriod = 60. / bpm;
        }
        return cachedBpmPeriod/sc::Rhythm::factors[rhythmBeat.load()];
    }
    std::atomic<uint64_t> inputMask{0};
    bool patched(int i) const { return inputMask.load(std::memory_order_relaxed) & (uint64_t{1} << i); }
    void resetPlayback() {
        incoming = &emptyInput;
        runGate.reset();
        for (int i = 0; i < 8; i++) {
            lastPolySeed[i] = -1;
            for (auto* edge : {&rollJack[i], &resetJack[i], &clockJack[i]}) {
                edge->reset();
                edge->process(0);
            }
            events[i] = OutputState{};
        }
        inner.ready = false;
        chordLatchWait = 0;
        chord.count = 0;
        chordDisplay = 0;
        waiting = true;
        locked = false;
        external = false;
        beat = elapsed = 0;
        period = .5;
        lastScaleMask = -1;
        std::fill_n(liveGate, 8, false);
        std::fill_n(hasEarlyTiming, 8, true);
        seedCV = seedTrack = -1;
        clockCount = 0;
        lastFrozen = lastFilling = measured = following = false;
        frozen = filling = false;
        lastUpstreamFrame = 0;
        for (auto& track : view)
            track.clear();
        currentMeter = {};
        quarterPhase = barStep = -1;
        std::fill_n(lanePos, 8, -1);
        std::fill_n(runningRhythm, 8, sc::Rhythm{});
        liveRoot = liveWeight = 0;
        recordingExternal = false;
        needsRefresh = true;
        clockTrig.reset();
        clockTrig.process(0);
        rstTrig.reset();
        rstTrig.process(0);
        rollTrig.reset();
        rollTrig.process(0);
        resetButton.reset();
        oneButton.reset();
        allButton.reset();
        for (auto& x : v)
            x = Voice{};
    }
#include "operations.inc"
    Drift() {
        std::fill_n(lastPolySeed, 8, -1);
        config(paramCount, InputCount, BusOut + 4, 0);
        configInput(ExternalRun, "Run gate (high runs, low pauses)");
        for (int i = 0; i < 8; i++) {
            const auto prefix = "Track " + std::to_string(i + 1) + " / ";
            configInput(RollIn + i, prefix + "Roll on next cycle");
            configInput(MuteIn + i, prefix + "Mute while high");
        }
        const char* buses[] = {"V/OCT", "Gate", "Drift", "Velocity"};
        for (int i = 0; i < 4; i++)
            configOutput(BusOut + i, std::string("Poly 8 / ") + buses[i]);
        leftExpander.producerMessage = &linkBuffers[0];
        leftExpander.consumerMessage = &linkBuffers[1];
        configureExtras();
        clockTrig.process(0);
        rstTrig.process(0);
        rollTrig.process(0);
        auto integer = [&](int i, int lo, int hi, int def, std::string name) {
            auto q = configParam(i, lo, hi, def, name);
            q->snapEnabled = true;
            return q;
        };
        configSwitch(Run, 0, 1, 0, "Run", {"Paused", "Playing"})->randomizeEnabled = false;
        configSwitch(Hold, 0, 1, 0, "Freeze", {"Off", "On"})->randomizeEnabled = false;
        configButton(Reset, "Restart");
        configButton(Roll, "New seed at next loop");
        configButton(All, "Reseed all");
        integer(Bpm, 20, 300, 120, "Tempo")->randomizeEnabled = false;
        configSwitch(Root, 0, 11, 0, "Key", {keys, keys + 12});
        configSwitch(Scale, 0, 13, 0, "Scale", {modes, modes + 14});
        integer(Weight, 0, 100, 0, "WT - Chord weight %");
        auto* selectedQ = integer(Selected, 0, 7, 0, "Edit track");
        selectedQ->displayOffset = 1;
        selectedQ->randomizeEnabled = false;
        integer(Solo, 0, 8, 0, "Solo")->randomizeEnabled = false;
        integer(Target, 0, 8, 1, "CV track (0 = poly)")->randomizeEnabled = false;
        configSwitch(Poly, 0, 3, 0, "Output grouping", {"Mono", "Pairs", "Groups of four", "All on 8"})
            ->randomizeEnabled = false;
        configSwitch(Color, 0, 5, 4, "Accent color",
                     {"Red", "Yellow", "Green", "Blue", "Turquoise", "Purple"})
            ->randomizeEnabled = false;
        configSwitch(Bipolar, 0, 1, 0, "Drift range", {"0 to 10 V", "-5 to 5 V"})->randomizeEnabled = false;
        configSwitch(StopClock, 0, 1, 0, "Clock during freeze", {"Run", "Stop"})->randomizeEnabled = false;
        const char* names[] = {"CLK IN - Clock input (one pulse per beat)", "RST - Reset on next beat",
                               "ALL - Reseed all unlocked tracks", "HOLD - Freeze playback while high",
                               "SEED - Melody seed (0 to 10 V, edited track)"};
        for (int i = 0; i < 5; i++)
            configInput(i, names[i]);
        configOutput(32, "CLK OUT - Clock output (one pulse per beat)");
        for (int t = 0; t < 8; t++) {
            std::string prefix = std::to_string(t + 1) + " / ";
            configInput(5 + t, controlName(t) + " CV");
            for (int c = 0; c < Count; c++) {
                auto s = spec[c];
                auto name = prefix + controlName(c);
                if (c == Direction)
                    configSwitch(trackParamId(t, c), 0, 14, 0, name, {walks, walks + 15});
                else if (c == Rate)
                    configSwitch(trackParamId(t, c), s.lo, s.hi, s.initial, name,
                                 {ratios, ratios + 29});
                else if (c == Seed) {
                    auto q = configParam<SeedQuantity>(trackParamId(t, c), s.lo, s.hi, 73 + 107 * t, name);
                    q->track = t;
                    q->snapEnabled = true;
                    q->displayPrecision = 6;
                } else
                    integer(trackParamId(t, c), s.lo, s.hi, s.initial, name);
                if (c == Mute || c == drift::Level || c == Gain || c == Offset)
                    getParamQuantity(trackParamId(t, c))->randomizeEnabled = false;
                if (c < 8)
                    integer(trackParamId(t, Count + c), -100, 100, 100, name + " CV depth %");
            }
            const char* out[] = {"V/OCT - Pitch (volts per octave)", "Gate", "Drift",
                                 "EOS - End of sequence"};
            for (int c = 0; c < 4; c++)
                configOutput(t * 4 + c, prefix + out[c]);
        }
    }
    json_t* dataToJson() override {
        // Only the serializer retries. Storing a scene on the engine thread never waits for JSON.
        for (;;) {
            unsigned before = sceneRevision.load(std::memory_order_acquire);
            if (before & 1u) {
                std::this_thread::yield();
                continue;
            }
            auto j = json_object();
            writePerformance(j);
            auto signatures = json_array();
            for (auto& m : meters) json_array_append_new(signatures,json_integer(m.load()));
            json_object_set_new(j,"meters",signatures);
            auto grooves=json_array();
            for(auto& slot:rhythms) json_array_append_new(grooves,json_string(slot.load().code().c_str()));
            json_object_set_new(j,"rhythms",grooves);
            json_object_set_new(j,"rhythmBeat",json_integer(rhythmBeat.load()));
            json_object_set_new(j,"swingGrid",json_integer(swingGrid.load()));
            std::atomic_thread_fence(std::memory_order_acquire);
            if (sceneRevision.load(std::memory_order_relaxed) == before)
                return j;
            json_decref(j);
        }
    }
    void dataFromJson(json_t* j) override {
        resetPlayback();
        readPerformance(j);
        auto grooves=json_object_get(j,"rhythms");
        for(int i=0;i<8;++i) {
            auto value=json_array_get(grooves,i);
            sc::Rhythm r;
            if(json_is_integer(value)) r=sc::Rhythm::legacy(json_integer_value(value));
            else if(json_is_string(value) && !r.parse(json_string_value(value))) r={};
            rhythms[i].store(r);
        }
        auto beat=json_integer_value(json_object_get(j,"rhythmBeat"));
        rhythmBeat=beat>=0 && beat<4 ? beat:0;
        auto grid=json_integer_value(json_object_get(j,"swingGrid"));
        swingGrid=grid==1||grid==2||grid==4?grid:0;
        auto signatures = json_object_get(j,"meters");
        for (int i=0;i<17;++i) {
            int value = int(json_integer_value(json_array_get(signatures,i)));
            meters[i] = value && sc::Meter::unpack(value).pack()==value ? value : 0;
        }
    }
    static inline float safeVoltage(float v, float lo, float hi) {
        return std::isfinite(v) ? clamp(v, lo, hi) : 0.f;
    }
    static int sceneFromVolts(float volts) {
        return std::min(7, int(std::floor(safeVoltage(volts, 0.f, 10.f) * 8.f / 10.f)));
    }
    void processBypass(const ProcessArgs&) override {
        hasIn = hasOut = running = false;
        sendTransport(Transport{});
    }
    void onExpanderChange(const ExpanderChangeEvent& e) override {
        Module::onExpanderChange(e);
        if (e.side == 0) {
            linkBuffers[0] = Receiver{};
            linkBuffers[1] = Receiver{};
            lastUpstreamFrame = 0;
        }
    }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        cvRightBanks = 0;
        setAccentIndex(val(Color));
        for (auto& output : outputs)
            output.clearVoltages();
        resetPerformance();
        resetPlayback();
    }
    void onRandomize(const RandomizeEvent& e) override {
        std::array<bool, 8> lockedTrack{};
        std::array<std::array<float, perTrack>, 8> savedTrack{};
        std::array<std::array<float, ExtraCount>, 8> savedExtra{};
        for (int t = 0; t < 8; ++t) {
            lockedTrack[t] = val(extra(t, Protect)) != 0;
            if (!lockedTrack[t])
                continue;
            for (int c = 0; c < perTrack; ++c)
                savedTrack[t][c] = params[trackParamId(t, c)].getValue();
            for (int c = 0; c < ExtraCount; ++c)
                savedExtra[t][c] = params[extra(t, c)].getValue();
        }
        Module::onRandomize(e);
        for (int t = 0; t < 8; ++t) {
            if (!lockedTrack[t])
                continue;
            for (int c = 0; c < perTrack; ++c)
                params[trackParamId(t, c)].setValue(savedTrack[t][c]);
            for (int c = 0; c < ExtraCount; ++c)
                params[extra(t, c)].setValue(savedExtra[t][c]);
        }
    }
    void readControls(int t) { readControls(t, val(Target)); }
    void readControls(int t, int target) {
        auto& l = v[t].line;
        for (int c = 0; c < Count; c++) {
            int x = val(trackParamId(t, c));
            if (incoming != &emptyInput) {
                using namespace driftio;
                constexpr int sources[] = {ChanceCV,  VariationCV, JumpCV, GateCV,   MutateCV, CycleCV,
                                           DegreesCV, RotateCV,    -1,     LengthCV, RateCV,   -1,
                                           OctaveCV,  -1,          TieCV,  HumanCV};
                if (c <= Humanize && sources[c] >= 0 && incoming->has(sources[c], t)) {
                    float voltage = incoming->get(sources[c], t);
                    float scale =
                        c == Octave ? .6f : (spec[c].hi - spec[c].lo) / (spec[c].lo < 0 ? 20.f : 10.f);
                    x = std::clamp(x + int(std::round(voltage * scale)), spec[c].lo, spec[c].hi);
                }
            }
            if (c < 8) {
                auto& in = inputs[5 + c];
                if (in.isConnected() && (!target || target == t + 1)) {
                    float volts = target ? in.getVoltage() : in.getPolyVoltage(t);
                    x += int(std::round(safeVoltage(volts, -10.f, 10.f) * val(trackParamId(t, Count + c)) *
                                        (spec[c].hi - spec[c].lo) / 1000));
                }
                x = std::clamp(x, spec[c].lo, spec[c].hi);
                view[t].live[c].store(x, std::memory_order_relaxed);
            }
            l.p[c] = x;
        }
        if (!target || target == t + 1) {
            auto cv = [&](int i) {
                return safeVoltage(target ? inputs[i].getVoltage() : inputs[i].getPolyVoltage(t), -10.f, 10.f);
            };
            l.p[Octave] = std::clamp(l.p[Octave] + int(std::round(cv(OctaveIn) * .6f)), -3, 3);
            l.p[Humanize] = std::clamp(l.p[Humanize] + int(std::round(cv(HumanizeIn) * 10)), 0, 100);
        }
        if (takes[t].playing) {
            l.p[Length] = takes[t].span.load();
            l.p[Rate] = 20;
            l.p[Direction] = 0;
        }
        auto& rhythm=runningRhythm[t];
        rhythms[t].read(rhythm);
        if(rhythm.form && !takes[t].playing) {
            if(rhythm.follow) rhythm.size=l.p[Length];
            else l.p[Length]=rhythm.size;
        }
        view[t].oct.store(l.p[Octave], std::memory_order_relaxed);
        view[t].humanize.store(l.p[Humanize], std::memory_order_relaxed);
        for (int c = 0; c < ExtraCount; c++)
            v[t].fx[c] = val(extra(t, c));
        v[t].fx[Velocity] = std::clamp(
            v[t].fx[Velocity] + int(std::round(incoming->get(driftio::VelocityCV, t) * 10)), 1, 100);
        if (pattern[t].knownSeed < 0)
            pattern[t].knownSeed = l.p[Seed];
        bool early = false;
        const int len = l.p[Length];
        for (int j = 0; j < len; j++) {
            int shift = (playedCell(t, j) >> 27) & 15;
            if (shift > 8) {
                early = true;
                break;
            }
        }
        hasEarlyTiming[t] = early;
    }
    const Line& source(int t) {
        int seen = 0, start = t;
        while (v[t].line.p[Follow]) {
            if (seen & (1 << t))
                return v[start].line;
            seen |= 1 << t;
            t = v[t].line.p[Follow] - 1;
        }
        return v[t].line;
    }
    void process(const ProcessArgs& a) override {
        auto& upstream = *static_cast<Receiver*>(leftExpander.consumerMessage);
        using namespace driftio;
        bool left = matches(leftExpander.module, inputModel),
             right = matches(rightExpander.module, outputModel);
        hasIn.store(left, std::memory_order_relaxed);
        hasOut.store(right, std::memory_order_relaxed);
        incoming =
            left && upstream.poly.frame == a.frame - 1 && upstream.poly.source == leftExpander.module->id
                ? &upstream.poly
                : &emptyInput;
        Outgoing* packet =
            right ? static_cast<Outgoing*>(rightExpander.module->leftExpander.producerMessage) : nullptr;
        if (packet) {
            packet->source = id;
            packet->frame = a.frame;
        }
        runGate.process(inputs[ExternalRun].getVoltage());
        const bool hasLeader = linked();
        // A bypassed leader must not silently switch a follower to its local RUN setting.
        bool sync = hasLeader && upstream.valid && !leftExpander.module->isBypassed();
        bool freshUpstream = sync && (upstream.frame != lastUpstreamFrame);
        if (sync)
            lastUpstreamFrame = upstream.frame;
        else
            lastUpstreamFrame = 0;
        bool ext = sync ? upstream.external : inputs[0].isConnected();
        bool run = hasLeader ? (sync && upstream.run)
                             : (inputs[ExternalRun].isConnected() ? runGate.isHigh() : flag(Run));
        running.store(run, std::memory_order_relaxed);
        // HOLD and FILL are level controls, unlike edge-triggered external capture.
        bool freeze = flag(Hold) || inputs[3].getVoltage() >= 1.f;
        if (sync)
            freeze = upstream.freeze;
        if (freeze != lastFrozen) {
            lastFrozen = freeze;
            frozen.store(freeze, std::memory_order_relaxed);
        }
        bool fill = flag(FillButton) || (!flag(RecordExternal) && inputs[FillIn].getVoltage() >= 1.f);
        if (ext != external || sync != following) {
            following = sync;
            locked = measured = false;
            external = ext;
            elapsed = 0;
            beat = 0;
            waiting = true;
        }
        bool pulse = sync ? (freshUpstream && upstream.pulse) : clockTrig.process(inputs[0].getVoltage(), .1f, 1.f);
        if (sync) {
            // A linked internal clock must resume at the same fractional step after HOLD.
            period = upstream.period;
            locked = upstream.locked;
            elapsed = upstream.elapsed;
            beat = upstream.beat;
            if (freshUpstream && upstream.restart) {
                nextPart = -1;
                waiting = true;
                if (!run)
                    beat = 0;
            }
        } else if (ext) {
            elapsed += a.sampleTime;
            if (pulse) {
                // Keep the last prediction across a long gap. Accept the next full
                // interval unconditionally, including a real change to a slower clock.
                if (locked && (!measured || elapsed < period * 1.75)) {
                    period = std::max(elapsed, double(a.sampleTime));
                    measured = true;
                } else
                    measured = false;
                locked = true;
                elapsed = 0;
            }
        } else
            period = bpmPeriod();
        // Advance both edge detectors even when the input and button fire together.
        const bool resetInput = rstTrig.process(inputs[1].getVoltage(), .1f, 1.f);
        const bool resetPressed = resetButton.process(val(Reset));
        if (resetInput || resetPressed) {
            nextPart = -1;
            waiting = true;
            if (!run)
                beat = 0;
        }
        const bool rollInput = rollTrig.process(inputs[2].getVoltage(), .1f, 1.f);
        const bool all = allButton.process(val(All)) || rollInput;
        int sel = val(Selected);
        if (oneButton.process(val(Roll)) || all)
            for (int t = 0; t < 8; t++)
                if (all ? !val(extra(t, Protect)) : t == sel)
                    v[t].pending = (val(trackParamId(t, Seed)) + 1 + random::u32() % 999999) % 1000000;
        if (inputs[4].isConnected()) {
            int s = std::round(safeVoltage(inputs[4].getVoltage(), 0.f, 10.f) * (val(WideSeed) ? 99999.9f : 99.9f));
            if (s != seedCV || seedTrack != sel) {
                seedCV = s;
                seedTrack = sel;
                v[sel].pending = s;
            }
        } else
            seedCV = -1;
        bool clk = sync ? upstream.clockRunning : run && !(freeze && val(StopClock));
        bool tick = (sync || ext) ? pulse : beat >= 1. - 1e-10 || (beat == 0 && waiting);
        if (!sync && clk && tick)
            beat = ext ? 0 : std::max(0., beat - 1.);
        bool restart = run && !freeze && waiting && tick;
        if (restart) {
            resetHistory();
            waiting = false;
            clockCount = 0;
            barStep = -1;
            quarterPhase = -1;
            for (auto& pos : lanePos) pos = -1;
            rewindForm();
        }
        if (formPos >= 0 && !val(FormOn))
            rewindForm();
        const int timing = val(ChordTiming);
        bool anyStarted = false;
        for (const auto& tr : v)
            if (tr.started) { anyStarted = true; break; }
        // Quarter pulses remain unchanged. Interpolate sixteenths between edges.
        bool moving = run && !freeze && (!waiting || anyStarted);
        double fraction = ext ? elapsed / period : beat;
        int phase16 = tick ? 0 : std::clamp(int(4*fraction+1e-9),0,3);
        bool gridEdge = moving && (tick || (quarterPhase >= 0 && phase16 > quarterPhase &&
                        (!ext || (locked && elapsed < period))));
        // The first measured external interval can be shorter than our estimate.
        // Consume any missing subdivisions at its closing pulse, never drift off the quarter.
        int elapsedSteps = !gridEdge ? 0 : quarterPhase < 0 ? 1 :
            (tick ? 4 : phase16)-quarterPhase;
        bool barEdge = false;
        if (gridEdge) {
            quarterPhase = phase16;
            barStep += elapsedSteps;
            if (barStep >= currentMeter.steps()) {
                barStep %= currentMeter.steps();
                barEdge = true;
            } else barEdge = barStep == 0;
        }
        const bool chordEdge = moving && ((timing == 1 && tick) || (timing == 2 && barEdge));
        bool launched = false;
        int launchedSlot = -1;
        if (val(MacroInput) == 4 && inputs[WeightIn].isConnected()) {
            int slot = sceneFromVolts(inputs[WeightIn].getVoltage());
            if (slot != lastCVScene) {
                // Back to the active scene withdraws the queued change without a restart.
                const bool returning = lastCVScene >= 0 && slot == activeScene;
                lastCVScene = slot;
                requested = returning ? -1 : slot;
            }
        } else
            lastCVScene = -1;
        if (run && !freeze && (tick || barEdge || (freshUpstream && upstream.slot >= 0))) {
            int slot = -1;
            if (barEdge && val(FormOn))
                slot = advanceForm();
            if (barEdge) {
                currentMeter = meterForPart(formPos.load());
                barStep %= currentMeter.steps();
                activeMeter.store(currentMeter.pack(),std::memory_order_relaxed);
            }
            if (requested >= 0 && (val(Quant) ? barEdge : tick)) {
                int manual = requested.exchange(-1);
                if (manual >= 0) {
                    launchedSlot = manual;
                    if (bank[manual].valid)
                        slot = manual;
                }
            }
            // Relay the request even when only a downstream bank holds that scene.
            if (freshUpstream && upstream.slot >= 0) {
                launchedSlot = upstream.slot;
                if (bank[upstream.slot].valid)
                    slot = upstream.slot;
            }
            if (launchedSlot < 0)
                launchedSlot = slot;
            launched = slot >= 0 && launch(slot);
            if (finished) {
                run = clk = restart = false;
                finished = false;
            } else if (tick)
                clockCount = (clockCount + 1) % 4;
        }
        int transition = lastPartBar() ? val(TransitionAt + formPos.load(std::memory_order_relaxed)) : 0;
        bool fillNow = fill || transition == 1;
        if (fillNow != lastFilling) {
            lastFilling = fillNow;
            filling.store(fillNow, std::memory_order_relaxed);
        }
        bool motion = run && !freeze && (!waiting || anyStarted) && (!ext || (locked && elapsed < period));
        if (launched && !ext && !sync)
            period = bpmPeriod();
        double delta = ext ? a.sampleTime / period : 1. / (a.sampleRate * period);
        outputs[32].setVoltage(clk && (ext ? locked && elapsed < period * .5 : beat < .5) ? 10 : 0);
        sendTransport({true, run, freeze, run && !freeze && tick, restart, launchedSlot, period,
                       uint64_t(a.frame) + 1, ext, locked, clk, beat, elapsed});
        if (clk && !ext)
            beat += delta;
        if (motion || restart)
            stepHistory(gridEdge, barEdge);
        if (nextScan < 8) {
            scoreBars(nextScan);
            ++nextScan;
        }
        barEdge = barEdge && motion;
        if (barEdge)
            switchTakes();
        bool refresh =
            needsRefresh || barEdge || (a.frame % 64) == 0 || restart || launched || (ext && pulse) || (tick && flag(FormOn));
        if (refresh) {
            needsRefresh = false;
            uint64_t mask = 0;
            for (int i = 0; i < InputCount; i++)
                if (inputs[i].isConnected())
                    mask |= uint64_t{1} << i;
            if (left && std::any_of(incoming->channels, incoming->channels + 8, [](int n) { return n > 0; }))
                mask |= uint64_t{1} << InputCount;
            inputMask.store(mask, std::memory_order_relaxed);
            readMap();
            int target = val(Target);
            for (int t = 0; t < 8; t++)
                readControls(t, target);
            if (!commands.empty()) {
                perform(commands.shift());
                readMap();
                target = val(Target);
                for (int t = 0; t < 8; t++)
                    readControls(t, target);
            }
        }
        // Snapshot the shared harmony on the transport grid, even when no track
        // plays that beat. A disconnected port always returns control to FORM.
        const bool connected = inputs[ChordIn].isConnected();
        const bool smooth = connected && val(VoiceLeading);
        if (!smooth || restart)
            inner.ready = false;
        bool updateVoices = false;
        if (!connected || !timing) {
            chordLatchWait = 0;
            if (connected ? refresh : chord.count != 0)
                readChord();
        } else if (chordEdge) {
            chordLatchWait = int(std::min(.001 * a.sampleRate, .1 / delta));
            if (!chordLatchWait) {
                readChord();
                updateVoices = true;
            }
        } else if (motion && chordLatchWait && !--chordLatchWait) {
            readChord();
            updateVoices = true;
        }
        bool due[8]{}, paused[8]{}, soloGate[8]{}, anySolo = false;
        for (int t = 0; t < 8; t++) {
            soloGate[t] = incoming->get(SoloGate, t) >= 1;
            anySolo |= soloGate[t];
        }
        for (int t = 0; t < 8; t++) {
            auto& x = v[t];
            auto& l = x.line;
            if (gridEdge) {
                int local = meters[9+t].load(std::memory_order_relaxed);
                int next = lanePos[t]+elapsedSteps;
                lanePos[t] = local ? next%sc::Meter::unpack(local).steps() : -1;
                if (local && (!next || next!=lanePos[t]) && !takes[t].playing) {
                    restartLine(t);
                    // A local downbeat can fall between external quarter pulses.
                    // Subtract the elapsed sixteenths from the next full pulse.
                    if (ext && !pulse) {
                        x.edgePhase = -.25 * phase16 * speedFor(t, l.p[Rate]);
                        x.lastRate = l.p[Rate];
                    }
                }
            }
            if (restart || resetJack[t].process(incoming->get(ResetGate, t)))
                restartLine(t);
            const bool rollEdge = rollJack[t].process(inputs[RollIn + t].getVoltage());
            if (rollEdge)
                x.pending = (l.p[Seed] + 1 + random::u32() % 999999) % 1000000;
            int polySeed = incoming->has(SeedCV, t) ? int(std::round(std::max(0.f, incoming->get(SeedCV, t)) *
                                                                     (val(WideSeed) ? 99999.9f : 99.9f)))
                                                    : -1;
            if (polySeed >= 0 && polySeed != lastPolySeed[t])
                x.pending = polySeed;
            lastPolySeed[t] = polySeed;
            paused[t] = incoming->get(HoldGate, t) >= 1 ||
                        (incoming->has(RunGate, t) && incoming->get(RunGate, t) < 1);
            const bool clockEdge = clockJack[t].process(incoming->get(ClockGate, t));
            if (paused[t])
                continue;
            // Use measured time only between pulses. At each edge recompute the
            // fractional position so prediction errors cannot accumulate across beats.
            bool stepNow = !x.started || x.phase >= 1. - 1e-10;
            if (ext && pulse && run && !freeze) {
                double rate = speedFor(t,l.p[Rate]);
                double pos = (!x.started || x.lastRate != l.p[Rate]) ? 0 : x.edgePhase + rate;
                x.edgePhase = pos - std::floor(pos + 1e-10);
                if (x.edgePhase < 1e-10)
                    x.edgePhase = 0;
                stepNow = x.edgePhase == 0 || (x.phase >= 1 && x.edgePhase < .99999) ||
                          (rate < 1 && x.edgePhase < rate - 1e-10 && x.phase > x.edgePhase + .5);
                x.phase = x.edgePhase;
                x.lastRate = l.p[Rate];
            }
            if (incoming->has(ClockGate, t)) {
                stepNow = clockEdge;
                if (clockEdge)
                    x.phase = 0;
            }
            if ((motion || restart) && stepNow) {
                due[t] = true;
                if (x.phase >= 1. - 1e-10)
                    x.phase = std::max(0., x.phase - std::floor(x.phase + 1e-10));
                if (!x.started) {
                    x.hasPitch = false;
                    x.resetRules();
                    x.nextNoise = l.freeWalk() ? random::u32() : 0;
                }
                x.odd = x.started ? !x.odd : false;
                x.started = true;
                if (x.seedDue()) {
                    events[t].roll.trigger();
                    params[trackParamId(t, Seed)].setValue(x.pending);
                    // A preview made with the old seed cannot stand in for the new step.
                    x.earlyHead = -1;
                    x.earlyBlocked = false;
                    l.p[Seed] = x.pending;
                    x.pending = -1;
                }
                pattern[t].remember(l.p[Seed]);
                l.advance(l.freeWalk() ? x.nextNoise : 0);
                if (x.earlyHead != l.head) {
                    x.earlyHead = -1;
                    x.earlyBlocked = false;
                }
                x.earlyAt = 2.f;
                x.eos = ++x.count >= l.p[Length];
                if (x.eos)
                    x.count = 0;
                x.start = x.current;
                x.end = (mix(l.p[Seed] * 101 + l.head + 17) % 10001) * .001f;
            }
        }
        // External sequencers see the same clock through a cable. Allow up to 1 ms
        // for their pitch to settle, then latch it once, before raising the gate.
        bool sampled = false;
        for (int t = 0; t < 8; t++) {
            auto& x = v[t];
            if (due[t]) {
                x.chordWait = 0;
                if (x.earlyHead < 0 && connected && (!timing || chordLatchWait) &&
                    (val(RoleAt + t) || val(Landing + t) || val(Ensemble + t) || val(Memory + t) ||
                     val(Dialogue + t) || val(Colour + t)) &&
                    !Cell::unpack(playedCell(t, x.line.head)).pitch) {
                    x.chordWait = int(std::min(.001 * a.sampleRate, .1 / (delta * speedFor(t,x.line.p[Rate]))));
                    if (timing) {
                        // An extremely fast line can have a shorter settling window.
                        chordLatchWait = std::min(chordLatchWait, x.chordWait);
                        x.chordWait = chordLatchWait;
                        if (!chordLatchWait) {
                            readChord();
                            updateVoices = true;
                        }
                    }
                    if (x.chordWait)
                        due[t] = false;
                }
            } else if (motion && x.chordWait && !--x.chordWait)
                due[t] = true;
            // In Note mode, ignore changes between inner-voice steps. A display
            // refresh or an unrelated bass step must never advance the voicing.
            if (smooth && !timing && due[t] && val(RoleAt + t) >= 3 &&
                !Cell::unpack(playedCell(t, x.line.head)).pitch)
                updateVoices = true;
            if (!timing && due[t] && !sampled && connected) {
                readChord();
                sampled = true;
            }
        }
        if (smooth && updateVoices)
            inner.follow(chord);

        const bool previewAll = restart || launched || a.frame == 0;
        const int previewTrack = ((a.frame & 127) == 0) ? int((a.frame >> 7) & 7) : -1;
        bool anyStepOrPreview = previewAll || previewTrack >= 0;
        for (int t = 0; !anyStepOrPreview && t < 8; t++)
            anyStepOrPreview |= due[t];
        if (anyStepOrPreview) {
            for (int t = 0; t < 8; t++) {
                priorGate[t] = !restart && liveGate[t];
                priorNote[t] = v[t].noteEvent.semi;
            }
        }
        for (int i = 0; i < 4; i++)
            outputs[BusOut + i].setChannels(8);
        int group = 1 << val(Poly);
        const int groupMask = group - 1;
        int solo = val(Solo);
        float driftOffset = flag(Bipolar) ? 5.f : 0.f;
        for (int t = 0; t < 8; t++) {
            auto& x = v[t];
            auto& l = x.line;
            auto& ui = view[t];
            bool muted = l.p[Mute] || inputs[MuteIn + t].getVoltage() >= 1;
            bool audible =
                !paused[t] && transition != 2 && !muted && (anySolo ? soloGate[t] : (!solo || solo == t + 1));
            auto muteReason = [&]() {
                return transition == 2 ? TransitionRest : l.p[Mute] ? MutedTrack : OtherSolo;
            };
            auto startEvent = [&](Sound s, float shift) {
                x.tieIn = x.noteEvent.hit && x.noteEvent.tied;
                x.noteEvent = s.event;
                x.repeatCount = s.repeats;
                x.velocity = s.velocity;
                auto signature = laneMeter(t);
                int pos = lanePos[t] < 0 ? barStep : lanePos[t];
                if (signature != sc::Meter{} && signature.group(pos) && gridEdge &&
                    !takes[t].playing && !Cell::unpack(playedCell(t,x.line.head)).velocity)
                    x.velocity = std::min(100,x.velocity+(pos ? 6 : 12));
                x.gateOverride = s.gate;
                x.legato = s.art.legato;
                if (x.legato)
                    x.noteEvent.tied = true;
                x.uneven = x.repeatCount > 1 && s.art.spacing;
                if (x.uneven)
                    for (int i = 0; i <= x.repeatCount; i++)
                        x.edges[i] = s.art.boundary(i, x.repeatCount);
                x.glideMs = glideTimes[s.art.glide];
                x.onset = true;
                x.flamMs = s.flamMs;
                x.mainStart = 0;
                x.noteEvent.delay = shift;
                x.next = clamp(x.noteEvent.semi * l.p[Gain] / 1200.f + l.p[Offset] * .1f, -10.f, 10.f);
            };
            const bool doPreview = previewAll || previewTrack == t;
            if (due[t] || refresh || doPreview) {
                const auto& src = source(t);
                if (due[t]) {
                    if (x.earlyHead < 0 || x.earlyBlocked) {
                        auto s = sound(t, l.head, src);
                        startEvent(s, std::max(0.f, s.timing));
                        x.fillPending = x.noteEvent.delay > 0 && playedRule(t, l.head) == OnFill;
                        x.noteEvent.hit &= !l.sleeping && !x.earlyBlocked && (x.fillPending || allows(t, l));
                        if (!x.earlyBlocked)
                            ui.why[l.head].store(!audible           ? int(muteReason())
                                                 : l.sleeping       ? int(SkippedCycle)
                                                 : !s.event.hit     ? s.why
                                                 : !x.noteEvent.hit ? RuleMiss + playedRule(t, l.head)
                                                                    : int(WaitingAttack),
                                                 std::memory_order_relaxed);
                    }
                    ++x.visits[l.head];
                    x.previous = x.earlyHead >= 0 && x.noteEvent.hit && audible;
                    x.earlyHead = -1;
                    x.earlyBlocked = false;
                    // Reserve one direction draw so preview and actual playback agree.
                    x.nextNoise = l.freeWalk() ? random::u32() : 0;
                    const bool checkGroove = grooveFrom(t) >= 0 && flag(GrooveTime + t);
                    if (hasEarlyTiming[t] || checkGroove) {
                        Line next = l;
                        next.advance(x.nextNoise);
                        float shift = Cell::unpack(playedCell(t, next.head)).timing * .03f;
                        if (checkGroove)
                            shift = sound(t, next.head, &src == &l ? next : src, true, &next).timing;
                        if (shift < 0)
                            x.earlyAt = 1.f + shift;
                    }
                }
                if (doPreview) {
                    for (int j = 0; j < l.p[Length]; j++) {
                        auto s = sound(t, j, src, true, nullptr, true);
                        ui.notes[j].store(s.event.hit ? s.event.semi : 999, std::memory_order_relaxed);
                        ui.ghost[j].store((s.why == SpaceRest || s.why == LandingRest || s.why == BreathRest ||
                                           s.why == ReplyRest)
                                              ? s.event.semi
                                              : 999,
                                          std::memory_order_relaxed);
                        ui.vel[j].store(s.velocity, std::memory_order_relaxed);
                        ui.hits[j].store(s.repeats, std::memory_order_relaxed);
                    }
                    ui.n.store(l.p[Length], std::memory_order_relaxed);
                    ui.head.store(l.head, std::memory_order_relaxed);
                    ui.sleeping.store(l.sleeping, std::memory_order_relaxed);
                }
                if (due[t])
                    ui.head.store(l.head, std::memory_order_relaxed);
                if (ui.pending.load(std::memory_order_relaxed) != x.pending)
                    ui.pending.store(x.pending, std::memory_order_relaxed);
            }
            float f = std::min(1., x.phase);
            bool retrigger = false;
            if (motion && f >= x.earlyAt && !x.seedDue()) {
                x.earlyAt = 2.f;
                Line next = l;
                next.advance(x.nextNoise);
                const auto& src = source(t);
                auto s = sound(t, next.head, &src == &l ? next : src, true, &next);
                // Evaluate at the intended attack, even if a fill gate changes before
                // the grid boundary. A skipped early hit must not cut the preceding gate.
                if (s.timing < 0 && s.event.hit && !next.sleeping && !allows(t, next)) {
                    ui.why[next.head] = RuleMiss + playedRule(t, next.head);
                    x.earlyHead = next.head;
                    x.earlyBlocked = true;
                } else if (s.timing < 0 && s.event.hit && !next.sleeping) {
                    retrigger = liveGate[t] && !x.noteEvent.tied;
                    x.earlyHead = next.head;
                    x.fillPending = false;
                    startEvent(s, s.timing);
                }
            }
            float notePhase = f - (x.earlyHead >= 0 && !x.earlyBlocked ? 1.f : 0.f);
            if (motion) {
                x.current = x.start + (x.end - x.start) * f * f * (3 - 2 * f);
                if (!x.chordWait && notePhase >= x.noteEvent.delay) {
                    if (x.fillPending) {
                        if (x.noteEvent.hit && !trackFill(t))
                            ui.why[l.head] = RuleMiss + OnFill;
                        x.noteEvent.hit &= trackFill(t);
                        x.fillPending = false;
                    }
                    // Sample FILL once at the attack, including shifted and delayed notes.
                    if (x.onset && x.noteEvent.hit && trackFill(t)) {
                        int style = val(FillStyle + t);
                        if (style == 4) {
                            ui.why[x.earlyHead >= 0 ? x.earlyHead : l.head] = BreakFill;
                            x.noteEvent.hit = false;
                        }
                        if (style > 0 && style < 4) {
                            x.noteEvent.tied = x.legato = false;
                            if (style == 3)
                                x.flamMs = 30;
                            else {
                                x.repeatCount = style == 1 ? 2 : 4;
                                x.uneven = style == 2;
                                x.flamMs = 0;
                                x.gateOverride = 40;
                                if (x.uneven) {
                                    Articulation rush;
                                    rush.spacing = 1;
                                    for (int i = 0; i <= x.repeatCount; i++)
                                        x.edges[i] = rush.boundary(i, x.repeatCount);
                                }
                            }
                        }
                    }
                    if (x.onset && x.noteEvent.hit)
                        ui.why[x.earlyHead >= 0 ? x.earlyHead : l.head] = audible ? Played : muteReason();
                    if (audible && x.noteEvent.hit) {
                        if (x.onset) {
                            // Record the musical target, before gain, offset, clipping and glide.
                            x.capturePitch = x.noteEvent.semi / 12.f;
                            x.onset = false;
                            x.glideFrom = x.pitch;
                            x.glidePos = x.hasPitch && x.glideMs ? 0.f : 1.f;
                            x.hasPitch = true;
                        }
                        x.pitch =
                            x.glidePos >= 1 ? x.next : x.glideFrom + (x.next - x.glideFrom) * x.glidePos;
                        if (x.glidePos < 1)
                            x.glidePos = std::min(1.f, x.glidePos + 1000.f * a.sampleTime / x.glideMs);
                        x.vel = x.velocity * .1f;
                        if (x.earlyHead < 0 || x.earlyBlocked)
                            x.previous = true;
                    }
                }
            }
            float local = x.pulsePhase((notePhase - x.noteEvent.delay) /
                                       std::max(.01f, 1.f - std::max(0.f, x.noteEvent.delay)));
            // Split only the first ratchet. Measure from the actual attack, including
            // any CHRD settling delay. Leave room for a distinct low and main gate.
            bool grace = false;
            if (x.flamMs && motion && !x.chordWait && audible && x.noteEvent.hit && local >= 0 && local < 1) {
                if (!x.mainStart) {
                    float increment = delta * speedFor(t,l.p[Rate]) *
                                      (x.uneven ? 1.f / x.edges[1] : x.repeatCount) /
                                      std::max(.01f, 1.f - std::max(0.f, x.noteEvent.delay));
                    float gap = std::min((1 - local) * .4f, increment * a.sampleRate * x.flamMs * .001f);
                    if (gap < 5 * increment)
                        x.flamMs = 0;
                    else {
                        x.graceStart = local;
                        x.mainStart = local + gap;
                        retrigger |= liveGate[t];
                    }
                }
                if (local < x.mainStart) {
                    grace = true;
                    x.vel *= .4f;
                } else if (x.mainStart)
                    local = (local - x.mainStart) / (1 - x.mainStart);
            }
            float part = local - std::floor(local);
            bool high =
                local < 0 ? x.tieIn
                          : ((x.noteEvent.tied && (!x.legato || local >= x.repeatCount - 1)) ||
                             (local < x.repeatCount &&
                              part < std::min(.999f, (x.gateOverride ? x.gateOverride : l.p[Gate]) * .01f)));
            if (grace)
                high = local - x.graceStart < (x.mainStart - x.graceStart) * .45f;
            bool gate = !retrigger && run && audible &&
                        (freeze || (x.chordWait ? (x.noteEvent.hit && x.noteEvent.tied)
                                                : (x.noteEvent.hit && x.started && high)));
            if (ext && (!locked || elapsed >= period) && !freeze)
                gate = false;
            if (motion)
                recordHit(t, gate, x.capturePitch, x.vel);
            if (liveGate[t] != gate) {
                liveGate[t] = gate;
                ui.gate.store(gate, std::memory_order_relaxed);
            }
            float data[] = {x.pitch, gate ? float(l.p[drift::Level]) : 0.f, x.current - driftOffset,
                            motion && x.eos && f < .5f ? 10.f : 0.f, x.vel};
            data[0] += incoming->get(PitchCV, t);
            for (int i = 0; i < 4; i++)
                outputs[BusOut + i].setVoltage(data[i == 3 ? 4 : i], t);
            auto& evt = events[t];
            if (due[t])
                evt.random = (mix(l.p[Seed] + l.head + unsigned(l.pass) * 67) % 10001) * .001f;
            if (gate && std::abs(evt.lastPitch - data[0]) > 1e-5f)
                evt.pitch.trigger();
            if (gate)
                evt.lastPitch = data[0];
            int sub = int(std::floor(local));
            if (gate && (!evt.gate || sub != evt.lastPart || due[t]))
                evt.ratchet.trigger();
            evt.gate = gate;
            evt.lastPart = sub;
            bool change = evt.pitch.process(a.sampleTime), rat = evt.ratchet.process(a.sampleTime),
                 rolled = evt.roll.process(a.sampleTime);
            if (packet) {
                auto& cv = packet->cv;
                int len = std::max(1, l.p[Length]);
                cv[End][t] = paused[t] ? 0 : data[3];
                cv[Phase][t] = x.started ? 10.f * ((x.count + len - 1) % len + f) / len : 0;
                cv[Step][t] = 10.f * std::clamp(l.head, 0, len - 1) / std::max(1, len - 1);
                cv[Change][t] = change ? 10 : 0;
                cv[Ratchet][t] = rat ? 10 : 0;
                cv[Accent][t] = gate && x.velocity > v[t].fx[Velocity] ? 10 : 0;
                cv[Random][t] = evt.random;
                cv[First][t] = motion && !paused[t] && x.started && l.head == 0 && f < .5f ? 10 : 0;
                cv[Last][t] = motion && !paused[t] && x.started && l.head == len - 1 && f < .5f ? 10 : 0;
                cv[Rest][t] = motion && !paused[t] && x.started && !x.noteEvent.hit ? 10 : 0;
                cv[RollPulse][t] = rolled ? 10 : 0;
                cv[Muted][t] = muted ? 10 : 0;
                cv[FillState][t] = trackFill(t) ? 10 : 0;
                cv[Active][t] = gate ? 10 : 0;
                cv[driftio::Scene][t] = std::max(0, activeScene.load()) * 1.25f;
            }
            const bool hub = ((t + 1) & groupMask) == 0;
            const int chCount = hub ? group : 1;
            const int hubTrack = t | groupMask;
            const int ch = t & groupMask;
            for (int c = 0; c < 5; c++) {
                const int jackT = c == 4 ? VelOut + t : 4 * t + c;
                const int jackHub = c == 4 ? VelOut + hubTrack : 4 * hubTrack + c;
                auto& outT = outputs[jackT];
                if (outT.channels > 0 && outT.channels != chCount)
                    outT.setChannels(chCount);
                if (!hub)
                    outT.setVoltage(data[c]);
                outputs[jackHub].setVoltage(data[c], ch);
            }
            if (motion && !paused[t]) {
                double advance = delta * speedFor(t,l.p[Rate]);
                if (ext && elapsed + a.sampleTime >= period - 1e-10)
                    x.phase = std::min(.999999, x.phase + advance);
                else
                    x.phase += advance;
                if (incoming->has(ClockGate, t))
                    x.phase = std::min(1., x.phase);
            }
        }
        if (packet)
            rightExpander.module->leftExpander.requestMessageFlip();
    }
};
#include "poly.inc"
#include "panel.hpp"
#include "score.inc"
#include "poly_panel.hpp"
void registerDrift(Plugin* p) {
    using namespace driftio;
    p->addModel(hostModel = createModel<Drift, DriftWidget>("Drift"));
    p->addModel(inputModel = createModel<InUnit, PolyPanel<true>>("DriftInPoly"));
    p->addModel(outputModel = createModel<OutUnit, PolyPanel<false>>("DriftOutPoly"));
}
