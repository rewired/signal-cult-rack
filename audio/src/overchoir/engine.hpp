#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace overchoir {

// Store magnitudes only. The reader can move independently of oscillator phase.
struct Spectrum {
    static constexpr int bands = 24, frames = 401;
    using Frame = std::array<float, bands>;
    struct Pair {
        float left, right;
    };
    // Contiguous lanes let the compiler vectorize across independent bands.
    Frame a{}, b{}, low{}, bp{}, envelope{};

    std::array<Frame, frames> memory{};
    int head = 0, available = 0;
    float rate = 0, tick = 0, follow = 0, slew = 0;
    bool seeded = true;

    void configure(float sr) {
        rate = sr;
        follow = 1 - std::exp(-60.f / sr);
        slew = 1 - std::exp(-240.f / sr);
        for (int i = 0; i < bands; ++i) {
            // Topology-preserving bandpass, four bands per octave from C2.
            float f = std::min(0.42f, 65.40639f * std::exp2(i * 0.25f) / sr);
            float g = std::tan(3.14159265f * f);
            a[i] = 1 / (1 + g * (g + 0.2f));
            b[i] = g;
        }
    }

    void record(float sample) {
        for (int i = 0; i < bands; ++i) {
            float mid = a[i] * (bp[i] + b[i] * (sample - low[i]));
            float nextLow = low[i] + b[i] * mid;
            bp[i] = 2 * mid - bp[i];
            low[i] = 2 * nextLow - low[i];
            envelope[i] += follow * (std::abs(mid) * 0.2f - envelope[i]);
        }
        tick += 100.f / rate;
        if (tick >= 1) {
            tick -= 1;
            head = (head + 1) % frames;
            available = std::min(frames, available + 1);
            for (int i = 0; i < bands; ++i)
                memory[head][i] = envelope[i];
        }
    }

    float read(int i, float age) const {
        float pos = std::clamp(age, 0.f, 1.f) * (frames - 1);
        int k = int(pos), j = (head + frames - k) % frames;
        if (k >= available)
            return 0;
        float value = memory[j][i];
        if (k + 1 >= available)
            return value * (1 - (pos - k));
        return value + (pos - k) * (memory[(j + frames - 1) % frames][i] - value);
    }

    void clearHistory() {
        low.fill(0);
        bp.fill(0);
        envelope.fill(0);
        available = 0;
        head = 0;
        tick = 0;
        seeded = true;
    }
};

struct Engine : Spectrum {
    Frame phase{}, twin{}, increment{}, offset{}, gain{}, target{}, seed{};
    int control = 0;

    void restart() {
        clearHistory();
        control = 0;
        gain.fill(0);
        for (int i = 0; i < bands; ++i)
            phase[i] = twin[i] = std::fmod(i * (i + 1) * 0.019f, 1.f);
    }

    Engine() {
        restart();
        for (int i = 0; i < bands; ++i) {
            seed[i] = (i % 2 ? 0.47f : 1.f) / (i + 1);
        }
    }

    void tune(const Spectrum& source, float pitch, float scan, float shear, float bend, float beat) {
        float root = 130.81278f * std::exp2(std::clamp(pitch, -6.f, 6.f));
        float energy = 0;
        for (int i = 0; i < bands; ++i) {
            float x = float(i) / (bands - 1);
            // Stiff-string dispersion with a stationary fundamental.
            float hz = root * (i + 1) * std::sqrt(1 + 4 * bend * bend * x * x);
            offset[i] = beat * beat * (0.23f + 3 * x) / rate;
            increment[i] = std::min(hz / rate, 0.48f);
            float guard = std::clamp((0.47f - hz / rate - offset[i]) * 20, 0.f, 1.f);
            float age = scan + shear * x;
            float weight = source.seeded ? seed[i] : source.read(i, age);
            target[i] = weight * guard;
            energy += target[i] * target[i];
        }
        // A floor preserves silence and prevents amplification of background noise.
        float scale = 2.8f / std::sqrt(energy + 0.04f);
        for (int i = 0; i < bands; ++i)
            target[i] *= scale;
    }

    static float sine(float phase) {
        // Fold to [-pi/2, pi/2] before evaluating the odd polynomial.
        float x = (0.25f - std::abs(phase - 0.5f)) * 6.28318531f;
        float s = x * x;
        return x * (1 + s * (-1.f / 6 + s * (1.f / 120 + s * (-1.f / 5040 + s / 362880))));
    }

    Pair process(float sr, float input, bool connected, bool hold, float pitch, float scan, float shear,
                 float bend, float beat, const Spectrum* shared = nullptr) {
        if (rate != sr) {
            configure(sr);
            control = 0;
        }
        if (!shared && !hold) {
            if (!connected && !seeded)
                clearHistory();
            seeded = !connected;

            if (connected)
                record(std::isfinite(input) ? std::clamp(input, -12.f, 12.f) : 0.f);
        }
        if (control-- == 0) {
            tune(shared ? *shared : *this, pitch, scan, shear, bend, beat);
            control = 15;
        }
        Pair out{};
        for (int i = 0; i < bands; ++i) {
            gain[i] += slew * (target[i] - gain[i]);
            phase[i] += increment[i] - offset[i];
            twin[i] += increment[i] + offset[i];
            phase[i] -= int(phase[i]);
            twin[i] -= int(twin[i]);
            out.left += gain[i] * sine(phase[i]);
            out.right += gain[i] * sine(twin[i]);
        }
        return out;
    }
};
} // namespace overchoir
