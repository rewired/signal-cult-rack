#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace revenant {
enum Control {
    Size,
    Density,
    Position,
    Scatter,
    Pitch,
    Detune,
    Reverse,
    Spread,
    Shape,
    Skew,
    Curve,
    Feedback,
    Route,
    Insert,
    Damp,
    Width,
    Evolve,
    DPitch,
    DSize,
    DShape,
    DPan,
    Decay,
    Level,
    Mix,
    Count
};
struct Spec {
    const char *name, *label, *unit;
    float low, high, initial;
    bool exponential = false;
    float value(float t) const {
        return exponential ? low * std::pow(high / low, t) : low + (high - low) * t;
    }
    float norm(float v) const {
        return exponential ? std::log(v / low) / std::log(high / low) : (v - low) / (high - low);
    }
};
constexpr Spec specs[] = {{"Grain size", "SIZE", " ms", 2, 2000, 128, true},
                          {"Density", "DENS", " Hz", .5f, 500, 12, true},
                          {"Read position", "POS", "%", 0, 100, 0},
                          {"Position scatter", "SCAT", "%", 0, 100, 0},
                          {"Pitch", "PITCH", " st", -36, 36, 0},
                          {"Random detune", "DETUNE", " ct", 0, 1200, 0},
                          {"Reverse probability", "REV", "%", 0, 100, 0},
                          {"Pan spread", "SPREAD", "%", 0, 100, 25},
                          {"Window shape", "SHAPE", "%", 0, 100, 40},
                          {"Window skew", "SKEW", "%", -100, 100, 0},
                          {"Window curvature", "CURVE", "%", -100, 100, 0},
                          {"Feedback", "FDBK", "%", 0, 110, 42},
                          {"Source to processed feedback", "ROUTE", "%", 0, 100, 75},
                          {"External return", "INSERT", "%", 0, 100, 0},
                          {"Feedback damping", "DAMP", "%", 0, 100, 25},
                          {"Stereo width", "WIDTH", "%", 0, 200, 100},
                          {"Evolution depth", "EVOLVE", "%", 0, 100, 50},
                          {"Pitch step", "ΔPITCH", " st", -12, 12, 0},
                          {"Size step", "ΔSIZE", "%", -75, 100, -10},
                          {"Window step", "ΔSHAPE", "%", -100, 100, 5},
                          {"Alternating pan step", "ΔPAN", "%", -100, 100, 15},
                          {"Generation retention", "DECAY", "%", 0, 100, 85},
                          {"Wet level", "LEVEL", " dB", -60, 12, 0},
                          {"Dry/wet", "MIX", "%", 0, 100, 50}};
