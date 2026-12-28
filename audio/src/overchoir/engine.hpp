#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "shape.hpp"
#include "articulation.hpp"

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
    Shape shape;
    TimbreMemory<bands> memoryAB;
    Excitation<bands> excite;
    Frame response{}, preference{}, dry{}, modal{}, levels{}, bright{};
    float lastMaterial = -1;
    float lastPitch = 100, lastBend = 0, lastScan = 0, lastShear = 0, lastBody = 0, lastBeat = 0;
    bool cached = false;
    void material(float value) {
        if (value == lastMaterial)
            return;
        lastMaterial = value;
        int a = shape.section();
        float t = shape.mix();
        for (int i = 0; i < bands; ++i) {
            auto l = Shape::mode(a, i), r = Shape::mode(a + 1, i);
            modal[i] = l.ratio + t * (r.ratio - l.ratio);
            levels[i] = l.level + t * (r.level - l.level);
        }
    }

    void restart() {
        cached = false;
        clearHistory();
        control = 0;
        gain.fill(0);
        excite = {};
        memoryAB.pending = 0;
        for (int i = 0; i < bands; ++i)
            phase[i] = twin[i] = std::fmod(i * (i + 1) * 0.019f, 1.f);
    }

    Engine() {
        restart();
        for (int i = 0; i < bands; ++i) {
            bright[i] = std::pow(i + 1.f, -.38f);
            seed[i] = (i % 2 ? 0.47f : 1.f) / (i + 1);
        }
    }

    void tune(const Spectrum& source, float pitch, float scan, float shear, float bend, float beat,
              Shape next = {}) {
        if (cached && !memoryAB.changed && !memoryAB.pending && source.seeded && pitch == lastPitch &&
            bend == lastBend && scan == lastScan && shear == lastShear && beat == lastBeat &&
            next.body == lastBody && next.material == lastMaterial && next.weave == shape.weave &&
            next.channel == shape.channel && next.voices == shape.voices) {
            target = dry;
            return;
        }
        cached = source.seeded;
        lastPitch = pitch;
        lastBend = bend;
        lastScan = scan;
        lastShear = shear;
        lastBody = next.body;
        lastBeat = beat;
        shape = next;
        material(shape.material);
        float root = 130.81278f * std::exp2(std::clamp(pitch, -6.f, 6.f));
        float energy = 0;
        for (int i = 0; i < bands; ++i) {
            float x = float(i) / (bands - 1);
            // Stiff-string dispersion with a stationary fundamental.
            float hz = root * modal[i] * std::sqrt(1 + 4 * bend * bend * x * x);
            offset[i] = beat * beat * (0.23f + 3 * x) / rate;
            increment[i] = std::min(hz / rate, 0.48f);
            float guard = std::clamp((0.47f - hz / rate - offset[i]) * 20, 0.f, 1.f);
            float age = scan + shear * x;
            float weight = source.seeded ? seed[i] : source.read(i, age);
            response[i] = 1;
            if (shape.body > 0) {
                float form = Shape::resonance(hz, age);
                response[i] = 1 + shape.body * (form - 1);
                float colored =
                    source.seeded ? bright[i] * form + (i == 0 ? .21f : 0.f) : weight * (.1f + 2.4f * form);
                weight += shape.body * (colored - weight);
            }
            if (shape.weave > 0 && i) {
                // Wrapped raised cosine. Scan rotates ownership, Shear fans out the upper ranks.
                float turn = float(shape.channel) / shape.voices - scan - 1.25f * shear * x - .014f * i;
                float c = .5f - .5f * sine(turn - std::floor(turn));
                preference[i] = .015f + c * c * c * c;
            }
            target[i] = memoryAB.read(i, weight * levels[i]) * guard;
            energy += target[i] * target[i];
        }
        memoryAB.pending = 0;
        // A floor preserves silence and prevents amplification of background noise.
        float scale = 2.8f / std::sqrt(energy + 0.04f);
        for (int i = 0; i < bands; ++i)
            dry[i] = target[i] *= scale;
    }

    static float sine(float phase) {
        // Fold to [-pi/2, pi/2] before evaluating the odd polynomial.
        float x = (0.25f - std::abs(phase - 0.5f)) * 6.28318531f;
        float s = x * x;
        return x * (1 + s * (-1.f / 6 + s * (1.f / 120 + s * (-1.f / 5040 + s / 362880))));
    }

    void prepare(float sr, float input, bool connected, bool hold, float pitch, float scan, float shear,
                 float bend, float beat, const Spectrum* shared = nullptr, Shape next = {}) {
        if (rate != sr) {
            cached = false;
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
            tune(shared ? *shared : *this, pitch, scan, shear, bend, beat, next);
            control = 15;
        }
    }

    // Each participating voice contributes a fraction of its power per partial.
    // Normalize across voices once per rank. Silent inputs stay silent.
    static void distribute(Engine* const* bank, int count) {
        Frame pool{}, weighted{};
        float strongest = 0, second = 0;
        for (int ch = 0; ch < count; ++ch) {
            auto& e = *bank[ch];
            if (e.shape.weave == 0)
                continue;
            second = std::max(second, std::min(strongest, e.shape.weave));
            strongest = std::max(strongest, e.shape.weave);
            for (int i = 1; i < bands; ++i) {
                float power = e.shape.weave * e.dry[i] * e.dry[i];
                pool[i] += power;
                weighted[i] += power * e.preference[i];
            }
        }
        // Blend in the shared normalization as a second CV lane opens.
        // Equal depths always use the full polyphonic energy balance.
        float blend = second / std::max(strongest, 1e-8f);
        for (int i = 1; i < bands; ++i)
            pool[i] = 2.f * (1 - blend) + blend * pool[i] / (weighted[i] + 1e-16f);
        for (int ch = 0; ch < count; ++ch) {
            auto& e = *bank[ch];
            if (e.shape.weave == 0)
                continue;
            for (int i = 1; i < bands; ++i) {
                float factor = 1 + e.shape.weave * (e.preference[i] * pool[i] - 1);
                e.target[i] = e.dry[i] * std::sqrt(std::min(4.f, factor));
            }
        }
    }

    Pair process(float sr, float input, bool connected, bool hold, float pitch, float scan, float shear,
                 float bend, float beat, const Spectrum* shared = nullptr) {
        prepare(sr, input, connected, hold, pitch, scan, shear, bend, beat, shared);
        return render();
    }

    Pair render() {
        Pair out{};
        if (excite.patched) {
            // Short attack and click-free retriggers without resetting phase.
            for (int i = 0; i < bands; ++i) {
                gain[i] += std::min(1.f, 7 * slew) * (target[i] * excite.envelope[i] - gain[i]);
                excite.envelope[i] *= excite.multiplier[i];
            }
        } else {
            for (int i = 0; i < bands; ++i)
                gain[i] += slew * (target[i] - gain[i]);
        }
        for (int i = 0; i < bands; ++i) {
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
