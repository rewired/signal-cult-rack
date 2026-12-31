#pragma once
#include "engine.hpp"
#include <atomic>
#include <cstdint>

namespace strangepact {
// A single DSP writer. Each ink carries its own timestamp, so a new
// mark never refreshes the other system’s contribution.
// Time advances in half-lives, so changing decay never revives older marks.
struct ScarField {
    static constexpr int side = 80;
    static constexpr uint64_t unit = 8192, lifetime = 12 * unit;
    static constexpr unsigned mask = 65535;
    using Word = std::atomic<uint64_t>;
    static_assert(Word::is_always_lock_free);
    std::array<std::array<Word, side * side>, 2> cells{};
    Word published{0}, generation{0};
    uint64_t origin = 0;
    double clock = 0, elapsed = 0;
    float target[2]{}, drive[2]{};
    bool active = false;
    struct Ink {
        float a, b;
    };
    struct Brush {
        int base;
        float weight[4];
        explicit Brush(Point p) {
            auto axis = [](float v) {
                return clamp((soft(v) + 1) * (.5f * side) - .5f, 0.f, float(side - 1));
            };
            float x = axis(p.x), y = axis(p.y);
            int i = std::min(int(x), side - 2), j = std::min(int(y), side - 2);
            base = i + j * side;
            x -= i;
            y -= j;
            weight[0] = (1 - x) * (1 - y);
            weight[1] = x * (1 - y);
            weight[2] = (1 - x) * y;
            weight[3] = x * y;
        }
        int index(int i) const { return base + (i & 1) + (i >> 1) * side; }
    };
    void reset() {
        // Keep the fractional tick phase independent of every previous run.
        origin += uint64_t(clock) + lifetime;
        clock = 0;
        elapsed = 0;
        target[0] = target[1] = drive[0] = drive[1] = 0;
        active = false;
        published.store(origin, std::memory_order_release);
        generation.fetch_add(1, std::memory_order_release);
    }
    float channel(int voice, int index, uint64_t now) const {
        uint64_t word = cells[voice][index].load(std::memory_order_relaxed);
        if (!word)
            return 0;
        uint64_t age = now - (word >> 16);
        if (age >= lifetime)
            return 0;
        return float(word & mask) * std::exp2(-float(age) / unit) / mask;
    }
    Ink read(int index, uint64_t now) const { return {channel(0, index, now), channel(1, index, now)}; }
    float sample(const Brush& brush, uint64_t now) const {
        float sum = 0;
        for (int i = 0; i < 4; ++i) {
            auto ink = read(brush.index(i), now);
            sum += brush.weight[i] * (ink.a - ink.b);
        }
        return sum;
    }
    void write(const Brush& brush, uint64_t now, int voice) {
        for (int i = 0; i < 4; ++i) {
            if (brush.weight[i] <= 0)
                continue;
            int k = brush.index(i);
            float v = channel(voice, k, now);
            v += (1 - v) * (.085f * brush.weight[i]);
            cells[voice][k].store((now << 16) | uint64_t(v * mask + .5f), std::memory_order_relaxed);
        }
    }
    void process(Settings& s, const Engine& engine, float dt, float halfLife, float amount) {
        // Bounded 12 kHz control rate, independent of display and output demand.
        constexpr double interval = 1. / 12000;
        elapsed += dt;
        clock += double(dt) * unit / halfLife;
        if (!active || elapsed >= interval) {
            elapsed -= std::min(interval, elapsed);
            active = true;
            uint64_t now = origin + uint64_t(clock);
            Brush a(engine.voice[0].pos), b(engine.voice[1].pos);
            target[0] = sample(a, now);
            target[1] = sample(b, now);
            write(a, now, 0);
            write(b, now, 1);
            published.store(now, std::memory_order_release);
        }
        for (int i = 0; i < 2; ++i) {
            drive[i] += std::min(dt * 9000.f, 1.f) * (target[i] - drive[i]);
            s.in[i] += 10 * amount * drive[i];
        }
    }
};
} // namespace strangepact
