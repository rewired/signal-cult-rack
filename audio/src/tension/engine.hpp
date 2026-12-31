#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace tension {
// Mono input, stereo wet output. Julian Parker (2011), sections 2, 3.1
// https://doi.org/10.1155/2011/646134 . Full rate, custom tank and decay.
struct Delay {
    std::vector<float> z;
    int i = 0;
    float tick(float x, int length) {
        float y = z[i];
        z[i] = x;
        if (++i == length)
            i = 0;
        return y;
    }
};

template <int M> struct Cascade {
    std::vector<std::array<float, M>> z;
    int i = 0;
    auto& next() {
        auto& row = z[i];
        if (++i == int(z.size()))
            i = 0;
        return row;
    }
    // Interleave three independent dependency chains even when their
    // delay lengths differ. Never gather across samples of the same chain.
    static void run(Cascade& a, Cascade& b, Cascade& c, float* x,
                    float ca, float cb, float cc, int stages = M) {
        auto& u = a.next();
        auto& v = b.next();
        auto& w = c.next();
        for (int j = 0; j < stages; ++j) {
            float l = u[j] + ca * x[0];
            float m = v[j] + cb * x[1];
            float r = w[j] + cc * x[2];
            u[j] = x[0] - ca * l;
            v[j] = x[1] - cb * m;
            w[j] = x[2] - cc * r;
            x[0] = l;
            x[1] = m;
            x[2] = r;
        }
        if (stages < M) {
            // Discard the unused part of each row as it passes in Eco.
            std::fill(u.begin() + stages, u.end(), 0.f);
            std::fill(v.begin() + stages, v.end(), 0.f);
            std::fill(w.begin() + stages, w.end(), 0.f);
        }
    }
};

// Four contiguous lanes let GCC/Clang vectorize across the independent
// springs on x86 and ARM. The last lane is silent. No ISA-specific ABI.
// Keep the dispersion order fixed across rates to bound the per-sample cost.
struct Wide {
    using Frame = std::array<float, 4>;
    alignas(16) Frame state[200]{};
    Frame tick(Frame x) {
        for (auto& s : state) {
            for (int j = 0; j < 4; ++j) {
                const float y = s[j] + (-.62f) * x[j];
                s[j] = x[j] - (-.62f) * y;
                x[j] = y;
            }
        }
        return x;
    }
};

struct Biquad {
    double b = 0, b1 = 0, a1 = 0, a2 = 0, s = 0, t = 0;
    void setup(double rate, double hz, double q, bool high = false) {
        double w = 6.283185307179586 * hz / rate, c = cos(w), alpha = sin(w) / (2 * q);
        b = (1 + (high ? c : -c)) / (2 * (1 + alpha));
        b1 = (high ? -2 : 2) * b;
        a1 = -2 * c / (1 + alpha);
        a2 = (1 - alpha) / (1 + alpha);
    }
    double tick(double x) {
        double y = b * x + s;
        s = b1 * x - a1 * y + t;
        t = b * x - a2 * y;
        return y;
    }
};

// Fourth-order Butterworth, twice in series for each LR8 crossover arm.
struct Butter {
    Biquad p, q;
    void setup(double rate, double f, bool hp = false) {
        p.setup(rate, f, .5411961, hp);
        q.setup(rate, f, 1.306563, hp);
    }
    double tick(double x) { return q.tick(p.tick(x)); }
};

// Native-rate version of the Dub tank. Keep the extra chirps on a separate
// return so changing Drip never changes the main loop gain or stored energy.
struct Spring {
    Delay travel, bypass, fast, bounce;
    Cascade<50> chirp;
    Cascade<112> splash;
    float wideInput = 0, delayed = 0;
    Biquad bite;
    Butter lp[2], hp[2], limit[2], cut[2];
    int k, length, align, early, quick;
    float a, low = 0, high = 0, air = 0, airCoeff = 0, drip = 0, loss, feedback, fastGain, earlyGain;

