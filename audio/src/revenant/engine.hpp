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
struct Window {
    float pivot, mix, curve;
    int index;
    void set(float shape, float skew, float curvature) {
        pivot = .5f + .0045f * skew;
        float u = unit(shape * .01f) * 5;
        index = std::min(4, int(u));
        mix = u - index;
        curve = curvature * .01f;
    }
    float operator()(float p) const {
        float t = p < pivot ? .5f * p / pivot : 1 - .5f * (1 - p) / (1 - pivot);
        float tri = 1 - std::abs(2 * t - 1);
        auto smooth = [](float x) { return x * x * (3 - 2 * x); };
        if (index == 2 && mix == 0.f && curve == 0.f)
            return unit(std::min(p, 1 - p) * 64) * smooth(tri);
        float a;
        switch (index) {
        case 0: a = lerp((1 - t) * (1 - t), tri, mix); break;
        case 1: a = lerp(tri, smooth(tri), mix); break;
        case 2: a = lerp(smooth(tri), unit(tri * 5), mix); break;
        default:
            float twin = smooth(1 - std::abs(2 * tri - 1));
            a = index == 3 ? lerp(unit(tri * 5), twin, mix) : lerp(twin, t * t, mix);
        }
        return unit(std::min(p, 1 - p) * 64) * (a + curve * a * (1 - a));
    }
};
inline float window(float p, float shape, float skew, float curve) {
    Window w;
    w.set(shape, skew, curve);
    return w(p);
}

// Count host samples exactly. A connected, stopped clock holds the last tempo.
struct GrainClock {
    uint64_t frame = 0, last = 0, period = 0, beat = 0;
    bool seen = false;
    bool tick(bool connected, bool edge, float rate) {
        if (!connected) {
            *this = {};
            return false;
        }
        ++frame;
        if (!edge || (seen && frame - last <= uint64_t(rate * .001f)))
            return false;
        if (seen) {
            const auto measured = frame - last;
            beat = period ? beat + 1 : 0;
            // Keep the nominal tempo for one-sample quantization jitter.
            if (!period || measured + 1 < period || measured > period + 1)
                period = measured;
        }
        last = frame;
        seen = true;
        return true;
    }
    // Call before advancing phase. Use 24 ticks per quarter so all
    // supported triplets and dotted divisions have integer durations.
    double sync(double& phase, int ticks, double ratio, float rate, bool anchor) const {
        const double hz = ratio * 24 * rate / (period * ticks);
        const double step = std::clamp(hz, .5, 500.) / rate;
        if (anchor && ratio == 1 && hz >= .5 && hz <= 500) {
            auto remainder = beat * 24 % ticks;
            // If a slightly late edge follows an already emitted downbeat,
            // align the next cycle without firing the same grain twice.
            const bool alreadyStarted = beat && phase < .05;
            phase = (remainder ? double(remainder) / ticks : (alreadyStarted ? 0. : 1.)) - step;
        }
        return step;
    }
};

