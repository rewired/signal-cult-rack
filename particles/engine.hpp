#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace particles {
using Controls = std::array<float, 8>;
inline float unit(float x) {
    return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f;
}
inline float limit(float x) {
    return std::isfinite(x) ? std::clamp(x, -1.f, 1.f) : 0.f;
}
struct Random {
    uint32_t seed = 91771;
    float next() {
        seed = 1664525u * seed + 1013904223u;
        return (seed >> 8) * (1.f / 16777216.f);
    }
};
struct Stereo {
    float l = 0, r = 0;
    Stereo operator+(Stereo b) const { return {l + b.l, r + b.r}; }
    Stereo operator*(float f) const { return {l * f, r * f}; }
    Stereo bounded() const { return {limit(l), limit(r)}; }
};
template <int N> struct Memory {
    std::array<Stereo, N> data{};
    int cursor = 0, valid = 0;
    void clear() { cursor = valid = 0; }
    void push(Stereo v) {
        data[cursor] = v;
        cursor = (cursor + 1) % N;
        valid = std::min(N, valid + 1);
    }
    Stereo read(float samples) const {
        if (!std::isfinite(samples))
            return {};
        float age = std::clamp(samples, 1.f, float(N - 1));
        int a = int(age);
        if (a > valid)
            return {};
        float f = age - a;
        auto p = data[(cursor - a + N) % N];
        auto q = a < valid ? data[(cursor - a - 1 + N) % N] : Stereo{};
        return p * (1 - f) + q * f;
    }
};

struct Imprint {
    struct Out {
        bool trigger = false;
        float octaves = 0, velocity = 0, pan = 0, density = 0, audio = 0;
    };
    Out out;
    double phase = 0;
    float previous = 0, hold = 0;
    bool armed = true;
    // Normalized luminance, top row first. Old and new frames share the same dimensions.
    Out process(float dt, const Controls& c, int mode, int scale, const float* row, int count, bool sync,
                int height = 1, const float* old = nullptr) {
        auto [position, speed, threshold, contrast, range, motion, spread, smooth] = c;
        if (!row || count < 2 || height < 1) {
            *this = {};
            return {};
        }
        if (sync) {
            phase = 0;
            armed = true;
            hold = 0;
        }
        phase += dt * (.05f + speed * speed * 12);
        if (!std::isfinite(phase))
            phase = 0;
        phase -= std::floor(phase);
        const float pos = unit(position);
        float x = unit(float(phase)), y = pos;
        if (mode == 3) {
            x = unit(.5f + .5f * pos * float(std::cos(phase * 6.28318530718)));
            y = unit(.5f + .5f * pos * float(std::sin(phase * 6.28318530718)));
        }
        int ix = std::clamp(int(x * count), 0, count - 1);
        int iy = std::clamp(int(y * height), 0, height - 1);
        int index = ix + iy * count;
        float movement = old ? std::abs(row[index] - old[index]) : 0.f;
        float value = unit((row[index] - .5f) * (.5f + 3 * contrast) + .5f);
        float delta = std::abs(value - previous);
        float test = mode == 1 ? value : mode == 2 ? movement : delta;
        test = unit(test + motion * movement);
        if (test < threshold * .8f || test == 0)
            armed = true;
        hold = std::max(0.f, hold - dt);
        if (armed && test > threshold && hold == 0) {
            static constexpr int minor[] = {0, 2, 3, 5, 7, 8, 10};
            const float safeRange = std::isfinite(range) ? std::max(0.f, range) : 0.f;
            int step = std::max(0, int(unit(.75f * value + .25f * (1 - y)) * safeRange * 21));
            out.octaves = scale == 0   ? (2 + minor[step % 7] + 12 * (step / 7)) / 12.f - 1
                          : scale == 1 ? std::round(value * range * 36) / 12 - 1
                                       : value * range * 3 - 1;
            out.velocity = value;
            out.pan = (x * 2 - 1) * spread;
            hold = .001f;
            armed = false;
        }
        out.trigger = hold > 0;
        out.audio += (value * 2 - 1 - out.audio) * std::min(1.f, dt / (.00001f + .004f * smooth));
        out.density += (float(out.trigger) - out.density) * std::min(1.f, dt * 10);
        previous = value;
        return out;
    }
};