    void setup(float rate, int stretch, int samples, float coeff) {
        a = coeff;
        k = std::max(2, int(std::round(stretch * rate / 48000)));
        length = int(std::round(samples * rate / 48000));
        early = length / 2 + int(rate * .00273f);
        quick = length / 2 + int(rate * .00035f);
        align = int(std::round(100 * k * (1 - a) / (1 + a)));
        // Allocate only at initialization or a host rate change.
        travel.z.resize(length);
        bypass.z.resize(align);
        fast.z.resize(quick);
        bounce.z.resize(early);
        chirp.z.resize(2 * k);
        splash.z.resize(k);
        double fc = rate / (2 * k);
        bite.setup(rate, fc * .37, .85, true);
        for (int i = 0; i < 2; ++i) {
            lp[i].setup(rate, fc / 2);
            hp[i].setup(rate, fc / 2, true);
            limit[i].setup(rate, fc * .97);
            cut[i].setup(rate, fc * .98);
        }
        airCoeff = 1.f - std::pow(.33f, 48000.f / rate);
        loss = 1.f - std::exp(-75000.f / rate);
    }
    void decay(float logGainPerSample) {
        // Nominal low-frequency RT60. Dispersive paths have longer group delays.
        feedback = std::exp(logGainPerSample * (length + align));
        fastGain = std::min(.90f, std::exp(logGainPerSample * (quick + 200)));
        earlyGain = std::min(.78f, std::exp(logGainPerSample * (early + 20 * k)));
    }
    void begin(float input, float rattle, float& hi, float& hit) {
        const float x = input + rattle;
        float v = travel.tick(x - feedback * low, length);
        float lo = float(lp[1].tick(lp[0].tick(v)));
        hi = float(hp[1].tick(hp[0].tick(v)));
        delayed = bypass.tick(lo, align);
        wideInput = fast.tick(x - fastGain * high, quick);
        // The tank gets the full mechanical drive, the early chirp only a fraction.
        float attack = std::tanh(3.8f * float(bite.tick(input + .12f * rattle)));
        hit = bounce.tick(attack - earlyGain * drip, early);
    }
    float finish(float hi, float hit, float amount, float sample) {
        float y = float(limit[1].tick(limit[0].tick(delayed + hi)));
        low += loss * (y - low);
        drip = float(cut[1].tick(cut[0].tick(hit)));
        high = sample;
        air += airCoeff * (high - air);
        return y + .25f * air + 1.35f * amount * drip;
    }
};

inline float seconds(float value) { return .3f + 11.7f * std::clamp(value, 0.f, 1.f); }

// One resonant mode per spring. Rotation preserves energy when retuning a
// ringing mode. Its frequency is independent of the dispersive echo delay.
struct Mode {
    double real = 0, imag = 0, cosine = 1, sine = 0;
    float last = -100.f;

    float tick(float volts, float rate, double damping, float force) {
        volts = std::isfinite(volts) ? std::clamp(volts, -4.f, 4.f) : 0.f;
        if (volts != last) {
            last = volts;
            const double hz = std::min(.45 * rate, 261.6255653005986 * std::exp2(double(volts)));
            const double angle = 6.283185307179586 * hz / rate;
            cosine = std::cos(angle);
            sine = std::sin(angle);
        }
        const double x = damping * (cosine * real - sine * imag) + force;
        imag = damping * (sine * real + cosine * imag);
        real = x;
        const double power = real * real + imag * imag;
        if (power > 4.) {
            const double scale = 2. / std::sqrt(power);
            real *= scale;
            imag *= scale;
        }
        return float(imag);
    }
};

// Render the individual pickup signals in slow motion. Count actual cycles
// instead of sampling audio at the screen refresh rate (which would alias).
struct Motion {
    float level = 0, phase = 0, elapsed = 0;
    bool positive = false;

    void tick(float sample, float dt) {
        level = std::max(std::abs(sample), level * (1.f - 18.f * dt));
        if (level < 1e-5f) {
            level = phase = elapsed = 0.f;
            positive = false;
            return;
        }
        elapsed = std::min(.15f, elapsed + dt);
        // Hysteresis rejects tiny crossings in a noisy tail.
        if (sample < -.06f * level)
            positive = false;
        if (!positive && sample > .06f * level) {
            positive = true;
            const float cycles = std::min(7.f * elapsed, .18f * std::sqrt(elapsed));
            phase += cycles;
            if (phase >= 1.f)
                phase -= 1.f;
            elapsed = 0.f;
        }
    }

