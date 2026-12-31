#pragma once
#include "engine.hpp"

namespace strangepact {
// A contact acts on the current sample's settings only, never on saved Rack parameters.
struct EncounterState {
    enum Mode { Off, Exchange, Inherit, Repel, Entangle, Merge, Mutate };
    static constexpr float duration = .32f;
    int mode = Off, donor = 0;
    float remaining = 0, offset[2]{};
    unsigned serial = 0;
    void select(int next) {
        if (next != mode) {
            *this = {};
            mode = next;
        }
    }
    bool enter(const Engine& e) {
        if (!mode || remaining > 0)
            return false;
        remaining = duration;
        ++serial;
        auto power = [](const Voice& v) { return std::abs(v.audio) + .2f * std::abs(v.memory); };
        donor = power(e.voice[1]) > power(e.voice[0]);
        if (mode == Mutate) {
            for (int i = 0; i < 2; ++i) {
                auto p = e.voice[i].pos;
                offset[i] = clamp(offset[i] + .095f * soft(p.y - p.z + (i ? -.32f : .32f)), -.36f, .36f);
            }
        }
        return true;
    }
    void apply(Settings& s, const Engine& e, float dt) {
        if (remaining <= 0 && mode != Mutate)
            return;
        float age = duration - remaining;
        float mix = clamp(std::min(age * 125.f, remaining * 8.f), 0.f, 1.f);
        remaining = std::max(0.f, remaining - dt);
        auto copy = [&](int k, int from, int to) {
            s.p[to * Width + k] += mix * (s.p[from * Width + k] - s.p[to * Width + k]);
        };
        auto rate = [&](int i) { return s.p[i * Width + Rate] * 16 + s.pitch[i]; };
        float diff = rate(0) - rate(1);
        switch (mode) {
        case Exchange:
            for (int k : {Energy, Damp, Fold, Memory}) {
                float change = mix * (s.p[k + Width] - s.p[k]);
                s.p[k] += change;
                s.p[k + Width] -= change;
            }
            break;
        case Inherit:
            for (int k : {Chaos, Energy, Damp, Fold, Memory})
                copy(k, donor, 1 - donor);
            break;
        case Repel: {
            float bend = std::min(age * 500.f, 1.f) * std::max(0.f, 1 - age * 7.f);
            s.pitch[0] += bend;
            s.pitch[1] -= bend;
            break;
        }
        case Entangle:
            s.pitch[1] += mix * (diff + 7.f / 12);
            break;
        case Merge:
            s.pitch[0] -= .5f * mix * diff;
            s.pitch[1] += .5f * mix * diff;
            for (int i = 0; i < 2; ++i)
                s.in[i] += mix * 5 * (e.voice[1 - i].pos.x - e.voice[i].pos.x);
            break;
        case Mutate:
            for (int i = 0; i < 2; ++i) {
                auto* p = s.p + i * Width;
                p[Chaos] = clamp(p[Chaos] + offset[i], 0.f, 1.f);
                p[Fold] = clamp(p[Fold] - offset[i], 0.f, 1.f);
            }
            break;
        }
    }
};
} // namespace strangepact
