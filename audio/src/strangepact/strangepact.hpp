#pragma once
#include "trajectory.hpp"
#include "relationship.hpp"
#include "echoes.hpp"
#include "encounter.hpp"
#include "../../../video/src/latest_frame.hpp"
#include <sc/ui.hpp>
namespace strangepact {
using namespace rack;
constexpr const char* names[] = {"Rate", "Energy", "Chaos", "Damp", "Fold", "Memory", "Level"};
constexpr const char* interaction[] = {"A to B", "B to A", "Couple", "Bias", "Delay", "Drive", "Spread"};
constexpr const char* ins[] = {"IN A", "IN B", "V/OCT A", "V/OCT B", "CLK", "HIT", "HOLD", "RST"};
constexpr const char* outs[] = {"A", "B", "L", "R", "X", "Y", "Z", "ENV", "EVENT"};
const std::vector<std::string> models = {"Integrator", "Lorenz", "Rossler", "Chua"};
const std::vector<std::string> modes = {"Sync", "Repel", "Cross", "Ring", "Inject", "Mutate"};
inline std::string label(int i) {
    return i < AtoB ? names[i % Width] : interaction[i - AtoB];
}
const std::vector<std::string> views = {"Dual", "Overlay", "3D"};
const std::vector<std::string> axes = {"XY", "XZ", "YZ"};
constexpr const char* displayNames[] = {"History", "Persist", "Zoom", "Rotate", "Tilt"};
#ifdef SC_COMBINED
using Base = video::StyledModule;
#else
using Base = sc::ModuleBase;
#endif
struct LumaField {
    static constexpr int side = 128;
    unsigned revision = 0;
    std::array<float, side * side> pixels;
    float sample(Point p) const {
        auto coord = [](float x) { return clamp((soft(x) + 1) * (.5f * side) - .5f, 0.f, float(side - 1)); };
        float x = coord(p.x), y = coord(p.y);
        int i = std::min(int(x), side - 2), j = std::min(int(y), side - 2);
        auto row = [&](int n) {
            const float* a = &pixels[n * side + i];
            return a[0] + (x - i) * (a[1] - a[0]);
        };
        float a = row(j);
        return 2 * clamp(a + (y - j) * (row(j + 1) - a), 0.f, 1.f) - 1;
    }
};
struct StrangePact : Base {
    enum {
        Influence = Count,
        ModelA = 2 * Count,
        ModelB,
        Interaction,
        ViewMode,
        Projection,
        Freeze,
        Visual,
        VisualInfluence = Visual + DisplayCount,
        LightA = VisualInfluence + DisplayCount,
        LightB,
        LightDepth,
        Map = LightDepth + 2,
        Brightness,
        Radius,
        Scars,
        ScarDepth,
        ScarDecay,
        HideScars,
        Echoes,
        Pact,
        Root,
        Scale,
        Encounter,
        Ghosts,
        Threads,
        Bloom,
        EncounterEdge,
        Params
    };
    enum {
        InA = Count,
        InB,
        PitchA,
        PitchB,
        Clock,
        Hit,
        Hold,
        Reset,
        VisualCv,
        VideoIn = VisualCv + DisplayCount,
        LightCv,
        Run = LightCv + 2,
        Inputs
    };
    enum {
        A,
        B,
        L,
        R,
        X,
        Y,
        Z,
        Env,
        EventOut,
        Image,
        MaskA,
        MaskB,
        Dist,
        SyncOut,
        Tension,
        Collide,
        Escape,
        Orbit,
        RecallA,
        RecallB,
        Age,
        Density,
        NoteA,
        NoteB,
        Outputs
    };
    video::LatestFrame<LumaField> fields;
    std::atomic<unsigned> revision{1};
    const LumaField* field = nullptr;
    engine::Input sampled;
#ifdef SC_COMBINED
    engine::Input* sampledTakeInput(int id) override { return id == VideoIn ? &sampled : nullptr; }
#endif
    void invalidateField() { revision.fetch_add(1, std::memory_order_release); }
    void onPortChange(const PortChangeEvent& e) override {
        Base::onPortChange(e);
        if (e.type == engine::Port::OUTPUT && e.portId >= RecallA && e.portId < Outputs) {
            unsigned bit = 1u << (e.portId - RecallA);
            if (e.connecting)
                musicDemand |= bit;
            else
                musicDemand &= ~bit;
        }
        if (e.type == engine::Port::OUTPUT && e.portId >= Dist && e.portId <= Orbit) {
            unsigned bit = 1u << (e.portId - Dist);
            if (e.connecting)
                demand |= bit;
            else {
                demand &= ~bit;
                if (e.portId != Collide || !encounter.mode)
                    relation.prior &= ~bit;
            }
        }
        if (e.type == engine::Port::INPUT && e.portId == VideoIn)
            invalidateField();
    }
    void onBypass(const BypassEvent& e) override {
        Base::onBypass(e);
        invalidateField();
    }
    void applyField(Settings& s) {
        auto* lane = &sampled;
#ifdef SC_COMBINED
        if (replayId >= 0)
            lane = &inputs[VideoIn];
        else
#endif
        {
            if (auto* next = fields.consume())
                field = next;
            bool valid = field && field->revision == revision.load(std::memory_order_acquire);
            sampled.channels = 2;
            for (int i = 0; i < 2; ++i)
                sampled.setVoltage(valid ? field->sample(core.voice[i].pos) : 0.f, i);
        }
        for (int i = 0; i < 2; ++i)
            s.in[i] += 10.f * lane->getVoltage(i) * mod(LightA + i).liveNorm;
    }
    ScarField scars;
    EchoMemory echoes;
    EncounterState encounter;
    inline static const std::vector<std::string> edges = {"Collide", "Escape", "Both"};
    // One coherent contact snapshot. Upper 48 bits use the field clock.
    std::atomic<uint64_t> contact{0};
    inline static const std::vector<std::string> encounters = {"Off",      "Exchange", "Inherit", "Repel",
                                                               "Entangle", "Merge",    "Mutate"};
    bool wantsField() {
        if (choice(HideScars) || choice(Freeze))
            return false;
#ifdef SC_COMBINED
        if (replayId >= 0)
            return true;
#endif
        return previewRemaining > 0 || previewRequest.load(std::memory_order_relaxed) ||
               (outputs[Image].isConnected() && choice(Projection) == XY && choice(ViewMode) != Spatial);
    }