    unsigned snapshot() const {
        const float strength = level / (.22f + level);
        return (unsigned(65535.f * strength) << 16) | unsigned(65535.f * phase);
    }
};

// One rising edge per quarter note. Use integer sample counts so the
// intervals do not drift. Re-anchor the subdivisions on every new edge.
struct BeatClock {
    int elapsed = 0, period = 0, subdivision = 0, index = -1;
    bool seen = false;
    static constexpr float beats[] = {.5f, 1, 1.5f, 2, 3, 4, 6, 8, 12, 16};

    bool tick(bool edge, float rate) {
        if (seen && ++elapsed > (period ? 2 * period : int(2 * rate)))
            *this = {};
        if (edge && (!seen || elapsed >= int(rate * .2f))) {
            if (seen && elapsed <= int(2 * rate)) {
                if (!period || std::abs(period - elapsed) > period / 20)
                    period = elapsed;
                else
                    period += int(std::round(.25f * (elapsed - period)));
            } else
                period = 0;
            seen = true;
            elapsed = 0;
            subdivision = 1;
            return period > 0;
        }
        if (period && subdivision < 4 && elapsed * 4 >= subdivision * period) {
            ++subdivision;
            return true;
        }
        return false;
    }

    float decay(float knob, float rate) {
        knob = std::isfinite(knob) ? std::clamp(knob, 0.f, 1.f) : 0.f;
        if (!period) {
            index = -1;
            return seconds(knob);
        }
        // Hysteresis stops a noisy CV chattering between two divisions.
        const float bin = knob * 9.f;
        if (index < 0 || std::abs(bin - index) > .54f)
            index = int(std::round(bin));
        return beats[index] * period / rate;
    }
};

// Three transverse degrees of freedom in the moving tank. Coordinates
// are normalized to the contact distance. No UI timer drives the audio.
struct Suspension {
    float x[3]{}, v[3]{}, click[3]{}, contact[2]{};
    float scrape[3]{};
    float energy = 0, next = 0, drive = 0;
    unsigned seed = 41;
    bool held = false;
    float remaining = 0;
    float random() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) / 16777216.f;
    }
    float envelope = 0;
    int direction = 1;

    // Couple rising input energy into adjacent transverse modes with
    // opposite polarity. Never feed the collision noise back into this detector.
    void excite(float input, bool ping, float dt) {
        const float peak = std::min(1.6f, std::abs(input));
        const float rise = std::max(0.f, peak - envelope);
        envelope = std::max(peak, envelope * (1.f - 5.f * dt));
        if (envelope < .00001f)
            envelope = 0;
        if (ping)
            direction = -direction;
        const float kick = 17.f * (rise + (ping ? 1.42f : 0.f));
        if (kick > 0) {
            remaining = 5.f;
            for (int i = 0; i < 3; ++i)
                v[i] = std::clamp(v[i] + kick * direction * (i == 1 ? -1.f : 1.f), -80.f, 80.f);
        }
    }

    void tick(float strength, bool collide, float dt, bool synced = false, bool pulse = false) {
        if (strength > 0)
            remaining = 5.f;
        else if (remaining <= 0)
            return;
        else if ((remaining -= dt) <= 0) {
            const unsigned state = seed;
            *this = Suspension{};
            seed = state;
            return;
        }
        const bool start = strength > 0 && !held;
        if (start)
            next = 0;
        held = strength > 0;
        energy = std::max(strength, energy - 3.6f * dt);
        drive = 0;
        if (energy > 0 && (synced ? (start || pulse) : (next -= dt) <= 0)) {
            next = .028f + .055f * random();
            const float polarity = random() < .5f ? -1.f : 1.f;
            drive = polarity * (.45f + .55f * random()) * energy;
            for (int i = 0; i < 3; ++i) {
                v[i] += drive * (23.f + 18.f * random());
                scrape[i] += std::abs(drive) * (.22f + .28f * random());
            }
        }
        for (int i = 0; i < 3; ++i) {
            const float w = 22.f + 10.f * i;
            v[i] -= dt * (w * w * x[i] + 8.f * v[i]);
            x[i] += dt * v[i];
            const float stop = std::clamp(x[i], i == 0 ? -.48f : -.85f, i == 2 ? .48f : .85f);
            if (stop != x[i]) {
                x[i] = stop;
                v[i] *= -.45f;
            }
            click[i] *= 1.f - 900.f * dt;
            if (std::abs(click[i]) < .00001f)
                click[i] = 0;
        }
        for (int i = 0; i < 2; ++i) {
            contact[i] = std::max(0.f, contact[i] - dt);
            const float overlap = x[i] - x[i + 1] - 1.f;
            if (!collide || overlap <= 0)
                continue;
            x[i] -= .5f * overlap;
            x[i + 1] += .5f * overlap;
            // Equal masses, restitution 0.6. A separating pair cannot strike twice.
            const float impulse = .8f * std::max(0.f, v[i] - v[i + 1]);
            v[i] -= impulse;
            v[i + 1] += impulse;
            if (impulse > .5f) {
                const float hit = std::min(1.f, impulse / 18.f);
                // While shaking, route contact energy into the same short
                // friction bursts. Isolated PING and audio hits retain their attack.
                if (energy > 0) {
                    scrape[i] += .55f * hit;
                    scrape[i + 1] += .55f * hit;
                } else {
                    click[i] -= hit;
                    click[i + 1] += hit;
                }
                contact[i] = .12f;
            }
        }
    }
};

