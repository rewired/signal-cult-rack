#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>
#include <sc/dock_light.hpp>
#include "motor.hpp"
#include <limits>

namespace rotor {
using namespace rack;
constexpr const char* labels[] = {"PITCH", "FINE",   "TORQUE", "INERTIA", "DRAG",  "LOAD",  "BRAKE",
                                  "SERVO", "WOBBLE", "WEAR",   "FLUX",    "SHAPE", "BLEND", "BODY"};
constexpr const char* names[] = {"Pitch",
                                 "Fine tune",
                                 "Motor torque",
                                 "Flywheel inertia",
                                 "Bearing friction",
                                 "Shaft load",
                                 "Brake force",
                                 "Speed regulation",
                                 "Imbalance",
                                 "Bearing wear",
                                 "Magnetic harmonics",
                                 "Optical harmonics",
                                 "Magnetic to optical",
                                 "Motor noise in mix"};
constexpr const char* taps[] = {"MAG", "OPT", "COMM", "BODY", "OUT", "RPM", "PHASE", "ENERGY", "INDEX"};
constexpr const char* tip[] = {"Magnetic pickup",
                               "Optical disc",
                               "Commutator",
                               "Motor noise only",
                               "Pickup mix and motor noise",
                               "Speed (750 RPM/V)",
                               "Geared shaft phase",
                               "Kinetic energy",
                               "One pulse per geared cycle"};
constexpr float initial[] = {-1, 0, 66, 54, 9, 0, 0, 38, 12, 24, 46, 62, 18, 38};
enum Jack { Key = Count, Run, Reset, Reverse, GapCV, BarsCV, WidthCV, AngleCV };
constexpr const char* jack[] = {"V/OCT", "RUN", "RST", "REV"};
enum {
    Poles = 2 * Count,
    Monitor,
    MotorType,
    DriveMode,
    Gap,
    GapDepth,
    Bars,
    BarsDepth,
    Width,
    WidthDepth,
    Angle,
    AngleDepth,
    Scan,
    Turns,
    Cycles,
    Params
};
constexpr const char* modes[] = {"SERVO", "FREE", "COAST"};
constexpr const char* states[] = {"STOPPED", "FORWARD",    "REVERSE", "COAST",     "OVERLOAD", "RPM LIMIT",
                                  "BRAKING", "SOFT LIMIT", "RUN LOW", "NO TORQUE", "BRAKED",   "SCANNING"};
int choice(float v, int high) {
    return std::isfinite(v) ? int(std::clamp(v, 0.f, float(high)) + .5f) : 0;
}
// A small fractional-octave table plus a second-order residual avoids
// exp2 per voice under continuous pitch CV. Build once outside process().
inline const auto octaveTable = [] {
    std::array<double, 256> table{};
    for (int i = 0; i < 256; ++i)
        table[i] = 261.625565 * std::exp2(i / 256. - 18);
    return table;
}();
inline double pitchHz(double octaves) {
    // Key +/-12 V, Pitch +/-5 octaves and Fine +/-100 cents.
    if (!(octaves >= -18 && octaves <= 18))
        return 261.625565;
    double steps = (octaves + 18) * 256;
    int index = int(steps);
    double x = (steps - index) * (.6931471805599453 / 256);
    return std::max(.01,
                    octaveTable[index & 255] * double(uint64_t(1) << (index >> 8)) * (1 + x * (1 + .5 * x)));
}
struct Voice {
    double octaves = 100, hz = 0;
    Motor motor;
    int afterSwitch = 0;
    float beforeRPM = 0;
    int previousType = -1;
    sc::SchmittGate run, reset, reverse;
};
static Model *motorModel = nullptr, *gearModel = nullptr;
// One coherent display voice, in unipolar volts, for a Shader Rite bank.
struct VisualFrame {
    int64_t source = -1, frame = -2;
    float cv[8]{};
    int voices = 0;
    double phase[16]{};
};
struct GearMessage {
    bool visual = false;
    int64_t source = -1, frame = -2;
    int turns = 128, cycles = 1;
    bool wave = false;
};
struct Rotor : sc::ui::CvBankModule {
    GearMessage inbox[2];
    std::atomic<bool> linked{false};
    std::atomic<int> external{0};
    Voice voices[16];
    std::atomic<float> speed{0}, angle{0}, energy{0};
    std::atomic<int> state{0}, active{1}, viewed{0};
    Rate rate;
    int lastTurns = 128, lastCycles = 1;
    double gearRatio = 1. / 128;
    float sampleRate = 48000;
    struct Readout {
        std::atomic<float> torque{0}, load{0}, drive{0}, resistance{0}, brake{0}, rpm{0};
        std::atomic<int> run{0}, status{0}, voice{1}, model{0};
        // A single audio writer never waits for the menu reader.
        std::atomic<unsigned> generation{0};
        struct Snapshot {
            float torque, load, drive, resistance, brake, rpm;
            int run, status, voice, model;
        };
        bool read(Snapshot& s) const {
            auto start = generation.load(std::memory_order_acquire);
            if (start & 1) return false;
            s = {torque.load(), load.load(), drive.load(), resistance.load(), brake.load(), rpm.load(),
                 run.load(), status.load(), voice.load(), model.load()};
            std::atomic_thread_fence(std::memory_order_acquire);
            return generation.load(std::memory_order_relaxed) == start;
        }
        void capture(const Motor& m, const double* p, bool enabled, int reason, int c) {
            unsigned start = generation.load(std::memory_order_relaxed);
            generation.store(start + 1, std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_release);
            torque.store(p[Torque] * 100, std::memory_order_relaxed);
            load.store(p[Load] * 100, std::memory_order_relaxed);
            drive.store(m.available, std::memory_order_relaxed);
            resistance.store(m.resistanceForce, std::memory_order_relaxed);
            brake.store(m.brakeForce, std::memory_order_relaxed);
            rpm.store(m.rps * 60, std::memory_order_relaxed);
            status.store(reason, std::memory_order_relaxed);
            run.store(enabled, std::memory_order_relaxed);
            voice.store(c + 1, std::memory_order_relaxed);
            model.store(int(m.lastDesign), std::memory_order_relaxed);
            generation.store(start + 2, std::memory_order_release);
        }
    } live, switched;
    std::atomic<float> beforeRPM{0};
    std::atomic<int> previousType{-1};
    std::atomic<float> shownReceiver{0};
    std::atomic<float> shownDuty{.5f};
    std::atomic<int> shownBars{8};
    int channels = 0, skip = 0;
    int turns() {
        float v = params[Turns].getValue();
        return std::isfinite(v) ? int(std::clamp(v, 1.f, 128.f) + .5f) : 128;
    }
    int cycles() {
        return 1 + choice(params[Cycles].getValue() - 1.f, 15);
    }
    std::string ratioLabel() {
        int activeGear = external.load(std::memory_order_relaxed);
        if (activeGear)
            return string::f("%d:%d", activeGear >> 8, activeGear & 255);
        return cycles() == 1 ? string::f("/%d", turns()) : string::f("%d:%d", cycles(), turns());
    }
    int poles() { return 2 << choice(params[Poles].getValue(), 5); }
    static float range(int i) { return i == Pitch ? 5 : 100; }
    static float low(int i) { return i <= Fine ? -range(i) : 0; }
    Design design() { return static_cast<Design>(choice(params[MotorType].getValue(), designCount - 1)); }
    Operation operation() { return static_cast<Operation>(choice(params[DriveMode].getValue(), 2)); }
    Rotor() {
        rightExpander.producerMessage = &inbox[0];
        rightExpander.consumerMessage = &inbox[1];
        config(Params, AngleCV + 1, Taps, 0);
        auto* turns = configParam(Turns, 1, 128, 128, "Gearbox input", " turns");
        turns->snapEnabled = true;
        turns->randomizeEnabled = false;
        auto* cycles = configParam(Cycles, 1, 16, 1, "Gearbox output", " cycles");
        cycles->snapEnabled = true;
        cycles->randomizeEnabled = false;
        configSwitch(Scan, 0, 1, 0, "Optical scan at rest", {"Off", "On"})->randomizeEnabled = false;
        configParam(Angle, -180, 180, 0, "IR receiver angle", " deg");
        configInput(AngleCV, "IR receiver angle CV");
        configParam(AngleDepth, -1, 1, 0, "IR angle influence", "%", 0, 100);
        configParam(Width, 5, 95, 50, "Optical pulse width", "%");
        configInput(WidthCV, "Optical pulse width CV");
        configParam(WidthDepth, -1, 1, 0, "Optical width influence", "%", 0, 100);
        configParam(Gap, .5f, 5.f, 2.f, "IR receiver gap", " mm");
        configParam(Bars, 1, 64, 8, "Optical bars")->snapEnabled = true;
        configInput(GapCV, "IR receiver gap CV");
        configInput(BarsCV, "Optical bars CV");
        configParam(GapDepth, -1, 1, 0, "IR gap influence", "%", 0, 100);
        configParam(BarsDepth, -1, 1, 0, "Optical bars influence", "%", 0, 100);
        configSwitch(Poles, 0, 5, 2, "Pickup periods per shaft turn", {"2", "4", "8", "16", "32", "64"});
        configParam(Monitor, 0, 15, 0, "Display voice", "", 0, 1, 1)->snapEnabled = true;
        getParamQuantity(Monitor)->randomizeEnabled = false;
        std::vector<std::string> designs;
        for (auto& profile : profiles)
            designs.emplace_back(profile.name);
        configSwitch(MotorType, 0, designCount - 1, 0, "Motor design", designs);
        configSwitch(DriveMode, 0, 2, 0, "Operating mode", {modes[0], modes[1], modes[2]});
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        for (int i = 0; i < Count; i++) {
            configParam(i, low(i), range(i), initial[i], names[i],
                        i == Pitch  ? " oct"
                        : i == Fine ? " ct"
                                    : "%");
            configParam(Count + i, -1, 1, 0, std::string(names[i]) + " influence", "%", 0, 100);
            configInput(i, std::string(names[i]) + " CV");
        }
        for (int i = 0; i < 4; i++)
            configInput(Key + i, jack[i]);
        for (int i = 0; i < Taps; i++)
            configOutput(i, tip[i]);
    }
    float volts(int i, int c) {
        float v = inputs[i].getPolyVoltage(c);
        return std::isfinite(v) ? std::clamp(v, -12.f, 12.f) : 0.f;
    }
    static float bounded(float v, float minimum = 0.f) {
        return std::isfinite(v) ? std::clamp(v, minimum, 1.f) : 0.f;
    }
    float influenceOf(int id) { return bounded(params[id].getValue(), -1.f); }
    float base(int i) { return bounded((params[i].getValue() - low(i)) / (range(i) - low(i))); }
    auto mod(int i, int c) {
        return sc::ui::evaluateCvModulation(base(i), influenceOf(Count + i), volts(i, c), -10, 10,
                                            false);
    }
    float sensorNorm(int param) {
        if (param == Angle)
            return bounded(.5f + params[Angle].getValue() / 360.f);
        if (param == Width)
            return bounded((params[Width].getValue() - 5.f) / 90.f);
        return bounded(param == Gap ? (params[Gap].getValue() - .5f) / 4.5f : (params[Bars].getValue() - 1) / 63.f);
    }
    static float receiverNorm(float base, float depth, float voltage) {
        float v = base + depth * (std::clamp(voltage, -10.f, 10.f) * .1f);
        return v < 0 ? v + 1 : v > 1 ? v - 1 : v;
    }
    auto sensorMod(int param, int c) {
        auto r = sc::ui::evaluateCvModulation(sensorNorm(param), influenceOf(param + 1),
                                              volts(GapCV + (param - Gap) / 2, c), -10, 10, false);
        if (param == Angle) {
            float depth = influenceOf(AngleDepth);
            float base = sensorNorm(Angle);
            r.liveNorm = receiverNorm(base, depth, volts(AngleCV, c));
            if (std::abs(depth) >= .5f) {
                r.spanLow = 0;
                r.spanHigh = 1;
            } else if (base < std::abs(depth) || base + std::abs(depth) > 1) {
                r.spanLow = receiverNorm(base, std::abs(depth), -10);
                r.spanHigh = receiverNorm(base, std::abs(depth), 10);
            }
        }
        if (param == Bars)
            r.liveNorm = std::round(r.liveNorm * 63.f) / 63.f;
        return r;
    }
    void onBypass(const BypassEvent& e) override {
        CvBankModule::onBypass(e);
        external = 0;
        linked = false;
    }
    void onReset(const ResetEvent& e) override {
        CvBankModule::onReset(e);
        previousType.store(-1);
        channels = skip = 0;
        speed = angle = energy = beforeRPM = shownReceiver = 0.f;
        linked = false;
        external = state = viewed = 0;
        active = 1;
        shownDuty = .5f;
        shownBars = 8;
        double idle[Count]{};
        live.capture(Motor{}, idle, false, 0, 0);
        switched.capture(Motor{}, idle, false, 0, 0);
    }
    void process(const ProcessArgs& args) override {
        if (args.sampleRate != sampleRate) {
            sampleRate = args.sampleRate;
            rate = Rate(sampleRate);
        }
        int n = std::max({1, inputs[Key].getChannels(), inputs[Run].getChannels()});
        for (int c = channels; c < n; c++) {
            voices[c] = Voice{};
            voices[c].motor.seed = 1 + 7919 * c;
        }
        channels = n;
        unsigned mask = 0;
        for (int i = 0; i < Taps; i++) {
            outputs[i].setChannels(n);
            if (i < Rpm && outputs[i].isConnected())
                mask |= bit(i);
        }
        int division = turns(), multiplication = cycles();
        auto* neighbor = rightExpander.module;
        bool visual = false, wave = false;
        int packed = 0;
        if (neighbor && neighbor->model == gearModel && !neighbor->isBypassed()) {
            const auto& g = *static_cast<const GearMessage*>(rightExpander.consumerMessage);
            if (g.source == neighbor->id && g.frame == args.frame - 1) {
                visual = g.visual;
                wave = g.wave;
                division = g.turns;
                multiplication = g.cycles;
                packed = (multiplication << 8) | division;
            }
        }
        if (external.load(std::memory_order_relaxed) != packed) {
            external.store(packed, std::memory_order_relaxed);
            linked.store(packed != 0, std::memory_order_relaxed);
        }
        if (division != lastTurns || multiplication != lastCycles) {
            lastCycles = multiplication;
            lastTurns = division;
            gearRatio = double(multiplication) / division;
        }
        const int pickup = poles();
        auto type = design();
        auto op = operation();
        const bool scan = params[Scan].getValue() > .5f;
        const int view = std::min(n - 1, choice(params[Monitor].getValue(), 15));
        auto* frame = (visual || wave) ? static_cast<VisualFrame*>(neighbor->leftExpander.producerMessage) : nullptr;
        if (frame) {
            frame->source = id;
            frame->frame = args.frame;
            frame->voices = wave ? n : 0;
            neighbor->leftExpander.messageFlipRequested = true;
        }
        const bool gated = inputs[Run].isConnected();
        // Process the optical controls in the same four-voice batches as the motor CVs.
        constexpr int controls = Count + 4;
        double p[controls];
        float lanes[controls][16];
        int poly[controls], used = 0;
        // Match evaluateCvModulation's bipolar +/-10 V mapping. Rack clears
        // unused channels and the final vector never extends past lane 15.
        using V = simd::float_4;
        for (int i = 0; i < controls; i++) {
            const int port = i < Count ? i : GapCV + (i - Count);
            const int influence = i < Count ? Count + i : GapDepth + 2 * (i - Count);
            const float norm = i < Count ? base(i) : sensorNorm(Gap + 2 * (i - Count));
            p[i] = norm;
            if (!inputs[port].isConnected())
                continue;
            const float depth = influenceOf(influence);
            if (depth == 0)
                continue;
            if (inputs[port].isMonophonic() || n == 1) {
                p[i] =
                    port == AngleCV
                        ? receiverNorm(norm, depth, volts(port, 0))
                        : sc::ui::evaluateCvModulation(norm, depth, volts(port, 0), -10, 10, false).liveNorm;
                continue;
            }
            poly[used++] = i;
            for (int j = 0; j < n; j += 4) {
                V v = inputs[port].getVoltageSimd<V>(j);
                v = simd::ifelse(simd::fabs(v) <= V(std::numeric_limits<float>::max()), v, V(0.f));
                V normalized = simd::clamp(v, -10.f, 10.f) * .1f;
                V value = V(norm) + normalized * depth;
                if (port == AngleCV)
                    value = simd::ifelse(value < V(0.f), value + 1.f,
                                         simd::ifelse(value > V(1.f), value - 1.f, value));
                else
                    value = simd::clamp(value);
                value.store(lanes[i] + j);
            }
        }
        for (int c = 0; c < n; c++) {
            auto& v = voices[c];
            if (v.reset.process(volts(Reset, c)))
                v.motor.reset(1 + 7919 * c);
            v.run.process(volts(Run, c));
            v.reverse.process(volts(Reverse, c));
            // Dense patches can gather in fixed order without the index table.
            if (used == controls) {
                for (int i = 0; i < controls; ++i)
                    p[i] = lanes[i][c];
            } else
                for (int j = 0; j < used; j++) {
                    int i = poly[j];
                    p[i] = lanes[i][c];
                }
            double oct = volts(Key, c) + (p[Pitch] - .5) * 10 + (p[Fine] - .5) / 6;
            if (oct != v.octaves) {
                v.octaves = oct;
                v.hz = pitchHz(oct);
            }
            bool enabled = !gated || v.run.isHigh();
            auto& m = v.motor;
            if (m.lastBars && m.lastDesign != type) {
                v.beforeRPM = m.rps * 60;
                v.previousType = int(m.lastDesign);
                v.afterSwitch = std::max(1, int(.1 * sampleRate));
            }
            v.motor.tick(rate, v.reverse.isHigh() ? -v.hz : v.hz, enabled, p, pickup, mask, type, op,
                         .5f + 4.5f * float(p[Count]), 1 + int(.5f + 63.f * float(p[Count + 1])),
                         .05 + .9 * p[Count + 2], p[Count + 3] - .5, scan, gearRatio);
            if (wave)
                frame->phase[c] = m.gear;
            if (frame && c == view) {
                auto* cv = frame->cv;
                cv[0] = float(m.gear * 10);
                cv[1] = float(5 + .5 * m.out[Rpm]);
                cv[2] = float(m.out[Energy]);
                cv[3] = m.lastBars * (10.f / 64);
                cv[4] = float(m.lastDuty * 10);
                cv[5] = float((m.receiver + .5) * 10);
                cv[6] = float(p[Count] * 10);
                cv[7] = pickup * (10.f / 64);
            }
            bool capture = v.afterSwitch > 0 && --v.afterSwitch == 0;
            if (c == view && (capture || skip == 63)) {
                int reason = m.rps == 0 && scan && m.scanning                ? 11
                             : m.stall                                       ? (p[Torque] <= 0                                        ? 9
                                                                                : m.brakeForce > 0 && m.available > m.resistanceForce ? 10
                                                                                                                                      : 4)
                             : m.rps == 0                                    ? (enabled ? 0 : 8)
                             : !enabled && op != Operation::Servo            ? 3
                             : m.braking                                     ? 6
                             : m.limited                                     ? 5
                             : (mask & bit(Mix)) && std::abs(m.out[Mix]) > 7 ? 7
                             : m.rps < 0                                     ? 2
                                                                             : 1;
                live.capture(m, p, enabled, reason, c);
                state.store(reason, std::memory_order_relaxed);
                if (capture) {
                    beforeRPM.store(v.beforeRPM, std::memory_order_relaxed);
                    switched.capture(m, p, enabled, reason, c);
                    previousType.store(v.previousType);
                }
            }
            for (int i = 0; i < Taps; i++)
                outputs[i].setVoltage(v.motor.out[i], c);
        }
        if (++skip >= 64) {
            skip = 0;
            int c = view;
            const auto& m = voices[c].motor;
            shownReceiver.store(m.receiver, std::memory_order_relaxed);
            shownDuty.store(m.lastDuty, std::memory_order_relaxed);
            shownBars.store(m.lastBars, std::memory_order_relaxed);
            speed.store(m.rps, std::memory_order_relaxed);
            angle.store(m.gear * tau, std::memory_order_relaxed);
            energy.store(m.out[Energy], std::memory_order_relaxed);
            active.store(n, std::memory_order_relaxed);
            viewed.store(c, std::memory_order_relaxed);
        }
    }
};

void plot(NVGcontext* vg, Rotor* m) {
    float f = m ? m->speed.load() : 130.81f / 8;
    float a = m ? m->angle.load() : .42f;
    float e = m ? m->energy.load() : 4.f;
    auto accent = sc::displayAccent(m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
    auto ink = nvgRGB(230, 239, 238), dim = nvgRGB(153, 172, 174), grid = nvgRGB(51, 72, 76);
    auto text = [&](float y, std::string s, float size, NVGcolor col, float x = 57) {
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFontSize(vg, size);
        nvgFillColor(vg, col);
        nvgText(vg, x, y, s.c_str(), nullptr);
    };
    int bars = m ? m->shownBars.load() : 8;
    float duty = m ? m->shownDuty.load() : .5f;
    float receiver = m ? m->shownReceiver.load() : 0;
    text(14, string::f("%d BARS", bars), 9, dim, 89);
    text(28, string::f("%.1f%%", 100 * duty), 9, ink, 89);
    text(40, "IR", 8, dim, 89);
    text(63, m ? m->ratioLabel() : "/128", 8, dim, 89);
    text(51, string::f("%.1f deg", 360 * receiver), 9, accent, 89);
    nvgSave(vg);
    nvgTranslate(vg, 35, 36);
    nvgScale(vg, .65f, .65f);
    auto ring = [&](float r, NVGcolor color, float w) {
        nvgBeginPath(vg);
        nvgCircle(vg, 0, 0, r);
        nvgStrokeColor(vg, color);
        nvgStrokeWidth(vg, w);
        nvgStroke(vg);
    };
    ring(43, grid, 1);
    ring(32, grid, 2);
    ring(11, dim, 1);
    for (int i = 0; i < 32; i++) {
        nvgBeginPath(vg);
        nvgRect(vg, -1, -47, 2, i % 4 ? 3 : 6);
        nvgFillColor(vg, i % 4 ? grid : dim);
        nvgFill(vg);
        nvgRotate(vg, tau / 32);
    }
    nvgSave(vg);
    nvgRotate(vg, a);
    // Blend subpixel stripes toward their area coverage at the current zoom.
    float transform[6];
    nvgCurrentTransform(vg, transform);
    float pitch = tau * 23.f * std::hypot(transform[0], transform[1]) / bars;
    float detail = std::clamp(pitch * std::min(duty, 1 - duty), 0.f, 1.f);
    if (detail < 1)
        ring(23, nvgTransRGBAf(dim, duty * (1 - detail)), 16);
    float halfSpan = .5f * tau * duty / bars;
    for (int i = 0; i < bars; i++) {
        nvgBeginPath(vg);
        nvgArc(vg, 0, 0, 31, -tau * .25f - halfSpan, -tau * .25f + halfSpan, NVG_CW);
        nvgArc(vg, 0, 0, 15, -tau * .25f + halfSpan, -tau * .25f - halfSpan, NVG_CCW);
        nvgClosePath(vg);
        nvgFillColor(vg, nvgTransRGBAf(i ? dim : accent, detail));
        nvgFill(vg);
        nvgRotate(vg, tau / bars);
    }
    nvgBeginPath(vg);
    nvgCircle(vg, 0, -36, 3);
    nvgFillColor(vg, accent);
    nvgFill(vg);
    nvgRestore(vg);
    ring(5, accent, 2);
    nvgRotate(vg, receiver * tau);
    nvgBeginPath(vg);
    nvgMoveTo(vg, -6, -49);
    nvgLineTo(vg, 6, -49);
    nvgLineTo(vg, 0, -38);
    nvgClosePath(vg);
    nvgFillColor(vg, accent);
    nvgFill(vg);
    nvgRestore(vg);
    text(75, string::f("%.0f RPM", f * 60), 13, ink);
    text(89, string::f("M %.0f   O %.0f", std::abs(f) * (m ? m->poles() : 8), std::abs(f) * bars), 9, accent);
    text(102, states[m ? m->state.load() : 1], 10, dim);
    text(113, "ENERGY", 8, dim, 24);
    for (int i = 0; i < 16; i++) {
        nvgBeginPath(vg);
        nvgRect(vg, 46 + i * 4, 110, 3, 6);
        nvgFillColor(vg, i < e * 1.6f ? accent : grid);
        nvgFill(vg);
    }
}

// A single mechanical ratio drives every voice. Only Rack's double buffer
// crosses the DSP boundary. The display reads the selected motor's atomic speed.
struct Gearbox : sc::ui::CvBankModule {
    std::atomic<bool> linked{false};
    std::atomic<float> speed{0};
    VisualFrame visualFrames[2];
    void sendOutputs(const VisualFrame* data) {
        // Both jacks use the same shaft sample, including during reversals.
        for (int i = 1; i <= 2; ++i) {
            auto& wave = outputs[i];
            if (!wave.isConnected())
                continue;
            const int n = data ? data->voices : 0;
            wave.setChannels(std::max(1, n));
            if (!n) {
                wave.setVoltage(0.f);
                continue;
            }
            const double offset = i == 2 ? .25 : 0.;
            for (int c = 0; c < n; ++c)
                wave.setVoltage(5.f * sine(data->phase[c] + offset), c);
        }
        auto& out = outputs[0];
        if (!out.isConnected())
            return;
        out.setChannels(8);
        for (int i = 0; i < 8; ++i)
            out.setVoltage(data ? data->cv[i] : 0.f, i);
    }
    Gearbox() {
        config(4, 2, 3, 0);
        configOutput(2, "Geared cosine (±5 V per voice, +90° shaft angle)");
        configOutput(1, "Geared sine (±5 V per voice)");
        configOutput(0, "Display voice: phase, RPM, energy, bars, width, IR angle, gap, poles");
        leftExpander.producerMessage = &visualFrames[0];
        leftExpander.consumerMessage = &visualFrames[1];
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        for (int i = 0; i < 2; ++i) {
            std::string name = i ? "Output cycles" : "Motor turns";
            auto* q = configParam(i, 1, i ? 16 : 128, i ? 1 : 128, name);
            q->snapEnabled = true;
            q->randomizeEnabled = false;
            configParam(i + 2, -1, 1, 0, name + " influence", "%", 0, 100);
            configInput(i, name + " CV");
        }
    }
    static int span(int i) { return i ? 15 : 127; }
    float base(int i) {
        float v = params[i].getValue();
        return std::isfinite(v) ? (v - 1) / span(i) : (i ? 0.f : 1.f);
    }
    auto modulation(int i) {
        float v = inputs[i].getVoltage(), depth = params[i + 2].getValue();
        return sc::ui::evaluateCvModulation(base(i), std::isfinite(depth) ? depth : 0.f,
                                            std::isfinite(v) ? v : 0.f, -10, 10, false);
    }
    void processBypass(const ProcessArgs&) override {
        sendOutputs(nullptr);
        linked.store(false, std::memory_order_relaxed);
        speed.store(0, std::memory_order_relaxed);
    }
    int value(int i) { return 1 + choice(modulation(i).liveNorm * span(i), span(i)); }
    void process(const ProcessArgs& args) override {
        auto* left = leftExpander.module;
        if (!left || left->model != motorModel || left->isBypassed()) {
            sendOutputs(nullptr);
            linked.store(false, std::memory_order_relaxed);
            return;
        }
        auto& port = left->rightExpander;
        auto* msg = static_cast<GearMessage*>(port.producerMessage);
        bool visual = outputs[0].isConnected();
        bool wave = outputs[1].isConnected() || outputs[2].isConnected();
        *msg = {visual, id, args.frame, value(0), value(1), wave};
        if (visual || wave) {
            const auto* data = static_cast<const VisualFrame*>(leftExpander.consumerMessage);
            sendOutputs(data->source == left->id && data->frame == args.frame - 1 ? data : nullptr);
        }
        port.messageFlipRequested = true;
        linked.store(true, std::memory_order_relaxed);
        if (!(args.frame & 63))
            speed.store(static_cast<Rotor*>(left)->speed.load(std::memory_order_relaxed),
                        std::memory_order_relaxed);
    }
};

struct GearPanel : sc::ui::CvBankPanel {
    GearPanel(Gearbox* m) {
        using namespace sc::ui;
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/RotorGearbox.svg"),
                             asset::plugin(pluginInstance, "res/RotorGearbox-dark.svg")));
        addPanelScrews(*this, m);
        addDockLight(*this, m ? &m->linked : nullptr, true);
        auto* chrome = addPanelBrand(*this, pluginInstance, "gearbox", 20, 0, true, "SIGNAL CULT AUDIO");
        auto* d = new PassiveDisplay;
        d->box = {{12, 50}, {126, 140}};
        d->plot = [m](NVGcontext* vg, math::Vec) {
            bool link = m && m->linked.load() && !m->isBypassed();
            int a = m ? m->value(0) : 128, b = m ? m->value(1) : 1;
            float hz = link ? m->speed.load() * b / a : 0;
            auto accent = sc::displayAccent(m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
            auto dim = nvgRGB(153, 172, 174);
            auto text = [&](float y, std::string s, float size, NVGcolor col) {
                nvgFontFaceId(vg, APP->window->uiFont->handle);
                nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
                nvgFontSize(vg, size);
                nvgFillColor(vg, col);
                nvgText(vg, 63, y, s.c_str(), nullptr);
            };
            text(18, link ? "ROTOR LINKED" : "ROTOR LEFT", 10, link ? accent : dim);
            text(49, string::f("%d : %d", b, a), 25, accent);
            text(72, "CYCLES / TURNS", 9, dim);
            text(98, link ? string::f("%.3f Hz", hz) : "-- Hz", 16, nvgRGB(230, 239, 238));
            text(122, link ? string::f("%.1f / min", std::abs(hz) * 60) : "-- / min", 13, dim);

        };
        addChild(d);
        chrome->addChild(new SectionCard({12, 194}, {126, 44}, SectionCard::Kind::Output));
        constexpr const char* labels[] = {"SIN", "COS", "VIS"};
        constexpr int ports[] = {1, 2, 0};
        for (int i = 0; i < 3; ++i) {
            float x = 33.f + 42.f * i;
            chrome->addChild(new Caption({x - 20, 196}, {40, 12}, labels[i], 9, true));
            addOutput(createOutputCentered<OutputPort>({x, 222}, m, ports[i]));
        }
        chrome->addChild(new SectionCard({12, 242}, {126, 96}, SectionCard::Kind::Cv, 2));
        for (int i = 0; i < 2; ++i) {
            float y = 266 + i * 48;
            auto* port = createInputCentered<InputPort>({30, y}, m, i);
            addInput(port);
            chrome->addChild(new Caption({50, y - 6}, {50, 12}, i ? "CYCLES" : "TURNS", 9, false));
            auto pair = addCvKnobPair(
                *this, {120, y}, m, i, i + 2,
                [m, i] {
                    CvKnobVisualState s;
                    if (m) {
                        auto r = m->modulation(i);
                        s.baseNorm = m->base(i);
                        s.liveNorm = float(m->value(i) - 1) / Gearbox::span(i);
                        s.spanLow = r.spanLow;
                        s.spanHigh = r.spanHigh;
                        s.cvConnected = m->inputs[i].isConnected();
                    }
                    return s;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
            registerCvRow(port, 120, pair);
        }
    }
    void appendContextMenu(ui::Menu* menu) override {
        CvBankPanel::appendContextMenu(menu);
        sc::addAccentMenu(menu, static_cast<Gearbox*>(module));
    }
};

struct Panel : sc::ui::CvBankPanel {
    Panel(Rotor* m) {
        using namespace sc::ui;
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Rotor.svg"),
                             asset::plugin(pluginInstance, "res/Rotor-dark.svg")));
        addPanelScrews(*this, m);
        addDockLight(*this, m ? &m->linked : nullptr, false);
        auto* chrome = addPanelBrand(*this, pluginInstance, "rotor", 20, 0, true, "SIGNAL CULT AUDIO");
        using K = SectionCard::Kind;
        auto label = [&](float x, float y, const char* s, bool inv = false) {
            chrome->addChild(new Caption({x - 25, y - 6}, {50, 12}, s, 8.5, inv));
        };
        for (int j = 0; j < 2; j++) {
            float x = 12 + 120 * j;
            chrome->addChild(new SectionCard({x, 50}, {114, 256}, K::Cv, 8));
            chrome->addChild(new SectionCard({x, 308}, {114, 32}, K::Input));
        }
        for (int i = 0; i < Count; i++) {
            float x = 28 + 120 * (i / 7), y = rowY(i % 7, PanelGrid::Compact);
            auto* port = createInputCentered<InputPort>({x, y}, m, i);
            addInput(port);
            auto pair = addCvKnobPair(
                *this, {x + 82, y}, m, i, Count + i,
                [m, i] {
                    CvKnobVisualState s;
                    if (m) {
                        auto r = m->mod(i, m->viewed.load());
                        s.baseNorm = m->base(i);
                        s.liveNorm = r.liveNorm;
                        s.spanLow = r.spanLow;
                        s.spanHigh = r.spanHigh;
                        s.cvConnected = m->inputs[i].isConnected();
                    }
                    return s;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
            registerCvRow(port, x + 82, pair);
            label(x + 41, y, labels[i]);
        }
        chrome->addChild(new SectionCard({252, 276}, {114, 64}, K::Cv, 2));
        for (int param : {Gap, Bars, Width, Angle}) {
            int input = GapCV + (param - Gap) / 2;
            float x = param >= Width ? 268 : 28 + 60 * (param - Gap), y = param == Width   ? 292
                                                                          : param == Angle ? 324
                                                                                           : 290;
            auto* port = createInputCentered<InputPort>({x, y}, m, input);
            addInput(port);
            auto pair = addCvKnobPair(
                *this, {x + 82, y}, m, param, param + 1,
                [m, param, input] {
                    CvKnobVisualState s;
                    if (m) {
                        auto r = m->sensorMod(param, m->viewed.load());
                        s.baseNorm = m->sensorNorm(param);
                        s.liveNorm = r.liveNorm;
                        s.spanLow = r.spanLow;
                        s.spanHigh = r.spanHigh;
                        s.wrapsSpan = param == Angle && r.spanLow > r.spanHigh;
                        s.cvConnected = m->inputs[input].isConnected();
                    }
                    return s;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
            registerCvRow(port, x + 82, pair);
            label(x + 41, y,
                  param == Gap     ? "GAP"
                  : param == Bars  ? "BARS"
                  : param == Width ? "WIDTH"
                                   : "ANGLE");
        }
        for (int i = 0; i < 4; i++) {
            float x = 28 + 120 * (i / 2) + 56 * (i % 2), y = 324;
            addInput(createInputCentered<InputPort>({x, y}, m, Key + i));
            label(x + 28, y, jack[i]);
        }
        chrome->addChild(new SectionCard({372, 50}, {66, 128}, K::Output));
        chrome->addChild(new SectionCard({372, 180}, {66, 160}, K::Output));
        for (int i = 0; i < Taps; i++) {
            // Keep the tap IDs stable when arranging the two jack groups.
            int row = i >= Rpm ? i - Rpm : Taps - Rpm + i;
            float y = rowY(row, PanelGrid::Compact) + (i < Rpm ? 2 : 0);
            addOutput(createOutputCentered<OutputPort>({423, y}, m, i));
            label(391, y, taps[i], true);
        }
        auto* d = new PassiveDisplay;
        d->box = {{252, 50}, {114, 121}};
        d->plot = [m](NVGcontext* vg, math::Vec) { plot(vg, m); };
        addChild(d);
        int y = 176;
        for (int param : {MotorType, DriveMode, Poles, Monitor}) {
            auto* field = new PanelActionButton;
            field->box = {{252, float(y)}, {114, 21}};
            y += 25;
            field->chevron = {pluginInstance, "expand_more"};
            field->accent = [m] {
                return sc::panelAccent(m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
            };
            field->value = [m, param] {
                if (param == MotorType)
                    return std::string(profiles[m ? int(m->design()) : 0].name);
                if (param == DriveMode)
                    return std::string(modes[m ? int(m->operation()) : 0]);
                if (param == Poles)
                    return string::f("POLES   %d", m ? m->poles() : 8);
                return string::f("VOICE   %d / %d", m ? 1 + m->viewed.load() : 1, m ? m->active.load() : 1);
            };
            field->hint = [param] {
                if (param == MotorType)
                    return "Motor design and mechanical response";
                if (param == DriveMode)
                    return "Servo brakes, Free uses voltage, Coast lets the shaft run down";
                return param == Poles ? "Pickup periods per turn. Maximum speed 7500 RPM"
                                      : "Voice shown on the display and CV rings";
            };
            field->activate = [m, param] {
                if (!m)
                    return;
                auto* menu = createMenu();
                menu->addChild(createMenuLabel(m->getParamQuantity(param)->name));
                int count =
                    param == Monitor ? m->active.load() : int(m->getParamQuantity(param)->maxValue) + 1;
                for (int i = 0; i < count; i++) {
                    std::string label = param == MotorType   ? profiles[i].name
                                        : param == DriveMode ? modes[i]
                                        : param == Poles     ? string::f("%d   (%d Hz max)", 2 << i, 250 << i)
                                                             : string::f("Voice %d", i + 1);
                    menu->addChild(createCheckMenuItem(
                        label, "",
                        [id = m->id, param, i] {
                            auto* r = sc::findModule<Rotor>(id);
                            return r && (param == Monitor ? r->viewed.load()
                                                          : choice(r->params[param].getValue(), int(r->getParamQuantity(param)->maxValue))) == i;
                        },
                        [id = m->id, param, i] {
                            auto* r = sc::findModule<Rotor>(id);
                            if (!r)
                                return;
                            auto* q = r->getParamQuantity(param);
                            if (q->getValue() == i)
                                return;
                            auto* action = new history::ParamChange;
                            action->name = "set " + q->name;
                            action->moduleId = id;
                            action->paramId = param;
                            action->oldValue = q->getValue();
                            action->newValue = i;
                            q->setValue(float(i));
                            APP->history->push(action);
                        }));
                }
                if (param == Poles) {
                    menu->addChild(new ui::MenuSeparator);
                    addGearbox(menu, m);
                }
            };
            addChild(field);
        }
    }
    static void addGearbox(ui::Menu* menu, Rotor* m) {
        menu->addChild(createMenuLabel(m->external.load() ? "Local fallback (gearbox attached)" : "Gearbox (PHASE + INDEX)"));
        for (int param : {Turns, Cycles}) {
            const bool input = param == Turns;
            menu->addChild(createSubmenuItem(
                input ? "Motor turns" : "Output cycles", std::to_string(input ? m->turns() : m->cycles()),
                [id = m->id, param, input](ui::Menu* sub) {
                    auto* r = sc::findModule<Rotor>(id);
                    if (!r)
                        return;
                    const double scale = std::abs(r->speed.load()) *
                                         (input ? r->cycles() : 1. / r->turns());
                    auto item = [id, param, input, scale](ui::Menu* dest, int n) {
                        double hz = input ? scale / n : scale * n;
                        dest->addChild(createCheckMenuItem(
                            std::to_string(n), string::f("%.3f Hz", hz),
                            [id, param, n] {
                                auto* mod = sc::findModule<Rotor>(id);
                                return mod && (param == Turns ? mod->turns() : mod->cycles()) == n;
                            },
                            [id, param, n] {
                                auto* mod = sc::findModule<Rotor>(id);
                                if (!mod)
                                    return;
                                auto* q = mod->getParamQuantity(param);
                                if (q->getValue() == n)
                                    return;
                                auto* a = new history::ParamChange;
                                a->name = "set gearbox ratio";
                                a->moduleId = id;
                                a->paramId = param;
                                a->oldValue = q->getValue();
                                a->newValue = n;
                                q->setValue(float(n));
                                APP->history->push(a);
                            }));
                    };
                    sub->addChild(createMenuLabel("Rate at menu open"));
                    if (!input) {
                        for (int n = 1; n <= 16; ++n)
                            item(sub, n);
                        return;
                    }
                    for (int n : {1, 2, 4, 8, 16, 32, 64, 128})
                        item(sub, n);
                    sub->addChild(createMenuLabel("All motor turns"));
                    for (int first = 1; first <= 128; first += 16) {
                        sub->addChild(createSubmenuItem(string::f("%d - %d", first, first + 15), "",
                            [first, item](ui::Menu* group) {
                                for (int n = first; n < first + 16; ++n)
                                    item(group, n);
                            }));
                    }
                }));
        }
    }
    void appendContextMenu(ui::Menu* menu) override {
        CvBankPanel::appendContextMenu(menu);
        auto* m = static_cast<Rotor*>(module);
        sc::addAccentMenu(menu, m);
        if (!m)
            return;
        addGearbox(menu, m);
        menu->addChild(createCheckMenuItem(
            "Optical scan at rest", "",
            [id = m->id] {
                auto* r = sc::findModule<Rotor>(id);
                return r && r->params[Scan].getValue() > .5f;
            },
            [id = m->id] {
                auto* r = sc::findModule<Rotor>(id);
                if (!r)
                    return;
                auto* q = r->getParamQuantity(Scan);
                auto* a = new history::ParamChange;
                a->name = "toggle optical scan at rest";
                a->moduleId = id;
                a->paramId = Scan;
                a->oldValue = q->getValue();
                a->newValue = a->oldValue > .5f ? 0 : 1;
                q->setValue(a->newValue);
                APP->history->push(a);
            }));
        auto display = [menu](const Rotor::Readout& source) {
            Rotor::Readout::Snapshot d{};
            if (!source.read(d) && !source.read(d)) {
                menu->addChild(createMenuLabel("Diagnostics updating"));
                return;
            }
            auto label = [menu](std::string value) { menu->addChild(createMenuLabel(value)); };
            label(string::f("Voice %d   %s   %s   %.0f RPM", d.voice, profiles[d.model].name,
                            states[d.status], d.rpm));
            label(string::f("Drive %s   Torque %.2f%%   Load %.2f%%", d.run ? "on" : "off",
                            d.torque, d.load));
            label(string::f("Applied %.1f   Resistance %.1f   Brake %.1f", d.drive,
                            d.resistance, d.brake));
        };
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel("Motor diagnostics at menu open"));
        display(m->live);
        int prior = m->previousType.load();
        if (prior >= 0) {
            menu->addChild(createMenuLabel(string::f("100 ms after switching from %s at %.0f RPM",
                                                     profiles[prior].name, m->beforeRPM.load())));
            display(m->switched);
        }
    }
};
} // namespace rotor
void registerRotor(rack::Plugin* p) {
    p->addModel(rotor::motorModel = rack::createModel<rotor::Rotor, rotor::Panel>("Rotor"));
    p->addModel(rotor::gearModel = rack::createModel<rotor::Gearbox, rotor::GearPanel>("RotorGearbox"));
}
