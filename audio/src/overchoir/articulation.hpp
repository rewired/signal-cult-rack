#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace overchoir {

// Two timbre snapshots per voice. Capture is upstream of the memory mix,
// Nyquist fade and Weave, so recapture never feeds a slot back into itself.
template <int N> struct TimbreMemory {
    using Frame = std::array<float, N>;
    Frame slot[2]{}, position{};
    bool valid[2]{};
    unsigned pending = 0;
    unsigned serial[2]{};
    float mix = 0, morph = 0, flow = 0;
    bool active = false, changed = false, moving = false;

    void update(float rate, float amount, float destination, float lag) {
        const bool wasActive = active;
        const bool newTarget = destination != morph;
        changed = amount != mix || pending;
        mix = amount;
        morph = destination;
        flow = lag;
        for (int s = 0; s < 2; s++)
            if (pending & (1u << s)) {
                valid[s] = true;
                ++serial[s];
            }
        active = mix > 0 && (valid[0] || valid[1]);
        changed |= wasActive != active;
        if (!active || lag == 0 || !valid[0] || !valid[1]) {
            changed |= moving || newTarget;
            moving = false;
            position.fill(morph);
            return;
        }
        if (!moving && !newTarget)
            return;
        changed = true;
        moving = false;
        // A one-pole per rank, stepped at the 16-sample control rate.
        const float span = rate * (.75f / 16.f) * lag * lag;
        for (int i = 0; i < N; i++) {
            float x = float(lag > 0 ? i : N - 1 - i) / (N - 1);
            position[i] += (morph - position[i]) / (1 + span * x * x);
        }
        // Snap the last fraction of a percent to avoid float stagnation.
        moving = std::abs(position[lag > 0 ? N - 1 : 0] - morph) > .0005f;
        if (!moving) {
            for (float pos : position)
                moving |= std::abs(pos - morph) > .0005f;
            if (!moving)
                position.fill(morph);
        }
    }

    float read(int i, float live) {
        if (pending & 1u)
            slot[0][i] = live;
        if (pending & 2u)
            slot[1][i] = live;
        if (!active)
            return live;
        float a = slot[valid[0] ? 0 : 1][i], b = slot[valid[1] ? 1 : 0][i];
        float stored = (1 - position[i]) * a + position[i] * b;
        return (1 - mix) * live + mix * stored;
    }
};

template <int N> struct Excitation {
    std::array<float, N> envelope{}, multiplier{};
    bool patched = false;
    float seconds = 1, damp = .5f, lastRate = 0, lastDecay = -1, lastMaterial = -1;
    unsigned serial = 0;
    void strike(float volts) {
        envelope.fill(std::clamp(volts * .1f, 0.f, 1.f));
        ++serial;
    }
    void update(float rate, float decay, float damping, float material) {
        if (rate == lastRate && decay == lastDecay && damping == damp && material == lastMaterial)
            return;
        lastRate = rate;
        lastDecay = decay;
        damp = damping;
        lastMaterial = material;
        seconds = .06f * std::pow(200.f, decay);
        // Additional losses at the top of each modal family. The root
        // always follows Decay, even while sweeping through materials.
        constexpr float loss[] = {4, 8, 2, 1.2f, 6, 3};
        float p = 5 * material;
        int a = std::min(4, int(p));
        float slope = damp * (loss[a] + (p - a) * (loss[a + 1] - loss[a]));
        float base = 6.90775528f / (rate * seconds);
        for (int i = 0; i < N; ++i) {
            float x = float(i) / (N - 1);
            float k = base * (1 + slope * x * (.5f + .5f * x));
            multiplier[i] = 1 - k * (1 - .5f * k);
        }
    }
};
} // namespace overchoir