    unsigned musicDemand = 0;
    inline static const std::vector<std::string> roots = {"C",  "C#", "D",  "D#", "E",  "F",
                                                          "F#", "G",  "G#", "A",  "A#", "B"};
    inline static const std::vector<std::string> scales = {"Chromatic", "Major", "Natural minor",
                                                           "Major pentatonic", "Minor pentatonic"};
    static constexpr float depths[] = {0, .2f, .4f, .6f, .8f, 1};
    static constexpr float halfLives[] = {.125f, .25f, .5f, 1, 2, 4};
    bool visibleScars() { return choice(Scars) && !choice(HideScars); }
    Relationship relation;
    unsigned demand = 0;
    static constexpr float radii[] = {.05f, .10f, .15f, .20f, .30f, .40f};
    static constexpr float opacity[] = {.1f, .2f, .35f, .5f, .75f, 1.f};
    Engine core;
    Trajectory trajectory;
    // A draw renews a brief lease. Hidden panels stop requesting samples even
    // when Rack stops stepping the UI. No clock or GL calls in process().
    std::atomic<bool> previewRequest{false};
    int previewRemaining = 0;
    bool tracing = false;
    bool videoConnected() {
        return outputs[Image].isConnected() || outputs[MaskA].isConnected() || outputs[MaskB].isConnected();
    }
    bool traceRequested(float sampleRate) {
#ifdef SC_COMBINED
        // A detached take has graph routes instead of physical Rack cables.
        if (replayId >= 0)
            return true;
#endif
        if (previewRemaining > 0) {
            --previewRemaining;
            return true;
        }
        if (!previewRequest.load(std::memory_order_relaxed))
            return videoConnected();
        previewRequest.store(false, std::memory_order_relaxed);
        previewRemaining = int(sampleRate * .10f);
        return true;
    }
    ViewSettings settingsForFrame() {
        ViewSettings v;
        v.view = choice(ViewMode);
        v.axis = choice(Projection);
        for (int i = 0; i < DisplayCount; ++i)
            v.control[i] = mod(Visual + i).liveNorm;
        return v;
    }
    sc::SchmittGate clk, hit, hold, rst, run;
    StrangePact() {
        config(Params, Inputs, Outputs, 0);
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        for (int i = 0; i < Count; ++i) {
            std::string name = (i < Width ? "A " : i < AtoB ? "B " : "") + label(i);
            configParam(i, 0, 1, defaults[i], name, "%", 0, 100);
            configParam(Influence + i, -1, 1, 0, name + " influence", "%", 0, 100);
            configInput(i, name + " CV");
        }
        configSwitch(ModelA, 0, 3, Integrator, "System A", models);
        configSwitch(ModelB, 0, 3, Lorenz, "System B", models);
        configSwitch(Interaction, 0, 5, Cross, "Coupling", modes);
        configSwitch(ViewMode, 0, 2, Dual, "View", views);
        configSwitch(Projection, 0, 2, XZ, "Projection", axes);
        configSwitch(Freeze, 0, 1, 0, "Freeze visual history", {"Live", "Frozen"});
        for (int i = 0; i < DisplayCount; ++i) {
            std::string name = displayNames[i];
            configParam(Visual + i, 0, 1, ViewSettings{}.control[i], name, "%", 0, 100);
            configParam(VisualInfluence + i, -1, 1, 0, name + " influence", "%", 0, 100);
            configInput(VisualCv + i, name + " CV");
        }
        configInput(VideoIn, "Image for XY sampling");
        configInput(Run, "Run gate (normalled high)");
        for (int i = 0; i < 2; ++i) {
            std::string name = i ? "Light B" : "Light A";
            configParam(LightA + i, 0, 1, .5f, name, "%", 0, 100);
            configParam(LightDepth + i, -1, 1, 0, name + " influence", "%", 0, 100);
            configInput(LightCv + i, name + " CV");
        }
        configSwitch(Map, 0, 1, 0, "XY input map", {"Off", "On"});
        configSwitch(Brightness, 0, 5, 2, "Map brightness", {"10%", "20%", "35%", "50%", "75%", "100%"});
        configSwitch(Radius, 0, 5, 2, "Contact distance", {"5%", "10%", "15%", "20%", "30%", "40%"});
        configSwitch(Scars, 0, 1, 0, "Scars", {"Off", "On"});
        configSwitch(ScarDepth, 0, 5, 3, "Scar feedback", {"0%", "20%", "40%", "60%", "80%", "100%"});
        configSwitch(ScarDecay, 0, 5, 3, "Scar half-life",
                     {"125 ms", "250 ms", "500 ms", "1 s", "2 s", "4 s"});
        configSwitch(HideScars, 0, 1, 0, "Scar trails", {"Visible", "Hidden"});
        configSwitch(Echoes, 0, 5, 0, "Echoes (requires Scars)", {"Off", "20%", "40%", "60%", "80%", "100%"});
        configSwitch(Pact, 0, 5, 0, "Harmonic Pact", {"Off", "20%", "40%", "60%", "80%", "100%"});
        configSwitch(Root, 0, 11, 0, "Harmonic root", roots);
        configSwitch(Scale, 0, 4, 0, "Harmonic scale", scales);
        configSwitch(EncounterEdge, 0, 2, 0, "Encounter trigger", edges);
        configSwitch(Encounter, 0, 6, 0, "Encounter mode", encounters);
        for (int i = Ghosts; i <= Bloom; ++i)
            configSwitch(i, 0, 1, 0,
                         i == Ghosts    ? "Ghosts"
                         : i == Threads ? "Threads"
                                        : "Bloom",
                         {"Off", "On"});
        configOutput(RecallA, "Recall A reads B (10 V, 1 ms)");
        configOutput(RecallB, "Recall B reads A (10 V, 1 ms)");
        configOutput(Age, "Last recall age (A/B, 1 V/s, 0–10 V)");
        configOutput(Density, "Local trail density (A/B, 0–10 V)");
        configOutput(NoteA, "Pitch A (1 V/oct)");
        configOutput(NoteB, "Pitch B (1 V/oct)");
        configOutput(Dist, "XYZ distance (0–10 V)");
        configOutput(SyncOut, "Motion alignment (0–10 V)");
        configOutput(Tension, "Coupling strength (0–10 V)");
        configOutput(Collide, "Enter contact (10 V, 1 ms)");
        configOutput(Escape, "Leave contact (10 V, 1 ms)");
        configOutput(Orbit, "Relative XY rotation (±5 V)");
        configOutput(Image, "Trajectory image");
        configOutput(MaskA, "A trace mask");
        configOutput(MaskB, "B trace mask");
        for (int i = InA; i < VisualCv; ++i)
            configInput(i, ins[i - InA]);
        for (int i = 0; i < Image; ++i)
            configOutput(i, std::string(outs[i]) + (i >= X && i <= Z ? " (A/B, ±5 V)" : ""));
    }
    void onReset(const ResetEvent& e) override {
        Base::onReset(e);
        core.reset();
        echoes.reset();
        relation = {};
        encounter = {};
        contact.store(0, std::memory_order_relaxed);
        scars.reset();
        trajectory.reset();
        clk.reset();
        hit.reset();
        hold.reset();
        rst.reset();
        run.reset();
        invalidateField();
        setDefaultAccent(sc::ProductId::Audio);
    }
    static int depthId(int i) {
        return i >= LightA ? LightDepth + i - LightA
               : i < Count ? Influence + i
                           : VisualInfluence + i - Visual;
    }
    static int cvId(int i) {
        return i >= LightA ? LightCv + i - LightA : i < Count ? i : VisualCv + i - Visual;
    }
    sc::ui::CvModResult mod(int i) {
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[depthId(i)].getValue(),
                                            clean(inputs[cvId(i)].getVoltage()), -10, 10, false);
    }
    int choice(int id) {
        if (id == EncounterEdge)
            return clamp(int(params[id].getValue() + .5f), 0, 2);
        if (id >= Encounter)
            return clamp(int(params[id].getValue() + .5f), 0, id == Encounter ? 6 : 1);
        if (id >= Echoes)
            return clamp(int(params[id].getValue() + .5f), 0, id == Root ? 11 : id == Scale ? 4 : 5);
        return clamp(
            int(params[id].getValue() + .5f), 0,
            id == Interaction || id == Brightness || id == Radius || id == ScarDepth || id == ScarDecay ? 5
            : id == Freeze || id == Map || id == Scars || id == HideScars                               ? 1
            : id >= ViewMode                                                                            ? 2
                                                                                                        : 3);
    }
    void process(const ProcessArgs& args) override {
        bool pulse = clk.process(inputs[Clock].getVoltage());
        pulse = hit.process(inputs[Hit].getVoltage()) || pulse;
        hold.process(inputs[Hold].getVoltage());
        run.process(inputs[Run].getNormalVoltage(10.f));
        bool frozen = hold.isHigh() || !run.isHigh();
        int mode = choice(Encounter);
        if (mode != encounter.mode) {
            if (!(demand & (Relationship::Collide | Relationship::Escape)))
                relation.prior &= ~Relationship::Collide;
            encounter.select(mode);
            contact.store(0, std::memory_order_relaxed);
        }
        bool remember = params[Scars].getValue() >= .5f;
        if (!remember && scars.active) {
            scars.reset();
            contact.store(0, std::memory_order_relaxed);
        }
        bool music =
            musicDemand || params[Pact].getValue() >= .5f || (remember && params[Echoes].getValue() >= .5f);
        if (echoes.active && (!music || (!remember && echoes.recording)))
            echoes.reset();
        bool reset = rst.process(inputs[Reset].getVoltage());
        if (reset) {
            core.reset();
            echoes.reset();
            relation = {};
            encounter = {};
            contact.store(0, std::memory_order_relaxed);
            scars.reset();
            trajectory.reset();
        } else if (frozen)
            core.trigger = 0;
        else {
            Settings s;
            for (int i = 0; i < Count; ++i)
                s.p[i] = mod(i).liveNorm;
            for (int i = 0; i < 2; ++i) {
                s.model[i] = choice(ModelA + i);
                s.pitch[i] = clean(inputs[PitchA + i].getVoltage());
                s.in[i] = clean(inputs[InA + i].getVoltage());
            }
            if (inputs[VideoIn].isConnected())
                applyField(s);
            if (remember)
                scars.process(s, core, args.sampleTime, halfLives[choice(ScarDecay)],
                              depths[choice(ScarDepth)]);
            if (music) {
                int depth = remember ? choice(Echoes) : 0, bind = choice(Pact);
                echoes.process(s, core, scars, args.sampleTime,
                               remember && (depth || bind || (musicDemand & 15)), depths[depth], depths[bind],
                               choice(Root), choice(Scale), [this] { return wantsField(); });
            }
            if (mode)
                encounter.apply(s, core, args.sampleTime);
            s.mode = choice(Interaction);
            core.tick(s, args.sampleTime, pulse,
                      demand & Relationship::Tension ? &relation.tension : nullptr);
            if (traceRequested(args.sampleRate)) {
                if (!choice(Freeze)) {
                    if (!tracing)
                        trajectory.reset();
                    trajectory.push(core, args.sampleRate);
                    tracing = true;
                }
            } else {
                tracing = false;
            }
        }
        for (int i = X; i <= Z; ++i)
            outputs[i].setChannels(2);
        for (int i = 0; i < 2; ++i) {
            auto& v = core.voice[i];
            outputs[A + i].setVoltage(frozen ? 0 : v.audio);
            outputs[X].setVoltage(5 * soft(v.pos.x), i);
            outputs[Y].setVoltage(5 * soft(v.pos.y), i);
            outputs[Z].setVoltage(5 * soft(v.pos.z), i);
        }
        if (frozen && echoes.active)
            for (auto& p : echoes.part)
                p.pulse = 0;
        if (musicDemand) {
            outputs[Age].setChannels(2);
            outputs[Density].setChannels(2);
            for (int i = 0; i < 2; ++i) {
                auto& p = echoes.part[i];
                outputs[RecallA + i].setVoltage(p.pulse > 0 ? 10 : 0);
                outputs[Age].setVoltage(p.age, i);
                outputs[Density].setVoltage(p.density, i);
                outputs[NoteA + i].setVoltage(p.pitch);
            }
        }
        unsigned monitor = demand | (mode ? unsigned(Relationship::Collide) : 0u);
        if (monitor) {
            if (frozen || reset)
                relation.silence();
            if (!frozen || reset) {
                auto pos = [&](int i) {
                    return Point{outputs[X].getVoltage(i) * .2f, outputs[Y].getVoltage(i) * .2f,
                                 outputs[Z].getVoltage(i) * .2f};
                };
                bool tracked = mode && (relation.prior & (Relationship::Collide | Relationship::Escape));
                bool wasInside = relation.inside;
                if (monitor & ~Relationship::Tension)
                    relation.advance(pos(0), pos(1), args.sampleTime, monitor,
                                     monitor & (Relationship::Collide | Relationship::Escape)
                                         ? radii[choice(Radius)]
                                         : 0.f);
                if (tracked && wasInside != relation.inside) {
                    int edge = choice(EncounterEdge);
                    if ((edge == 2 || edge == int(wasInside)) && encounter.enter(core) && remember &&
                        wantsField()) {
                        auto a = pos(0), b = pos(1);
                        auto axis = [](float v) {
                            return clamp(int((v + 2) * (.25f * ScarField::side)), 0, ScarField::side - 1);
                        };
                        int cell = axis(a.x + b.x) + ScarField::side * axis(a.y + b.y);
                        contact.store((scars.published.load(std::memory_order_relaxed) << 16) |
                                          (encounter.donor << 14) | cell,
                                      std::memory_order_release);
                    }
                }
            }
            outputs[Dist].setVoltage(relation.distance);
            outputs[SyncOut].setVoltage(relation.sync);
            outputs[Tension].setVoltage(relation.tension);
            outputs[Collide].setVoltage(relation.enter > 0 ? 10.f : 0.f);
            outputs[Escape].setVoltage(relation.leave > 0 ? 10.f : 0.f);
            outputs[Orbit].setVoltage(relation.orbit);
        }
        outputs[L].setVoltage(frozen ? 0 : core.left);
        outputs[R].setVoltage(frozen ? 0 : core.right);
        outputs[Env].setVoltage(10 * core.activity);
        outputs[EventOut].setVoltage(!frozen && core.trigger > 0 ? 10 : 0);
    }
};

} // namespace strangepact
