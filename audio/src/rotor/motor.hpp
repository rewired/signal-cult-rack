#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Rack builds with GCC or Clang. Keep phase, motion and drive in
// registers instead of building a captured argument list for each sample.
#if defined(__GNUC__) || defined(__clang__)
#define SC_ROTOR_INLINE __attribute__((always_inline))
#else
#define SC_ROTOR_INLINE
#endif

namespace rotor {
constexpr double tau = 6.283185307179586;
constexpr double maxRps = 125.;
enum Control {
    Pitch,
    Fine,
    Torque,
    Inertia,
    Drag,
    Load,
    Brake,
    Servo,
    Wobble,
    Wear,
    Flux,
    Shape,
    Blend,
    Body,
    Count
};
enum Tap { Mag, Opt, Comm, Housing, Mix, Rpm, Phase, Energy, Index, Taps };
constexpr unsigned allAudio = (1u << Rpm) - 1;
constexpr int bit(int n) {
    return 1 << n;
}

// Construct at library load, never on a sample-rate or voice change.
inline const auto sineTable = [] {
    std::array<float, 4097> lut{};
    for (int i = 0; i < 4096; i++)
        lut[i] = float(std::sin(i * tau / 4096));
    return lut;
}();
inline float sine(double turns) {
    double x = turns * 4096.;
    double i = std::floor(x);
    int j = int(i) & 4095;
    return sineTable[j] + float(x - i) * (sineTable[j + 1] - sineTable[j]);
}
struct Mode {
    double a = 0, b = 0, g = 0;
    void tune(double dt, double hz, double decay) {
        double r = std::exp(-dt / decay);
        a = r * std::cos(tau * hz * dt);
        b = r * std::sin(tau * hz * dt);
        g = 1 - r;
    }
};
// Quadrature states retain physical amplitude when the sample rate changes.
struct Resonance {
    double x = 0, y = 0;
    double tick(const Mode& m, double u) {
        double next = m.a * x - m.b * y + m.g * u;
        y = m.b * x + m.a * y;
        x = next;
        return x;
    }
};
enum class Design { Flux, Brush, Step, Flywheel, Turbine, Dynamo };
enum class Operation { Servo, Free, Coast };
struct Profile {
    const char* name;
    double inertia, torque, friction, fan, air, shellHz, bearingHz;
    double second, third, fifth;
};
// Periods refer to magnetic pickup cycles. Fan and contact geometry is fixed
// to the mechanical shaft and does not change with the POLES selector.
constexpr Profile profiles[] = {
    {"FLUX", 1, 1, 1, 7, 1, 537, 2280, .48, .28, .13},
    {"BRUSH", .68, .94, 1.35, 5, .65, 790, 3680, .68, .38, .26},
    {"STEP", .85, 1.08, 1.45, 12, .32, 1160, 2900, .09, .63, .36},
    {"FLYWHEEL", 3.4, 1.10, .36, 3, .48, 245, 1090, .32, .11, .04},
    {"TURBINE", 1.3, 1.12, .65, 17, 1.55, 1440, 3900, .12, .19, .31},
    {"DYNAMO", 1.48, 1.15, 1.2, 6, .58, 382, 1780, .16, .52, .24},
};
constexpr int designCount = sizeof(profiles) / sizeof(Profile);
struct Rate {
    double dt = 0, dc = 0, noiseScale = 0, transition = 0, massSlew = 0;
    int pulseSamples = 0;
    Mode shell[designCount], bearing[designCount];
    explicit Rate(double fs = 48000) {
        if (!std::isfinite(fs) || fs < 1) fs = 48000;
        dt = 1 / fs;
        dc = -std::expm1(-tau * 7 * dt);
        noiseScale = std::sqrt(fs / 48000.);
        transition = dt / .003;
        massSlew = -std::expm1(-dt / .020);
        pulseSamples = std::max(1, int(fs * .001 + .5));
        for (int i = 0; i < designCount; i++) {
            shell[i].tune(dt, profiles[i].shellHz, .012);
            bearing[i].tune(dt, profiles[i].bearingHz, .004);
        }
    }
};
inline double knee(double x, double start, double width) {
    double d = std::abs(x) - start;
    return d <= 0 ? x : std::copysign(start + d * width / (width + d), x);
}
// Two live renderers per changing source. Finish a ramp before accepting
// the latest request, so even sample-rate automation cannot hold a DC sample.
struct Change {
    int current = -1, previous = -1;
    double left = 0;
    bool select(int requested, bool audible, double step) {
        if (!audible || current < 0) {
            current = requested;
            left = 0;
            return false;
        }
        if (left == 0 && current == requested)
            return false;
        left = std::max(0., left - step);
        if (left > 0 || current == requested)
            return false;
        previous = current;
        current = requested;
        left = 1;
        return true;
    }
};
struct Casing {
    Resonance shell, bearing;
    double dc = 0, wind = 0, impact = 0;
};
struct Disc {
    double gap = -1, width = -1;
    int count = 0;
    double weights[8]{}, even[5]{}, odd[4]{};
    // Cache the spatial filter and Fourier coefficients. Neither depends
    // on speed or receiver angle. Moving the sensor changes phase only.
    void prepare(int bars, double gapMm, double duty) {
        if (count == bars && gap == gapMm && width == duty)
            return;
        count = bars;
        gap = gapMm;
        width = duty;
        double spread = gapMm * bars / 160.;
        double c = 1 / (1 + spread * spread), c2 = c * c, ratio = c * c2;
        double gain = c / (1 + .012 * gapMm * gapMm);
        double weight = sine(.5 * duty), old = 0, twiceCos = 2 * sine(.5 * duty + .25);
        for (int i = 1; i <= 8; i++) {
            weights[i - 1] = gain * weight / i;
            gain *= ratio;
            ratio *= c2;
            double next = twiceCos * weight - old;
            old = weight;
            weight = next;
        }
        // Expand T2..T8 once for the common case below the taper band.
        // Separate even/odd Horner chains keep both execution lanes busy.
        const auto& w = weights;
        even[0] = -w[1] + w[3] - w[5] + w[7];
        even[1] = 2 * w[1] - 8 * w[3] + 18 * w[5] - 32 * w[7];
        even[2] = 8 * w[3] - 48 * w[5] + 160 * w[7];
        even[3] = 32 * w[5] - 256 * w[7];
        even[4] = 128 * w[7];
        odd[0] = -3 * w[2] + 5 * w[4] - 7 * w[6];
        odd[1] = 4 * w[2] - 20 * w[4] + 56 * w[6];
        odd[2] = 16 * w[4] - 112 * w[6];
        odd[3] = 64 * w[6];
    }
    double render(double relative, double delta, double travel, double shape, double widthChange) const {
        // Unwrap mechanical movement before multiplying by stripe count.
        // Exact full stripe jumps reproduce the same sampled pattern.
        double shift = travel * count;
        if (std::abs(shift) >= 1 && shift == std::round(shift))
            shift = 0;
        double bandwidth = std::abs(delta * count - shift) + .5 * widthChange;
        if (bandwidth >= .48)
            return 0;
        double wave = sine(relative * count), prev = 1, twiceWave = 2 * wave;
        if (bandwidth <= (.48 - 1. / 16) / 8) {
            if (shape == 0)
                return weights[0] * wave;
            double x = wave * wave;
            double a = even[0] + x * (even[1] + x * (even[2] + x * (even[3] + x * even[4])));
            double b = odd[0] + x * (odd[1] + x * (odd[2] + x * odd[3]));
            return weights[0] * wave + shape * (a + wave * b);
        }
        double fundamental = weights[0] * wave * std::min(1., (.48 - bandwidth) * 16.);
        if (shape == 0)
            return fundamental;
        double sum = 0;
        for (int i = 2; i <= 8 && bandwidth * i < .48; i++) {
            double next = twiceWave * wave - prev;
            prev = wave;
            wave = next;
            sum += weights[i - 1] * wave * std::min(1., (.48 - bandwidth * i) * 16.);
        }
        return fundamental + shape * sum;
    }
};
struct Motor {
    double rps = 0, shaft = 0, gear = 0, mass = 0;
    double out[Taps]{}, from[Rpm]{}, fade = 0;
    int pulse = 0, lastBars = 0;
    double lastDuty = .5, receiver = 0;
    Change magnetic, optical, casing;
    Disc disc[2];
    int activeDisc = 0;
    Casing bodyState, oldBody;
    Design lastDesign = Design::Flux;
    bool armed = false, impactArmed = false, limited = false, stall = false;
    bool braking = false, scanning = false;
    double available = 0, resistanceForce = 0, brakeForce = 0;
    uint32_t seed = 1;
    double mixOffset = 0, tail = 0;
    unsigned previousMask = 0;
    void clearBody() {
        bodyState = {};
        oldBody = {};
        tail = 0;
    }
    void reset(uint32_t initialSeed) {
        double old[Rpm];
        for (int i = 0; i < Rpm; i++)
            old[i] = out[i];
        *this = Motor{};
        seed = initialSeed ? initialSeed : 1;
        for (int i = 0; i < Rpm; i++)
            from[i] = old[i];
        fade = 1;
    }
    // A marker must be left by at least half a turn before another event.
    // In particular, traveling backwards from zero is not an index hit.
    static bool advance(double& pos, double inc, bool& ready) {
        double old = pos;
        pos += inc;
        if (pos >= 1 || pos < 0) {
            pos -= std::floor(pos);
            if (pos >= 1) pos = 0;
            bool hit = ready;
            ready = false;
            return hit;
        }
        if ((old < .5) != (pos < .5))
            ready = true;
        return false;
    }
    void tick(const Rate& rate, double target, bool run, const double* p, int poles = 8,
              unsigned mask = allAudio, Design design = Design::Flux, Operation op = Operation::Servo,
              double gapMm = 2., int bars = 8, double duty = .5, double receiverTurns = 0,
              bool scanStopped = false, double gearRatio = 1. / 128) {
        const int model = static_cast<int>(design);
        const auto& spec = profiles[model];
        const double dt = rate.dt;
        // A model swap replaces the inertia reference, not the shaft.
        // Manual INERTIA changes still add stationary mass below.
        if (design != lastDesign) {
            mass *= spec.inertia / profiles[int(lastDesign)].inertia;
            lastDesign = design;
        }
        double travel = lastBars ? receiverTurns - receiver : 0.;
        if (travel > .5)
            travel -= 1;
        if (travel < -.5)
            travel += 1;
        receiver = receiverTurns;
        double widthChange = lastBars ? std::abs(duty - lastDuty) : 0.;
        lastDuty = std::clamp(duty, .05, .95);
        lastBars = bars;
        const double oldSpeed = std::abs(rps);
        const double requested = target / poles;
        limited = run && std::abs(requested) > maxRps;
        const double goal = std::clamp(requested, -maxRps, maxRps);
        const double nextMass = spec.inertia * (.006 + .48 * p[Inertia] * p[Inertia]);
        // Add stationary mass inelastically. Detached mass takes its momentum with it.
        if (!mass || !rps)
            mass = nextMass;
        else if (mass != nextMass) {
            double old = mass;
            mass += rate.massSlew * (nextMass - mass);
            if (mass > old)
                rps *= old / mass;
        }
        const double imbalance = sine(shaft);
        const double fraction = std::abs(rps) / maxRps;
        const double electricalLoad = design == Design::Dynamo ? p[Load] * fraction : 0.;
        const double losses = design == Design::Turbine ? 85 * fraction * fraction : 160 * electricalLoad;
        const double resistance = spec.friction * (1 + 42.5 * p[Drag]) + 325 * p[Load] + losses;
        // A disabled servo actively brakes. FREE and COAST disconnect the drive.
        const double stop = (!run && op == Operation::Servo) ? (2 + 36 * p[Servo]) * std::abs(rps) : 0.;
        const double drag = resistance + 812.5 * p[Brake] + std::min(550., stop);
        const double force = 700 * spec.torque * p[Torque] * (1 - .18 * fraction);
        const double command = goal * (1 + .035 * p[Wobble] * imbalance);
        double drive = 0, detent = 0;
        if (design == Design::Step)
            detent = sine(24 * shaft);
        if (run) {
            if (op == Operation::Free) {
                // Voltage minus back EMF, without pitch feedback or load compensation.
                drive = force * std::clamp(command / maxRps - rps / maxRps, -1., 1.);
            } else {
                double control = (2 + 36 * p[Servo]) * (command - rps);
                drive = std::clamp(control + std::copysign(resistance, goal), -force, force);
            }
            if (design == Design::Step) {
                // Periodic reluctance torque vanishes at rest to avoid self-start.
                drive -= detent * std::min({force * .08, 14., std::abs(rps) * .85});
            }
            if (design == Design::Brush)
                drive *= 1 + .065 * sine(10 * shaft);
        }
        const double h = dt / mass;
        available = std::abs(drive);
        resistanceForce = resistance;
        brakeForce = drag - resistance;
        double freeSpeed = rps + h * drive;
        rps = std::copysign(std::clamp(std::abs(freeSpeed) - h * drag, 0., maxRps), freeSpeed);
        braking = std::abs(rps) < oldSpeed && (brakeForce > 0 || drive * rps < 0);
        stall = run && rps == 0 && goal != 0;
        double inc = rps * dt;
        bool strike = advance(shaft, inc, impactArmed);
        // Change velocity only. Shifting never moves a resting gear or retriggers INDEX.
        if (advance(gear, inc * gearRatio, armed))
            pulse = rate.pulseSamples;
        // Re-arming at half a cycle guarantees a low interval, including
        // acceleration or shifting up while a 1 ms pulse is still high.
        else if (armed)
            pulse = 0;
        out[Index] = pulse ? 10 : 0;
        if (pulse)
            --pulse;
        out[Rpm] = rps * .08;
        out[Phase] = gear * 10 - 5;
        double e = mass * rps * rps;
        out[Energy] = 10 * e / (e + 62.5);
        const unsigned prior = previousMask;
        previousMask = mask;
        scanning = scanStopped && travel != 0;
        if (!mask) {
            if (prior) {
                clearBody();
                mixOffset = 0;
                std::fill_n(out, Rpm, 0.);
            }
            fade = 0;
            return;
        }
        const bool mix = mask & bit(Mix);
        const bool needBody = (mask & bit(Housing)) || (mix && p[Body] > 0);
        const double speed = std::abs(rps);
        if (!needBody && tail)
            clearBody();
        const double motion = std::min(1., speed / 2.25);
        const double opticalMotion =
            scanStopped ? std::min(1., std::max(speed, std::abs(travel) / dt) / 2.25) : motion;
        if (!speed && !opticalMotion && !tail && !fade) {
            mixOffset = 0;
            previousMask = 0;
            std::fill_n(out, Rpm, 0.);
            return;
        }
        const unsigned magMask = bit(Mag) | bit(Comm) | bit(Mix);
        const unsigned optMask = bit(Opt) | bit(Mix);
        if (mask & magMask)
            magnetic.select(model * 128 + poles, (prior & magMask) != 0, rate.transition);
        if ((mask & optMask) && optical.select(bars, (prior & optMask) != 0, rate.transition))
            activeDisc ^= 1;
        if (needBody && casing.select(model, tail > 0, rate.transition)) {
            oldBody = bodyState;
            bodyState = {};
        }
        const bool needComm = mask & bit(Comm);
        auto pickupAt = [&](int key) {
            const auto kind = Design(key / 128);
            const auto& profile = profiles[int(kind)];
            const double electrical = kind == Design::Dynamo ? p[Load] * fraction : 0.;
            const double frequency = speed * (key % 128) * dt;
            const double pickup = shaft * (key % 128);
            double harmonics[9]{};
            double comm = 0;
            // sin((m+n)x) = 2 cos(mx) sin(nx) - sin((n-m)x).
            // A balanced recurrence avoids a chain through all eight harmonics.
            const double a = sine(pickup);
            harmonics[1] = a;
            if (needComm || p[Flux] || electrical) {
                double c = 2 * sine(pickup + .25);
                double d = c * c - 2;
                harmonics[2] = c * a;
                harmonics[3] = (d + 1) * a;
                harmonics[5] = d * harmonics[3] - a;
                if (needComm) {
                    double e = d * d - 2;
                    harmonics[4] = d * harmonics[2];
                    harmonics[6] = (e + 1) * harmonics[2];
                    harmonics[7] = e * harmonics[3] + a;
                    harmonics[8] = e * harmonics[4];
                }
                if (frequency * 8 > .48 - 1. / 16) {
                    for (int i = 1; i <= (needComm ? 8 : 5); ++i)
                        harmonics[i] *= std::clamp((.48 - frequency * i) * 16., 0., 1.);
                }
                if (needComm)
                    for (int i = 1; i <= 8; ++i)
                        comm += harmonics[i] * (9 - i) / 24.;
            } else
                harmonics[1] *= std::clamp((.48 - frequency) * 16., 0., 1.);
            double mag =
                harmonics[1] + p[Flux] * (profile.second * harmonics[2] + profile.third * harmonics[3] +
                                          profile.fifth * harmonics[5]);
            // Shape only harmonics already tapered below Nyquist.
            switch (kind) {
            case Design::Brush:
                comm = .72 * comm + .24 * harmonics[4] + .16 * harmonics[7];
                break;
            case Design::Step:
                comm = .5 * harmonics[1] + .45 * harmonics[3] + .36 * harmonics[5] + .22 * harmonics[7];
                break;
            case Design::Flywheel:
                comm = .6 * harmonics[1] + .18 * harmonics[2];
                break;
            case Design::Turbine:
                comm = .5 * comm + .35 * harmonics[6];
                break;
            case Design::Dynamo:
                mag += electrical * (.42 * harmonics[3] - .24 * harmonics[1]);
                comm = (.55 + .45 * electrical) * comm + .23 * harmonics[3];
                break;
            default:
                break;
            }
            return std::array<double, 2>{4 * motion * mag, 5 * motion * comm};
        };
        out[Mag] = out[Comm] = out[Opt] = 0;
        if (mask & magMask) {
            auto v = pickupAt(magnetic.current);
            if (magnetic.left > 0) {
                auto old = pickupAt(magnetic.previous);
                for (int i = 0; i < 2; ++i)
                    v[i] += magnetic.left * (old[i] - v[i]);
            }
            out[Mag] = v[0];
            out[Comm] = v[1];
        }
        if (opticalMotion && (mask & optMask)) {
            double relative = shaft - receiver;
            if (relative < 0)
                relative += 1.;
            auto read = [&](int index, int count) SC_ROTOR_INLINE {
                auto& d = disc[index];
                d.prepare(count, gapMm, lastDuty);
                return d.render(relative, inc, travel, p[Shape], widthChange);
            };
            double opt = read(activeDisc, optical.current);
            if (optical.left > 0)
                opt += optical.left * (read(1 - activeDisc, optical.previous) - opt);
            out[Opt] = 4 * opticalMotion * opt;
        }
        out[Housing] = 0;
        if (needBody) {
            if (speed)
                tail = .38;
            else if ((tail -= dt) <= 0)
                clearBody();
            const double air = std::sqrt(speed / (speed + 43.75));
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            const double noise = (double(seed) / 2147483648. - 1.) * rate.noiseScale;
            const double k = dt * (800 + 12000 * air);
            auto sound = [&](Casing& state, int index) SC_ROTOR_INLINE {
                auto& [shell, bearing, dc, wind, impact] = state;
                auto design = Design(index);
                auto& spec = profiles[index];
                double electricalLoad = design == Design::Dynamo ? p[Load] * fraction : 0;
                wind += k / (1 + .5 * k) * (noise - wind);
                if (strike)
                    impact = 1;
                // Smooth bipolar bearing impact with zero continuous-time area.
                double hit = impact * (1 - impact) * (2 * impact - 1) * 10;
                impact = std::max(0., impact - dt * 550.);
                const double fan = sine(spec.fan * shaft);
                const double blade = 2 * fan * sine(spec.fan * shaft + .25);
                const double wear = p[Wear];
                double mechanism = 0;
                if (design == Design::Brush) {
                    double contact = .5 + .5 * sine(10 * shaft);
                    mechanism = contact * contact * (.38 * noise + .32 * sine(30 * shaft));
                } else if (design == Design::Step) {
                    mechanism = .65 * sine(24 * shaft) + .32 * sine(48 * shaft);
                } else if (design == Design::Turbine) {
                    mechanism = air * air * (.7 * wind + .25 * blade);
                } else if (design == Design::Dynamo) {
                    mechanism = (.13 + .55 * electricalLoad) * sine(12 * shaft);
                } else if (design == Design::Flywheel) {
                    mechanism = .23 * sine(2 * shaft);
                }
                double excitation = motion * (spec.air * wind * (.12 + .55 * air) + mechanism +
                                              wear * (noise * .36 + hit * .85) +
                                              sine(8 * shaft) * (.025 + .05 * std::abs(drive) / 700));
                double body = 4.2 * shell.tick(rate.shell[index], excitation) +
                              2.4 * bearing.tick(rate.bearing[index], excitation) +
                              motion * (.38 * mechanism + spec.air * air * (.24 * fan + .12 * blade) +
                                        (.08 + .32 * p[Wobble]) * imbalance + .14 * wear * wind);
                double raw = knee(5 * body, 3, 2);
                dc += rate.dc * (raw - dc);
                return raw - dc;
            };
            double value = sound(bodyState, casing.current);
            if (casing.left > 0)
                value += casing.left * (sound(oldBody, casing.previous) - value);
            out[Housing] = value;
        }
        if (mix) {
            double dry = out[Mag] + p[Blend] * (out[Opt] - out[Mag]);
            // Block only the asymmetric residual of the soft limiter. The dry
            // waveform stays unfiltered, including slow optical signals.
            double input = dry + .8 * p[Body] * out[Housing];
            double mixed = knee(input, 7, 2.5);
            mixOffset += rate.dc * (mixed - input - mixOffset);
            if (std::abs(mixOffset) < 1.e-18)
                mixOffset = 0;
            out[Mix] = std::clamp(mixed - mixOffset, -9.9, 9.9);
        } else {
            mixOffset = 0;
            out[Mix] = 0;
        }
        if (fade > 0) {
            for (int i = 0; i < Rpm; i++)
                out[i] += fade * (from[i] - out[i]);
            fade = std::max(0., fade - rate.transition);
        }
    }
};
} // namespace rotor
#undef SC_ROTOR_INLINE
