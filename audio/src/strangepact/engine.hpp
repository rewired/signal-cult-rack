#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace strangepact {
using std::clamp;
struct Point {
    float x, y, z;
    Point step(Point d, float t) const { return {x + t * d.x, y + t * d.y, z + t * d.z}; }
};
enum Model { Integrator, Lorenz, Rossler, Chua };
enum Mode { Sync, Repel, Cross, Ring, Inject, Mutate };
enum Control {
    Rate,
    Energy,
    Chaos,
    Damp,
    Fold,
    Memory,
    Level,
    Width,
    AtoB = 2 * Width,
    BtoA,
    Couple,
    Bias,
    Delay,
    Drive,
    Spread,
    Count
};
inline constexpr float defaults[Count] = {.62f, .55f, .29f, .22f, .08f, .1f,  .65f, .58f, .52f, .75f, .15f,
                                          .05f, .08f, .65f, .25f, .31f, .23f, .5f,  .0f,  .2f,  .75f};
struct Settings {
    float p[Count]{};
    int model[2] = {Integrator, Lorenz};
    int mode = Cross;
    float pitch[2]{}, in[2]{};
    Settings() { std::copy_n(defaults, Count, p); }
};
inline float clean(float x, float limit = 10.f) {
    return std::isfinite(x) ? clamp(x, -limit, limit) : 0.f;
}
inline float soft(float x) {
    return x / std::sqrt(1 + x * x);
}

// Coordinates are scaled into comparable ranges before coupling. Lorenz Z
// is centered at 24, Rossler Z at 6. Time units differ between systems.
inline Point slope(Point p, int model, float chaos, float energy, float damp, float force) {
    auto [x, y, z] = p;
    Point d;
    switch (model) {
    case Lorenz: {
        float h = 24 * z + 24;
        d = {y - x, .1f * (x * (28 + 6 * chaos - h) - y), .1f * (400 * x * y - 8 * h / 3) / 24};
        break;
    }
    case Rossler: {
        float h = std::max(0.f, 12 * z + 6);
        d = {-y - h / 12, x + (.12f + .1f * chaos) * y, (.2f + h * (12 * x - 3 - 4 * chaos)) / 12};
        break;
    }
    case Chua: {
        float u = 3 * x;
        float g = -.714f * u - .214f * (std::abs(u + 1) - std::abs(u - 1));
        d = {(11 + 6 * chaos) * (y - u - g) / 12, (u - y + 4 * z) / 4, -15.6f * y / 16};
        break;
    }
    default:
        // Driven quadrature integrators with a third, lagging feedback state.
        d = {y, -x + (.25f + energy) * (1 - 3 * x * x) * y + chaos * (.6f * z - 3 * x * x * x),
             .68f * (x - z)};
    }
    float loss = .09f * damp;
    d.x += force - loss * x;
    d.y += (energy - .5f) * .22f * x - loss * y;
    d.z -= loss * z;
    return d;
}
struct Voice {
    Point pos{};
    float memory = 0, dc = 0, audio = 0;
};
struct Engine {
    Voice voice[2];
    // Invalidate old samples in O(1) on reset, including at audio rates.
    static constexpr int size = 16384;
    std::array<std::array<float, 2>, size> history{};
    int head = 0, valid = 0;
    float activity = 0, trigger = 0, left = 0, right = 0;
    bool armed = false;
    Engine() { reset(); }
    void reset() {
        voice[0] = {{.28f, .05f, .16f}};
        voice[1] = {{-.13f, .24f, -.21f}};
        head = valid = 0;
        activity = trigger = left = right = 0;
        armed = false; // Initial X difference is positive. Wait for a real crossing.
    }
    void tick(const Settings& s, float dt, bool impulse, float* tension = nullptr) {
        if (tension)
            *tension = 0;
        const auto* p = s.p;
        int delay = std::min(size - 1, int(.04f * p[Delay] * p[Delay] / dt));
        const Point start[] = {voice[0].pos, voice[1].pos};
        float movement = 0;
        for (int i = 0; i < 2; ++i) {
            auto& v = voice[i];
            auto& a = v.pos;
            auto b = start[1 - i];
            const float* k = p + i * Width;
            float other = delay == 0      ? b.x
                          : delay > valid ? 0.f
                                          : history[(head + size - delay) % size][1 - i];
            float gain = p[Couple] * p[i ? AtoB : BtoA] * 2;
            float c = k[Chaos], signal = other;
            switch (s.mode) {
            case Sync:
                signal -= a.x;
                break;
            case Repel:
                signal = a.x - other;
                break;
            case Cross:
                signal = other + .6f * b.y - .3f * b.z;
                break;
            case Ring:
                signal *= a.y;
                break;
            case Mutate:
                c = clamp(c + gain * other, 0.f, 1.f);
                signal = 0;
                break;
            }
            float drive = soft(signal * (1 + 6 * p[Drive])) * gain;
            // Peak drive per direction is 2. Mutate acts on bounded chaos instead.
            if (tension)
                *tension += s.mode == Mutate ? 5.f * std::abs(c - k[Chaos]) : 2.5f * std::abs(drive);
            float force = drive + .28f * (p[Bias] - .5f) + k[Memory] * .45f * v.memory +
                          clean(s.in[i]) * .08f * k[Energy];
            if (impulse)
                a.y += (i ? -1 : 1) * (.1f + k[Energy]);
            float speed = 6.2831853f * std::exp2(clamp(16 * k[Rate] - 4 + s.pitch[i], -9.f, 11.f));
            // Bounded midpoint steps keep CPU cost independent of feedback.
            float step = std::min(.2f, dt * speed);
            int steps = 1 + int(step * 35);
            float h = step / steps;
            auto f = [&](Point q) { return slope(q, s.model[i], c, k[Energy], k[Damp], force); };
            for (int j = 0; j < steps; ++j) {
                a = a.step(f(a.step(f(a), .5f * h)), h);
                a = {clean(a.x, 2), clean(a.y, 2), clean(a.z, 2)};
                if (s.model[i] == Rossler)
                    a.z = std::max(-.5f, a.z);
            }
            v.memory += std::min(1.f, dt * 90) * (a.x - v.memory);
            float wave = .7f * a.x + .3f * a.y;
            wave += k[Fold] * (std::sin((2 + 9 * k[Fold]) * wave) - wave);
            v.dc += std::min(1.f, dt * 32) * (wave - v.dc);
            v.audio = 5 * k[Level] * soft(1.7f * (wave - v.dc));
            movement += std::abs(a.x - start[i].x) + std::abs(a.y - start[i].y);
            history[head][i] = a.x;
        }
        head = (head + 1) % size;
        valid = std::min(size - 1, valid + 1);
        activity += std::min(1.f, dt * 80) * (soft(movement / (dt * 900)) - activity);
        float diff = voice[0].pos.x - voice[1].pos.x;
        if (diff < -.05f)
            armed = true;
        trigger = std::max(0.f, trigger - dt);
        if (armed && diff > .05f) {
            trigger = .001f;
            armed = false;
        }
        float mid = .5f * (voice[0].audio + voice[1].audio);
        float side = .5f * (voice[0].audio - voice[1].audio) * p[Spread];
        left = mid + side;
        right = mid - side;
    }
};
} // namespace strangepact
