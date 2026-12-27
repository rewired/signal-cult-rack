#pragma once
#include "trajectory.hpp"
#include <sc/ui.hpp>
namespace rift {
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
struct Rift : Base {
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
        Params = VisualInfluence + DisplayCount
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
        Inputs = VisualCv + DisplayCount
    };
    enum { A, B, L, R, X, Y, Z, Env, EventOut, Image, MaskA, MaskB, Outputs };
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
        if (videoConnected())
            return true;
        if (previewRemaining > 0) {
            --previewRemaining;
            return true;
        }
        if (!previewRequest.load(std::memory_order_relaxed))
            return false;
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
    sc::SchmittGate clk, hit, hold, rst;
    Rift() {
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
        configOutput(Image, "Trajectory image");
        configOutput(MaskA, "A trace mask");
        configOutput(MaskB, "B trace mask");
        for (int i = InA; i < VisualCv; ++i)
            configInput(i, ins[i - InA]);
        for (int i = 0; i < Image; ++i)
            configOutput(i, std::string(outs[i]) + (i >= X && i <= Z ? " (A/B, ±5 V)" : ""));
    }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        core.reset();
        trajectory.reset();
        clk.reset();
        hit.reset();
        hold.reset();
        rst.reset();
        setDefaultAccent(sc::ProductId::Audio);
    }
    static int depthId(int i) { return i < Count ? Influence + i : VisualInfluence + i - Visual; }
    static int cvId(int i) { return i < Count ? i : VisualCv + i - Visual; }
    sc::ui::CvModResult mod(int i) {
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[depthId(i)].getValue(),
                                            clean(inputs[cvId(i)].getVoltage()), -10, 10, false);
    }
    int choice(int id) {
        return clamp(int(params[id].getValue() + .5f), 0,
                     id == Interaction ? 5
                     : id == Freeze    ? 1
                     : id >= ViewMode  ? 2
                                       : 3);
    }
    void process(const ProcessArgs& args) override {
        bool pulse = clk.process(inputs[Clock].getVoltage());
        pulse = hit.process(inputs[Hit].getVoltage()) || pulse;
        hold.process(inputs[Hold].getVoltage());
        bool frozen = hold.isHigh();
        if (rst.process(inputs[Reset].getVoltage())) {
            core.reset();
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
                s.in[i] = inputs[InA + i].getVoltage();
            }
            s.mode = choice(Interaction);
            core.tick(s, args.sampleTime, pulse);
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
        outputs[L].setVoltage(frozen ? 0 : core.left);
        outputs[R].setVoltage(frozen ? 0 : core.right);
        outputs[Env].setVoltage(10 * core.activity);
        outputs[EventOut].setVoltage(!frozen && core.trigger > 0 ? 10 : 0);
    }
};

} // namespace rift
