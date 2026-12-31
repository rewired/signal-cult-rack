#pragma once
#include "engine.hpp"

namespace strangepact {
// All geometry uses the same normalized positions as the three polyphonic outputs.
struct Relationship {
    enum Bit { Distance = 1, Synchrony = 2, Tension = 4, Collide = 8, Escape = 16, Orbit = 32 };
    Point previous[2]{};
    unsigned prior = 0;
    bool inside = false;
    float enter = 0, leave = 0, sync = 0, orbit = 0, distance = 0, tension = 0;
    void silence() {
        enter = leave = orbit = 0;
        prior = 0;
    }
    void advance(Point a, Point b, float dt, unsigned demand, float radius) {
        auto diff = [](Point a, Point b) { return Point{a.x - b.x, a.y - b.y, a.z - b.z}; };
        auto dot = [](Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
        auto r = diff(a, b);
        constexpr unsigned edges = Collide | Escape;
        if (demand & (Distance | edges)) {
            // Full scale is the diagonal of the normalized [-1,1] cube.
            float square = dot(r, r) / 12.f;
            if (demand & Distance)
                distance = 10 * std::sqrt(square);
            if (demand & edges) {
                enter = std::max(0.f, enter - dt);
                leave = std::max(0.f, leave - dt);
                if (!(prior & edges)) {
                    inside = square <= radius * radius;
                    enter = leave = 0;
                } else if (!inside && square <= radius * radius) {
                    inside = true;
                    enter = .001f;
                } else if (inside && square >= (radius + .02f) * (radius + .02f)) {
                    inside = false;
                    leave = .001f;
                }
            }
        }
        if (demand & Synchrony) {
            if (prior & Synchrony) {
                Point da = diff(a, previous[0]), db = diff(b, previous[1]);
                float norm = std::sqrt(dot(da, da) * dot(db, db));
                float aligned = norm > 1.e-16f ? clamp(dot(da, db) / norm, 0.f, 1.f) : 0.f;
                sync += std::min(1.f, dt / .03f) * (10 * aligned - sync);
            } else
                sync = 0;
        }
        if (demand & Orbit) {
            orbit = 0;
            if (prior & Orbit) {
                auto p = diff(previous[0], previous[1]);
                // Signed angular velocity of the A-B line around Z. Suppress
                // the singularity at coincidence and saturate at 10 turns/s.
                float length2 = p.x * p.x + p.y * p.y;
                if (length2 > 1.e-6f)
                    orbit = clamp((p.x * r.y - p.y * r.x) / (12.5663706f * dt * length2), -5.f, 5.f);
            }
        }
        if (demand & (Synchrony | Orbit)) {
            previous[0] = a;
            previous[1] = b;
        }
        prior = demand;
    }
};
} // namespace strangepact
