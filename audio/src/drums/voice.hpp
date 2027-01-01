#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace drums {
enum Instrument { Kick, Snare, Hats };
enum Machine { Six, Eight, Nine };
constexpr float tau = 6.28318530718f;

// Per-hit coefficients. Times specify the decay to roughly -52 dB.
struct Profile {
    float hz, seconds, sweep, sweepTime, wire;
};
constexpr Profile profiles[3][3] = {
    {{61, .32f, .52f, .009f, .12f}, {51, .85f, .35f, .014f, .05f}, {55, .52f, 2.8f, .016f, .25f}},
    {{218, .24f, .16f, .007f, .82f}, {182, .33f, .09f, .011f, .62f}, {191, .38f, .44f, .013f, 1.1f}},
    {{6900, .105f, 0, 0, .23f}, {7850, .145f, 0, 0, .12f}, {6300, .19f, 0, 0, .68f}}};

template <Instrument I> struct Voice {
    Machine model = Eight;
    uint32_t seed = 93751;
    float phase[6]{}, step[6]{};
    float env = 0, transient = 0, bend = 0, fade = 0, drop = 0, attack = 0;
    float low = 0, high = 0, pole = 0, edge = 0, texture = 0, mix = 0, gain = 0;
    float previous = 0, bridge = 0, bridgeRate = 0, crossfade = 0;

    // Clock the noise source at the reference rate above 48 kHz. A held
    // sample keeps the noise power in the audio band without a gain boost.
    float noisePhase = 0, noiseStep = 1, heldNoise = 0, priorNoise = 0, sampleRate = 48000;

    void changeRate(float rate) {
        if (rate <= 0 || rate == sampleRate) return;
        const float ratio = sampleRate / rate;
        for (float& increment : step) increment *= ratio;
        for (float* coefficient : {&fade, &drop, &attack, &bridgeRate})
            *coefficient = std::pow(*coefficient, ratio);
        pole = 1 - std::pow(1 - pole, ratio);
        edge = 1 - std::pow(1 - edge, ratio);
        sampleRate = rate;
        noiseStep = std::min(1.f, 48000.f / rate);
    }

    void strike(float rate, Machine machine, float tune, float decay, float tone, float snap, float level,
                float velocity, bool open = false) {
        sampleRate = rate;
        noiseStep = std::min(1.f, 48000.f / rate);
        noisePhase = 1.f;
        heldNoise = priorNoise = 0;
        model = machine;
        const Profile& p = profiles[I][model];
        const float ratio = std::exp2((tune - .5f) * (I == Hats ? 1.f : 2.f));
        const float length = p.seconds * std::exp2(4 * decay - 2) * (open && I == Hats ? 6 : 1);
        fade = std::exp(-6 / (rate * length));
        drop = std::exp(-1 / (rate * std::max(.001f, p.sweepTime)));
        attack = std::exp(-1 / (rate * (I == Kick ? .002f : .005f)));
        bend = p.sweep * (.45f + 1.1f * snap);
        texture = p.wire * (snap * 1.7f + .15f);
        mix = tone;
        gain = velocity * level;
        env = transient = 1;
        bridge = previous;
        crossfade = 1;
        bridgeRate = std::exp(-1 / (.00065f * rate));
        low = high = 0;
        pole = 1 - std::exp(-tau * (I == Hats ? 3200 + tone * 6000 : 500 + tone * 4000) / rate);
        edge = 1 - std::exp(-tau * (7500 + tone * 10500) / rate);
        constexpr float metal[] = {205, 304, 369, 521, 540, 800};
        for (int i = 0; i < 6; ++i) {
            phase[i] = 0;
            step[i] = ratio * (I == Hats ? metal[i] * p.hz / 7000 : p.hz) / rate;
        }
        if constexpr (I == Snare)
            step[1] *= model == Six ? 1.56f : model == Eight ? 1.86f : 1.72f;
    }

    float next() {
        if (env < .00001f)
            return previous = 0;
        if (noisePhase >= 1.f) {
            noisePhase -= 1.f;
            seed = seed * 1664525u + 1013904223u;
            priorNoise = heldNoise;
            heldNoise = float(seed >> 8) * (1.f / 8388608) - 1;
        }
        // Interpolate the cymbal excitation to limit high-band images
        // before the resonant high-pass stage at higher engine rates.
        const float noise = I == Hats && noiseStep < 1.f
            ? priorNoise + (heldNoise - priorNoise) * noisePhase : heldNoise;
        noisePhase += noiseStep;
        float sample;
        if constexpr (I == Hats) {
            float metal = 0;
            for (int i = 0; i < 6; ++i) {
                phase[i] += step[i];
                phase[i] -= std::floor(phase[i]);
                metal += phase[i] < .5f ? .16f : -.16f;
            }
            // Metallic pulse bank for the analog voices. A grainier, noise-rich
            // source for Nine keeps the cymbal independent of sampled material.
            float source = metal + texture * noise;
            if (model == Nine)
                source = std::round(source * 48) / 48;
            low += pole * (source - low);
            high += edge * (source - low - high);
            sample = high * (1.7f + transient);
        } else {
            phase[0] += step[0] * (1 + bend);
            phase[0] -= std::floor(phase[0]);
            float body = std::sin(tau * phase[0]);
            low += pole * (noise - low);
            if constexpr (I == Kick) {
                if (model == Nine)
                    body = std::tanh(2.2f * (1 - 4 * std::abs(phase[0] - .5f)));
                sample =
                    body + transient * (mix * .65f * std::sin(3 * tau * phase[0]) + texture * (noise - low));
            } else {
                phase[1] += step[1] * (1 + bend);
                phase[1] -= std::floor(phase[1]);
                float shell = body * (1 - mix * .65f) + mix * std::sin(tau * phase[1]);
                sample = shell * env * .85f + texture * (noise - low) * (.8f + transient);
            }
        }
        env *= fade;
        bend = bend < 1e-20f ? 0.f : bend * drop;
        transient = transient < 1e-20f ? 0.f : transient * attack;
        crossfade = crossfade < 1e-20f ? 0.f : crossfade * bridgeRate;
        const float hit = std::clamp(sample * env, -2.f, 2.f) * gain;
        previous = bridge * crossfade + hit * (1 - crossfade);
        return previous;
    }
};
} // namespace drums