enum Quality { Linear, Cubic, Sinc };
// A normalized 32-tap Hann-windowed sinc. Quantize cutoff upward in
// playback speed so the low-pass corner stays at or below output Nyquist.
struct Kernel {
    static constexpr int bands = 33, phases = 64, taps = 32;
    float weights[bands][phases + 1][taps];
    Kernel() {
        for (int b = 0; b < bands; ++b) {
            double cutoff = std::exp2(-b / 8.);
            for (int f = 0; f <= phases; ++f) {
                auto& row = weights[b][f];
                double sum = 0;
                for (int j = 0; j < taps; ++j) {
                    double x = j - 15 - double(f) / phases;
                    double a = 3.141592653589793 * x;
                    row[j] = float((a == 0 ? cutoff : std::sin(a * cutoff) / a) *
                                   (.5 + .5 * std::cos(a / 16)));
                    sum += row[j];
                }
                for (auto& w : row)
                    w /= sum;
            }
        }
    }
};
inline const Kernel kernel{};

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
    int layer = 0, life = 0, total = 0, band = 0;
    uint64_t due = 0;
    Window envelope{};
    double source = 0;
    Stereo lastWet, lastPre;
    float invDuration = 1;
    int quality = Linear;
    bool operator<(const Grain& other) const {
        return due > other.due || (due == other.due && serial > other.serial);
    }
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
    Grain voices[capacity], pending[capacity * 2];
    int queued = 0, quality = Linear;
    uint64_t frame = 0;
    Stereo tail[layers]{}, preTail[layers]{};
    float tailRelease = 0;
    int tailFrames = 0;
    double increment = 0;
    Stereo low[layers]{}, dc[layers]{};
    float dampCoeff = 1, dcCoeff = 0, level = 1, env = 0, release = 0;
    Engine() {
        for (int i = 0; i < Count; i++)
            control[i] = specs[i].initial;
    }
    void prepare(float rate) {
        sr = std::max(8000.f, rate);
        len = int(sr * 2) + 4;
        for (auto &r : ring)
            r.assign(len, {});
        snapshot.assign(len, {});
        head = active = copied = queued = 0;
        frame = 0;
        tailFrames = 0;
        increment = 0;
        tailRelease = std::exp(-4000.f / sr);
        held = false;
        phase = 1;
        env = 0;
        randomValue = 0;
        for (int i = 0; i < layers; i++) {
            tail[i] = preTail[i] = {};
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
    double advance(double pos, double step) const {
        pos += step;
        if (pos < 0) {
            // Materialize the rounded sum before comparing. Fast-math can
            // otherwise simplify (pos + len >= len) to (pos >= 0).
            volatile double wrapped = pos + len;
            return wrapped >= len ? 0. : wrapped;
        }
        return pos >= len ? pos - len : pos;
    }
    int wrap(int p) const { return p >= len ? p - len : p < 0 ? p + len : p; }
    Stereo read(int k, int i) const {
        if (k == 0 && held && wrap(i - heldStart) < copied)
            return snapshot[i];
        return ring[k][i];
    }
    Stereo sample(const Grain& g) const {
        int i = int(g.pos), k = g.layer;
        float t = float(g.pos - i);
        if (g.quality == Sinc) {
            float f = t * Kernel::phases;
            int n = std::min(int(f), Kernel::phases - 1);
            const auto& table = kernel.weights[g.band];
            Stereo sum;
            if (i >= 15 && i + 16 < len && (k || !held || copied >= len)) {
                const Stereo* taps = (k == 0 && held ? snapshot : ring[k]).data() + (i - 15);
                for (int j = 0; j < Kernel::taps; ++j)
                    sum = sum + taps[j] * lerp(table[n][j], table[n + 1][j], f - n);
                return sum;
            }
            for (int j = 0; j < Kernel::taps; ++j)
                sum = sum + read(k, wrap(i - 15 + j)) * lerp(table[n][j], table[n + 1][j], f - n);
            return sum;
        }
        Stereo a = read(k, i), b = read(k, wrap(i + 1));
        if (g.quality == Linear)
            return blend(a, b, t);
        Stereo m = read(k, wrap(i - 1)), c = read(k, wrap(i + 2));
        Stereo slope = (b - m) * .5f, end = (c - a) * .5f;
        Stereo d = b - a;
        return a + (slope + (d * 3 - slope * 2 - end + (slope + end - d * 2) * t) * t) * t;
    }

    // Never evict a younger generation for an older echo. Fade the displaced
    // sample to zero with a short, bounded per-layer de-click accumulator.
    bool start(const Grain& g) {
        if (active < capacity) {
            voices[active++] = g;
            return true;
        }
        int victim = -1;
        for (int i = 0; i < active; ++i) {
            const auto& v = voices[i];
            if (v.layer < g.layer || v.serial >= g.serial)
                continue;
            // Give newly attacked voices time to become audible. Within
            // each generation prefer a quiet voice outside that attack.
            auto cost = [this](const Grain& x) {
                return x.lastWet.peak() + (frame - x.due < uint64_t(sr * .01f) ? 1000.f : 0.f);
            };
            if (victim < 0 || v.layer > voices[victim].layer ||
                (v.layer == voices[victim].layer && cost(v) < cost(voices[victim])))
                victim = i;
        }
        if (victim < 0)
            return false;
        auto& old = voices[victim];
        tail[old.layer] = tail[old.layer] + old.lastWet;
        preTail[old.layer] = preTail[old.layer] + old.lastPre;
        tailFrames = int(.005f * sr);
        old = g;
        return true;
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
        for (int k = 0; k < layers; k++) {
            if (k && v[Feedback] <= 0)
                break;
            Grain g;
            g.quality = quality;
            g.layer = k;
            g.serial = serial;
            g.life = g.total = int(std::clamp(size, .002f * sr, 2 * sr));
            float delta = evolution * k;
            float st = k == 0 ? pitch : v[DPitch] * evolution;
            g.rate = std::exp2(std::clamp(st, -48.f, 48.f) / 12) * (backwards ? -1 : 1);
            if (quality == Sinc)
                g.band = std::clamp(int(std::ceil(8 * std::log2(std::abs(g.rate)))), 0, Kernel::bands - 1);
            const int pad = quality == Sinc ? 17 : 2;
            if (held && !k) {
                // A frozen reader may circle the snapshot any number of times.
                g.pos = heldStart - double(lerp(float(std::min(g.total, len - pad)), float(len - pad), offset));
            } else {
                float travel = backwards ? std::max(2.f, 1 - g.rate) : std::abs(1 - g.rate);
                if (travel > 0)
                    g.total = std::min(g.total, int((len - 2 * pad) / std::max(.01f, travel)));
                if (k && e.manual) {
                    delay += previous;
                    // The preceding layer starts at this group's original time
                    // plus its cumulative delay. Stay inside its written span.
                    g.total = std::min(g.total, std::max(2, int(previous / std::max(1.f, std::abs(g.rate)))));
                    g.pos = wrap(head + (delay - previous) % len) + (backwards ? previous - 1 : 0);
                } else {
                    float lo = pad + std::max(0.f, g.rate - 1) * g.total;
                    float hi = std::max(lo, len - pad - (backwards ? travel : std::max(0.f, 1 - g.rate)) * g.total);
                    g.pos = head - double(lerp(std::clamp(float(g.total), lo, hi), hi, k ? 0 : offset));
                }
            }
            if (g.pos < 0) g.pos += len;
            if (g.pos >= len) g.pos -= len;
            g.source = g.pos;
            g.total = std::max(2, g.total);
            g.life = g.total;
            g.invDuration = 1.f / (g.total - 1);
            g.due = frame + delay;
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
            g.envelope.set(g.shape, g.skew, g.curve);
            if (delay) {
                if (queued == int(std::size(pending)))
                    break;
                pending[queued++] = g;
                std::push_heap(pending, pending + queued);
            } else if (!start(g))
                break;
            size *= 1 + evolution * .01f * v[DSize];
        }
    }
    Result tick(const Event &e) {
        Result out;
        if (e.reset) {
            active = queued = tailFrames = 0;
            for (int k = 0; k < layers; ++k)
                tail[k] = preTail[k] = {};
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
            phase += increment > 0 ? increment : double(control[Density]) / sr;
        if (e.strike || (!e.manual && phase >= 1 - 1e-10)) {
            if (!e.manual && phase >= 1 - 1e-10)
                phase = std::max(0., phase - std::floor(phase + 1e-10));
            spawn(e);
            out.grain = true;
        }
        while (queued && pending[0].due <= frame) {
            std::pop_heap(pending, pending + queued);
            start(pending[--queued]);
        }
        ++frame;
        Stereo wet[layers]{}, pre[layers]{};
        if (tailFrames > 0) {
            float fade = --tailFrames ? tailRelease : 0.f;
            for (int k = 0; k < layers; ++k) {
                wet[k] = tail[k] = tail[k] * fade;
                pre[k] = preTail[k] = preTail[k] * fade;
            }
        }
        uint64_t newest = 0;
        for (int i = 0; i < active;) {
            auto &g = voices[i];
            int k = g.layer;
            Stereo raw = sample(g);
            float p = g.life == g.total ? 0.f : 1 - (g.life - 1) * g.invDuration;
            float w = g.envelope(p) * g.gain;
            // Keep POS, SCAT and direction, but read at unity pitch before pan.
            Stereo source = raw;
            if (std::abs(g.rate) != 1.f) {
                int a = int(g.source);
                source = blend(read(k, a), read(k, wrap(a + 1)), float(g.source - a));
                g.source = advance(g.source, g.rate < 0 ? -1 : 1);
            }
            g.lastPre = source * w;
            g.lastWet = Stereo{raw.l * g.left, raw.r * g.right} * w;
            pre[k] = pre[k] + g.lastPre;
            wet[k] = wet[k] + g.lastWet;
            if (!k && g.serial > newest) {
                out.phase = p * 10;
                newest = g.serial;
            }
            g.pos = advance(g.pos, g.rate);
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
        const float feedback = control[Feedback] * control[Decay] * .0001f;
        for (int k = 0; k < layers - 1; k++) {
            Stereo src = blend(pre[k], wet[k], control[Route] * .01f);
            if (e.returned)
                src = blend(src, k ? Stereo{} : e.ret, control[Insert] * .01f);
            low[k] = blend(low[k], src, dampCoeff);
            dc[k] = blend(dc[k], low[k], dcCoeff);
            ring[k + 1][head] = feedback > 0 ? bounded((low[k] - dc[k]) * feedback) : Stereo{};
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
