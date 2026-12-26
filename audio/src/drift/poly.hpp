#pragma once
namespace driftio {
inline Model *hostModel = nullptr, *inputModel = nullptr, *outputModel = nullptr;
inline bool matches(Module* m, Model* model) {
    return model && m && m->model == model && !m->isBypassed();
}
enum In {
    SeedCV,
    FillGate,
    ChanceCV,
    VariationCV,
    OctaveCV,
    LengthCV,
    HoldGate,
    ResetGate,
    MutateCV,
    SoloGate,
    ClockGate,
    RunGate,
    PitchCV,
    DegreesCV,
    JumpCV,
    RateCV,
    GateCV,
    TieCV,
    RotateCV,
    CycleCV,
    HumanCV,
    VelocityCV,
    Inputs
};
enum Out {
    End,
    Phase,
    Step,
    Change,
    Ratchet,
    Accent,
    Random,
    First,
    Last,
    Rest,
    RollPulse,
    Muted,
    FillState,
    Active,
    Scene,
    Outputs
};
struct Routing {
    const char *code, *name;
};
constexpr Routing ins[] = {{"SEED", "Seed"},
                           {"FILL", "Fill"},
                           {"CHNC", "Chance"},
                           {"VAR", "Variation"},
                           {"OCT", "Octave"},
                           {"LEN", "Length"},
                           {"HOLD", "Hold"},
                           {"RST", "Reset"},
                           {"MUT", "Mutate"},
                           {"SOLO", "Solo"},
                           {"CLK", "Clock"},
                           {"RUN", "Run"},
                           {"TRNS", "Transpose V/oct"},
                           {"DEG", "Degrees"},
                           {"JUMP", "Octave jump"},
                           {"RATE", "Rate"},
                           {"GATE", "Gate length"},
                           {"TIE", "Tie"},
                           {"ROT", "Rotate"},
                           {"CYC", "Cycle chance"},
                           {"HMNZ", "Humanize"},
                           {"VEL", "Velocity"}};
constexpr Routing outs[] = {{"EOS", "End of sequence"}, {"PHAS", "Phase"},      {"STEP", "Step"},
                            {"CHG", "Pitch change"},    {"RAT", "Ratchet"},     {"ACC", "Accent"},
                            {"RAND", "Random"},         {"FRST", "First step"}, {"LAST", "Last step"},
                            {"REST", "Rest"},           {"ROLL", "New seed"},   {"MUTE", "Mute"},
                            {"FILL", "Fill"},           {"ACT", "Active gate"}, {"SCN", "Scene"}};
static_assert(std::size(ins) == Inputs && std::size(outs) == Outputs);
struct Incoming {
    int64_t frame = -1, source = -1;
    int lane[Inputs]{}, channels[8]{};
    float cv[8][8]{};
    bool has(int signal, int t) const {
        int i = lane[signal] - 1;
        return i >= 0 && t < channels[i];
    }
    float get(int signal, int t) const { return has(signal, t) ? cv[lane[signal] - 1][t] : 0.f; }
};
struct Outgoing {
    int64_t frame = -1, source = -1;
    float cv[Outputs][8]{};
};
template <bool input> struct PolyUnit : sc::ModuleBase {
    static constexpr int count = input ? int(Inputs) : int(Outputs);
    static constexpr const Routing* routes = input ? ins : outs;
    std::atomic<bool> connected{false};
    Outgoing packets[2];
    PolyUnit() {
        config(8, input ? 8 : 0, input ? 0 : 8, 0);
        setDefaultAccent(sc::ProductId::Audio);
        std::vector<std::string> names;
        for (int i = 0; i < count; i++)
            names.push_back(routes[i].name);
        for (int i = 0; i < 8; i++) {
            auto label = "Bus " + std::to_string(i + 1);
            configSwitch(i, 0, count - 1, i, label, names)->randomizeEnabled = false;
            if (input)
                configInput(i, label + " (channels 1-8)");
            else
                configOutput(i, label + " (channels 1-8)");
        }
        if (!input) {
            leftExpander.producerMessage = &packets[0];
            leftExpander.consumerMessage = &packets[1];
        }
    }
    void mapping(int (&ids)[8]) {
        unsigned used = 0;
        for (int i = 0; i < 8; i++) {
            float raw = params[i].getValue();
            int id = std::isfinite(raw) ? int(std::round(std::clamp(raw, 0.f, float(count - 1)))) : i;
            while (used & (1u << id))
                id = (id + 1) % count;
            used |= 1u << id;
            ids[i] = id;
        }
    }
    void onBypass(const BypassEvent&) override { connected = false; }
    void process(const ProcessArgs& a) override;
};
using InUnit = PolyUnit<true>;
using OutUnit = PolyUnit<false>;
} // namespace driftio