struct Tank {
    Suspension suspension;
    float direct[3]{};
    float previous[3]{}, friction[3]{};
    float hp = 0, release = 0, attack = 0;
    unsigned rustle = 73;
    Motion motion[3];
    Mode modes[3];
    double damping = 0;
    float blend = 0;
    float ceilingNote = 108.f;
    std::array<float, 3> held{};

    Spring a, b, c;
    Wide wide;
    unsigned directMask = 7;
    bool eco = false;
    float lastGain = 1.f, lastTone = -1.f;
    Biquad driver;
    float rate, toneState[2]{}, toneCoeff = 1;
    unsigned clock = 0;

    explicit Tank(float sampleRate = 48000) {
        rate = std::max(8000.f, sampleRate);
        ceilingNote = 60.f + 12.f * std::log2(.45f * rate / 261.6255653f);
        hp = 1.f - std::exp(-3200.f / rate);
        release = std::exp(-85.f / rate);
        attack = 1.f - std::exp(-1600.f / rate);
        a.setup(rate, 6, 1891, .66f);
        b.setup(rate, 7, 2183, .63f);
        c.setup(rate, 8, 2459, .61f);
        driver.setup(rate, 155, .707, true);
    }
    // Publish the three applied pitches together. MIDI 0 is outside the tank range.
    unsigned displayNotes() const {
        unsigned notes = 0;
        for (int i = 0; i < 3; ++i) {
            if (modes[i].last < -4.f)
                return 0;
            const float key = std::min(ceilingNote, 60.f + 12.f * modes[i].last);
            notes |= unsigned(key + .5f) << (8 * i);
        }
        return notes;
    }