static_assert(std::size(specs) == Count);
inline float unit(float x) { return std::clamp(x, 0.f, 1.f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
struct Stereo {
    float l = 0, r = 0;
    Stereo operator+(Stereo b) const { return {l + b.l, r + b.r}; }
    Stereo operator-(Stereo b) const { return {l - b.l, r - b.r}; }
    Stereo operator*(float v) const { return {l * v, r * v}; }
    float peak() const { return std::max(std::abs(l), std::abs(r)); }
};
inline Stereo blend(Stereo a, Stereo b, float t) { return a + (b - a) * t; }
inline float clean(float x) { return std::isfinite(x) ? std::clamp(x, -100.f, 100.f) : 0.f; }
inline float limit(float x) {
    float m = std::max(0.f, std::abs(x) - 6);
    return std::copysign(std::min(std::abs(x), 6.f) + 4 * m / (4 + m), x);
}
inline Stereo bounded(Stereo x) { return {limit(x.l), limit(x.r)}; }

// Two short fades keep the endpoints silent even at the asymmetric extremes.
inline float window(float p, float shape, float skew, float curve) {
    float pivot = .5f + .0045f * skew;
    float t = p < pivot ? .5f * p / pivot : 1 - .5f * (1 - p) / (1 - pivot);
    float tri = 1 - std::abs(2 * t - 1);
    float bell = tri * tri * (3 - 2 * tri);
    float d = 1 - std::abs(2 * tri - 1);
    float w[] = {(1 - t) * (1 - t), tri, bell, unit(tri * 5), d * d * (3 - 2 * d), t * t};
    float u = unit(shape * .01f) * 5;
    int i = std::min(4, int(u));
    float a = lerp(w[i], w[i + 1], u - i);
    return unit(std::min(p, 1 - p) * 64) * (a + curve * .01f * a * (1 - a));
}
struct Event {
    Stereo input, ret;
    bool returned = false, freeze = false, capture = false, strike = false, manual = false, reset = false;
    float octave = 0;
};
struct Result {
    Stereo main, send;
    float env = 0, phase = 0, age = 0, random = 0;
    bool grain = false;
};
struct Grain {
    int layer = 0, life = 0, total = 0, wait = 0;
    uint64_t serial = 0;
    double pos = 0;
    float rate = 1, shape = 0, skew = 0, curve = 0, left = 1, right = 1, gain = 1;
};
struct Engine {
    static constexpr int layers = 8, capacity = 128;
    float sr = 48000, control[Count]{}, energy[layers]{}, randomValue = 0;
    int len = 0, head = 0, heldStart = 0, copied = 0, active = 0;
    bool held = false;
    uint32_t seed = 253113;
    uint64_t serial = 0;
    double phase = 1;
    std::vector<Stereo> ring[layers], snapshot;
    Grain voices[capacity];
    Stereo low[layers]{}, dc[layers]{};
    float dampCoeff = 1, dcCoeff = 0, level = 1, env = 0, release = 0;
    Engine() {
        for (int i = 0; i < Count; i++)
            control[i] = specs[i].initial;
    }
    void prepare(float rate) {
        sr = rate;
        len = int(rate * 2) + 4;
        for (auto &r : ring)
            r.assign(len, {});
        snapshot.assign(len, {});
        head = active = copied = 0;
        held = false;
        phase = 1;
        env = 0;
        randomValue = 0;
        for (int i = 0; i < layers; i++) {
            energy[i] = 0;
            low[i] = dc[i] = {};
        }
        dcCoeff = 1 - std::exp(-62.832f / sr);
        release = std::exp(-20.f / sr);
        update();
    }
    void update() {
        dampCoeff = 1 - std::exp(-125664.f * std::exp2(-control[Damp] * .08f) / sr);
        level = std::exp2(control[Level] / 6.0206f);
    }
    float noise() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return (seed >> 8) * (1.f / 8388608) - 1;
    }
    int wrap(int p) const { return p >= len ? p - len : p < 0 ? p + len : p; }
    Stereo read(int k, int i) const {
        if (k == 0 && held && wrap(i - heldStart) < copied)
            return snapshot[i];
        return ring[k][i];
    }
    void spawn(const Event &e) {
        float *v = control;
        float size = v[Size] * .001f * sr;
        float offset = unit((v[Position] + noise() * v[Scatter]) * .01f);
        float pitch = v[Pitch] + 12 * e.octave + .01f * v[Detune] * noise();
        bool backwards = (noise() + 1) * 50 < v[Reverse];
        float pan = noise() * v[Spread] * .01f;
        randomValue = noise() * 5;
        float evolution = .01f * v[Evolve];
        int delay = 0, previous = 0;
        ++serial;
        for (int k = 0; k < layers && active < capacity; k++) {
            if (k && v[Feedback] <= 0)
                break;
            Grain &g = voices[active++];
            g.layer = k;
            g.serial = serial;
            g.life = g.total = int(std::clamp(size, .002f * sr, 2 * sr));
            float delta = evolution * k;
            float st = k == 0 ? pitch : v[DPitch] * evolution;
            g.rate = std::exp2(std::clamp(st, -48.f, 48.f) / 12) * (backwards ? -1 : 1);
            // Keep the moving reader behind the write head. At high ratios the
            // grain is shortened before it could overtake the live input.
            float travel = std::abs(1 - g.rate);
            int origin = k == 0 && held ? heldStart : head;
            if (!(held && k == 0) && travel > 0)
                g.life = g.total = std::min(g.total, int((len - 4) / std::max(.01f, travel)));
            float minLag = 2 + std::max(0.f, g.rate - 1) * g.total;
            float maxLag = len - 2 - std::max(0.f, 1 - g.rate) * g.total;
            float lag = lerp(std::clamp(float(g.total), minLag, maxLag), maxLag, k ? 0 : offset);
            if (held && !k)
                lag = lerp(float(g.total), float(len - 2), offset);
            // A lone STRIKE must hear its own descendants. Schedule each reader
            // relative to the preceding layer instead of waiting for a second trigger.
            if (k && e.manual) {
                delay += previous;
                float start = backwards ? std::max(0, previous - 1) : 0;
                g.pos = wrap(head + (delay - previous) % len) + start;
                if (g.pos >= len)
                    g.pos -= len;
            } else {
                g.pos = double(origin) - lag;
                if (g.pos < 0)
                    g.pos += len;
            }
            g.wait = delay;
            previous = g.total;
            g.shape = std::clamp(v[Shape] + delta * v[DShape], 0.f, 100.f);
            g.skew = v[Skew];
            g.curve = v[Curve];
            float p = std::clamp(pan + (k % 2 ? 1 : -1) * delta * v[DPan] * .01f, -1.f, 1.f);
            g.left = std::sqrt(1 - p);
            g.right = std::sqrt(1 + p);
            g.gain =
                1 /
                std::sqrt(std::max(
                    1.f,
                    (e.manual ? 1.f : std::min(v[Density] * g.total / sr, float(capacity / layers))) * .4f));
            size *= 1 + evolution * .01f * v[DSize];
        }
    }
    Result tick(const Event &e) {
        Result out;
        if (e.reset) {
            active = 0;
            phase = 1;
            seed = 253113;
            env = 0;
        }
        if (e.capture || e.freeze != held) {
            held = e.freeze;
            heldStart = head;
            copied = 0;
        }
        // Copy the frozen image lazily, one cell before each overwrite. Capture
        // remains constant-time even if repeated before the first copy finishes.
        if (held && copied < len) {
            snapshot[head] = ring[0][head];
            ++copied;
        }
        ring[0][head] = e.input;
        if (!e.manual)
            phase += control[Density] / sr;
        if (e.strike || (!e.manual && phase >= 1)) {
            if (!e.manual && phase >= 1)
                phase -= std::floor(phase);
            if (active < capacity) {
                spawn(e);
                out.grain = true;
            }
        }
        Stereo wet[layers]{}, pre[layers]{};
        uint64_t newest = 0;
        for (int i = 0; i < active;) {
            auto &g = voices[i];
            if (g.wait > 0) {
                --g.wait;
                ++i;
                continue;
            }
            int k = g.layer;
            int a = int(g.pos);
            Stereo raw = blend(read(k, a), read(k, wrap(a + 1)), g.pos - a);
            float p = 1 - float(g.life - 1) / (g.total - 1);
            float w = window(p, g.shape, g.skew, g.curve) * g.gain;
            pre[k] = pre[k] + read(k, wrap(head - g.total)) * w;
            wet[k] = wet[k] + Stereo{raw.l * g.left, raw.r * g.right} * w;
            if (!k && g.serial > newest) {
                out.phase = p * 10;
                newest = g.serial;
            }
            g.pos += g.rate;
            if (g.pos >= len)
                g.pos -= len;
            if (g.pos < 0)
                g.pos += len;
            if (--g.life == 0)
                voices[i] = voices[--active];
            else
                ++i;
        }
        float sum = 0, moment = 0;
        Stereo mix;
        for (int k = 0; k < layers; k++) {
            mix = mix + wet[k];
            energy[k] = std::max(wet[k].peak(), energy[k] * release);
            moment += energy[k] * k;
            sum += energy[k];
        }
        out.send = bounded(mix);
        for (int k = 0; k < layers - 1; k++) {
            Stereo src = blend(pre[k], wet[k], control[Route] * .01f);
            if (e.returned)
                src = blend(src, k ? Stereo{} : e.ret, control[Insert] * .01f);
            low[k] = blend(low[k], src, dampCoeff);
            dc[k] = blend(dc[k], low[k], dcCoeff);
            ring[k + 1][head] = bounded((low[k] - dc[k]) * (control[Feedback] * control[Decay] * .0001f));
        }
        head = wrap(head + 1);
        float mid = (mix.l + mix.r) * .5f, side = (mix.l - mix.r) * control[Width] * .005f;
        Stereo wetOut = bounded(Stereo{mid + side, mid - side} * level);
        out.main = blend(e.input, wetOut, control[Mix] * .01f);
        env = std::max(wetOut.peak(), env * release);
        out.env = env;
        out.age = sum > .0001f ? 10 * moment / (7 * sum) : 0;
        out.random = randomValue;
        return out;
    }
};
} // namespace revenant