struct Dust {
    struct Out {
        Stereo audio;
        float click, pip;
    };
    Random rng;
    double wait = 0, phase = 0;
    float env = 0, pan = 0, freq = 0, impulse = 0;
    Out process(float dt, const Controls& c, int mode, int grid, bool external, bool trigger, float pitch,
                float velocity) {
        auto [density, order, matter, scale, entropy, gravity, space, level] = c;
        if (!external)
            wait -= dt;
        if (external ? trigger : wait <= 0 && density > 0) {
            float period = 1.f / (.4f + 36 * density * density);
            float tick = grid == 0 ? .125f : grid == 1 ? .25f : .0625f;
            wait = (1 - order) * period * (.1f + 1.8f * rng.next()) +
                   order * std::max(1.f, std::round(period / tick)) * tick;
            pan = (rng.next() * 2 - 1) * space;
            freq = std::min(
                .44f / dt, 261.6256f * std::exp2(std::clamp(
                                           pitch + entropy * (rng.next() * 4 - 2) - gravity * 2, -7.f, 7.f)));
            phase = 0;
            env = unit(velocity);
            impulse = env;
        }
        phase += freq * dt;
        phase -= std::floor(phase);
        float pip = env * float(std::sin(phase * 6.28318530718));
        float click = impulse;
        impulse = 0;
        float noise = (rng.next() * 2 - 1) * env;
        float voice = mode == 0   ? click * (1 - matter) + pip * matter
                      : mode == 1 ? noise * (1 - matter) + pip * matter
                                  : noise * matter + click * (1 - matter);
        env *= std::max(0.f, 1 - dt / (.00035f + .16f * scale * scale));
        if (env < 1e-7f)
            env = 0;
        return {
            {level * voice * (1 - pan) * .5f, level * voice * (1 + pan) * .5f}, click * level, pip * level};
    }
};

struct Decay {
    Memory<524288> buffer;
    Stereo dark;
    double phase = 0;
    void reset() {
        buffer.clear();
        dark = {};
        phase = 0;
    }
    Stereo process(float dt, const Controls& c, int mode, int heads, Stereo input, bool frozen, Stereo& wet) {
        input = {std::isfinite(input.l) ? input.l : 0.f, std::isfinite(input.r) ? input.r : 0.f};
        auto [memory, regen, wear, scatter, reverse, pitch, damping, mix] = c;
        float delay = (.025f + memory * .48f) / dt;
        float rate = std::exp2(pitch * 2 - 1);
        phase += dt * 4;
        phase -= std::floor(phase);
        wet = {};
        for (int h = 0; h < heads; h++) {
            float speed = (h + .5f <= reverse * heads ? -rate : rate);
            float base = delay * (1 + h * (.38f + scatter * .62f));
            // Two overlapping read windows keep the moving tap continuous at wrap.
            for (int j = 0; j < 2; j++) {
                double u = phase + .5 * j + .17 * h;
                u -= std::floor(u);
                float weight = 1 - std::abs(float(2 * u - 1));
                float age = base + float(u) * ((frozen ? 0.f : 1.f) - speed) * (.25f / dt);
                if (age < 1)
                    age += std::ceil((1 - age) / base) * base;
                wet = wet + buffer.read(age) * (weight / heads);
            }
        }
        float alpha = std::min(1.f, dt * (300 + 44000 * (1 - damping) * (1 - wear)));
        dark = dark * (1 - alpha) + wet * alpha;
        Stereo feedback = dark;
        if (mode)
            std::swap(feedback.l, feedback.r);
        if (!frozen)
            buffer.push((input + feedback * (regen * .98f * (1 - .5f * wear))).bounded());
        return input * (1 - mix) + wet * mix;
    }
};

struct Corrupt {
    Memory<262144> history;
    Random rng;
    int left = 0, duration = 1, period = 1, offset = 0;
    float wait = 0;
    bool blankImage = false;
    bool active = false, back = false, freeze = false;
    void reset() {
        history.clear();
        left = 0;
        wait = 0;
        active = false;
        blankImage = false;
        rng = {};
    }
    Stereo process(float dt, const Controls& c, int mode, int division, Stereo input, bool clocked,
                   bool pulse) {
        auto [chance, length, repeat, reverse, jitter, bits, hold, mix] = c;
        if (!clocked)
            wait -= dt;
        if (clocked ? pulse : wait <= 0) {
            wait = (.125f * (1 << division)) * (1 + jitter * (rng.next() - .5f));
            if (rng.next() < chance) {
                left = duration = std::max(1, int((.005f + .42f * length) / dt));
                period = std::max(1, int(duration * (1 - .96f * repeat)));
                offset = int(jitter * rng.next() * .04f / dt);
                back = mode == 2 || rng.next() < reverse;
                freeze = rng.next() < hold;
            }
        }
        active = left > 0;
        blankImage = active && mix > 0;
        Stereo wet = input;
        if (active) {
            int t = duration - left--;
            int pos = freeze ? 0 : t % period;
            if (mode == 0)
                wet = {};
            else if (mode == 3) {
                float levels = std::exp2(1 + bits * 13);
                wet = {std::round(input.l * levels) / levels, std::round(input.r * levels) / levels};
            } else
                wet = history.read(float(t + offset + (back ? 1 + pos : period - pos)));
        }
        history.push(input);
        return input * (1 - mix) + wet * mix;
    }
};
} // namespace particles