    std::array<float, 2> tick(float in, float amount, float time, float tone,
                              const float* pitch = nullptr, int channels = 0, bool strike = false,
                              float shake = 0.f, bool collide = true,
                              float decaySeconds = 0, bool pulse = false, float pingNoise = 0.f) {
        if ((clock++ & 15u) == 0) {
            float gain = -6.907755f / (rate * (decaySeconds > 0 ? decaySeconds : seconds(time)));
            if (gain != lastGain) {
                lastGain = gain;
                damping = std::exp(double(gain));
                a.decay(gain);
                b.decay(gain);
                c.decay(gain);
            }
            if (tone != lastTone) {
                lastTone = tone;
                toneCoeff = 1.f - std::exp(-6.283185f * (650.f + 15350.f * tone * tone) / rate);
            }
        }
        float x = std::tanh(2.4f * float(driver.tick(in + pingNoise)));
        suspension.excite(in, strike, 1.f / rate);
        suspension.tick(shake, collide, 1.f / rate, decaySeconds > 0, pulse);
        auto excite = [&](int i) {
            const float hit = suspension.click[i];
            return std::abs(hit) > .00001f ? x + hit * (1.4f * suspension.random() - .55f) : x;
        };
        // Spread SHAKE over a short noise burst instead of plucking the
        // dispersive attack path on every stroke. Remove its low-frequency bias.
        auto shakeNoise = [&](int i) {
            float& env = suspension.scrape[i];
            if (env == 0 && friction[i] == 0 && previous[i] == 0)
                return 0.f;
            env *= release;
            if (env < .00001f)
                env = 0;
            friction[i] += attack * (env - friction[i]);
            if (friction[i] < .00001f)
                friction[i] = 0;
            rustle = 1664525u * rustle + 1013904223u;
            const float noise = friction[i] * (float(rustle >> 8) / 8388608.f - 1.f);
            const float edge = noise - previous[i];
            previous[i] += hp * edge;
            if (std::abs(previous[i]) < 1e-8f)
                previous[i] = 0;
            return .61f * edge;
        };
        float hi[3], hit[3];
        a.begin(excite(0), shakeNoise(0), hi[0], hit[0]);
        b.begin(excite(1), shakeNoise(1), hi[1], hit[1]);
        c.begin(excite(2), shakeNoise(2), hi[2], hit[2]);
        Cascade<50>::run(a.chirp, b.chirp, c.chirp, hi, -a.a, -b.a, -c.a);
        Cascade<112>::run(a.splash, b.splash, c.splash, hit, .70f, .70f, .70f, eco ? 56 : 112);
        const auto w = wide.tick({a.wideInput, b.wideInput, c.wideInput, 0.f});
        float l = a.finish(hi[0], hit[0], amount, w[0]);
        float mid = b.finish(hi[1], hit[1], amount, w[1]);
        float r = c.finish(hi[2], hit[2], amount, w[2]);
        // The mono root normalizes missing lanes. Never read a fourth voice.
        const bool tuned = pitch && channels > 0;
        if (tuned || blend > 0.f) {
            blend = std::clamp(blend + (tuned ? 1.f : -1.f) * 400.f / rate, 0.f, 1.f);
            float* springs[] = {&l, &mid, &r};
            for (int i = 0; i < 3; ++i) {
                if (tuned)
                    held[i] = pitch[i < channels ? i : 0];
                // Mono normalization and unison share the same rotation.
                // Keep independent oscillator energy and audio-rate pitch.
                if (i && held[i] == modes[0].last && held[i] != modes[i].last) {
                    modes[i].last = modes[0].last;
                    modes[i].cosine = modes[0].cosine;
                    modes[i].sine = modes[0].sine;
                }
                float& spring = *springs[i];
                // Excite the tuned mode from this spring's pickup and driver.
                const float drive = (x * .002f + spring * .00055f) * (48000.f / rate);
                const float mode = modes[i].tick(held[i], rate, damping, drive + (strike ? .86f : 0.f) + .009f * suspension.drive);
                spring += blend * (mode - .28f * spring);
                if (blend == 0.f)
                    modes[i] = {};
            }
        }
        // Independent, voltage-limited pickup taps before stereo summing and Tone.
        direct[0] = (directMask & 1u) ? 10.f * std::tanh(.16f * l) : 0.f;
        direct[1] = (directMask & 2u) ? 10.f * std::tanh(.16f * mid) : 0.f;
        direct[2] = (directMask & 4u) ? 10.f * std::tanh(.16f * r) : 0.f;
        motion[0].tick(l, 1.f / rate);
        motion[1].tick(mid, 1.f / rate);
        motion[2].tick(r, 1.f / rate);
        std::array<float, 2> wet{l + .68f * mid + .23f * r, r + .68f * mid + .23f * l};
        for (int i = 0; i < 2; ++i) {
            toneState[i] += toneCoeff * (wet[i] - toneState[i]);
            wet[i] = 10.f * std::tanh(.16f * toneState[i]);
        }
        return wet;
    }
};
} // namespace tension
