#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tape {
struct Stereo {
    float l = 0, r = 0;
    Stereo operator+(Stereo b) const { return {l + b.l, r + b.r}; }
    Stereo operator*(float f) const { return {l * f, r * f}; }
};
enum Control { Length, Speed, Spacing, Wow, Head1, Head2, Head3, Feedback, Drive, Wear, Loop, Mix, Count };
inline constexpr const char *names[] = {"Length", "Speed",    "Spacing", "Wow",  "Head 1", "Head 2",
                                        "Head 3", "Feedback", "Drive",   "Wear", "Loop",   "Mix"};
using Controls = std::array<float, Count>;
inline constexpr Controls defaults{3.f / 11, .5f, .225f, .08f, .75f, .45f, .3f, .38f, .12f, .25f, .42f, .42f};
using HeadPositions = std::array<float, 3>;
inline constexpr HeadPositions regular{1, 2, 3};
struct Transport {
    bool play, record, dub, reverse, home, erase;
};
struct Output {
    Stereo mix, loop, echo;
    bool end = false;
};
inline float unit(float x) { return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f; }
inline float clean(float x) { return std::isfinite(x) ? std::clamp(x, -4.f, 4.f) : 0.f; }

struct Model {
    bool magnetic = true, heads = true, motor = true;
};

// Reversible magnetization plus a pinned component relaxing with field
// travel (not elapsed time). Use the exact exponential for a locally
// linear equilibrium curve. At a held field the domains keep their state.
struct Domains {
    float h = 0, equilibrium = 0, pinned = 0;
    float advance(float field) {
        float target = std::tanh(field);
        float travel = std::abs(field - h) / .12f;
        float decay = std::exp(-travel);
        float slope = travel < .001f ? 1 - .5f * travel : (1 - decay) / travel;
        pinned = target + decay * (pinned - equilibrium) - slope * (target - equilibrium);
        equilibrium = target;
        h = field;
        return .72f * target + .28f * pinned;
    }
};

struct Magnet {
    Domains domains;
    // Polyphase 15-tap half-band interpolation and decimation at 2x.
    // The symmetric odd taps have a combined DC gain of one half.
    float history[8]{}, mid[8]{}, even[5]{}, dc = 0;
    static float side(const float *x) {
        return .30609410f * (x[3] + x[4]) - .06866900f * (x[2] + x[5]) + .01624009f * (x[1] + x[6]) -
               .00366518f * (x[0] + x[7]);
    }
    float write(float x, float dcRate) {
        for (int i = 7; i > 0; --i) {
            history[i] = history[i - 1];
            mid[i] = mid[i - 1];
        }
        history[0] = x;
        mid[0] = domains.advance(2 * side(history));
        for (int i = 4; i > 0; --i)
            even[i] = even[i - 1];
        even[0] = domains.advance(history[3]);
        // Both branches must be centered at n-7 (3.5 + 3.5 samples).
        float y = .5f * even[4] + side(mid);
        dc += dcRate * (y - dc);
        return (y - dc) * 1.007f;
    }
};

// One mechanical speed trajectory for all four stereo reads. Interpolate
// between bounded, reproducible deviations at two mechanical time scales.
struct Motor {
    struct Drift {
        double phase = 0;
        float from = 0, to = 0;
        float next(double step, uint32_t &seed) {
            phase += step;
            if (phase >= 1) {
                phase -= 1;
                from = to;
                seed = 1664525u * seed + 1013904223u;
                to = float(seed >> 8) * (2.f / 16777215.f) - 1;
            }
            float t = float(phase);
            return from + (to - from) * t * t * (3 - 2 * t);
        }
    } slow, fast;
    uint32_t seed = 0x91ef3ba5u;
    float deviation(float sr) {
        return .016f * slow.next(2.7 / sr, seed) + .005f * fast.next(38. / sr, seed);
    }
};

// Approximate gap and separation losses below the first gap null by
// two poles. The wavelength is tape velocity / frequency. At 7.5 ips
// and 4 um gap, the first null is near 47.6 kHz. A narrow low-frequency
// rise follows the effective head length. Coefficients are shared, states
// are independent for each physical read position.
struct Replay {
    Stereo gap{}, contact{}, bass{}, sub{};
    struct Coefficients {
        float gap, contact, bass, sub;
        Coefficients(float sr, float speed, float wear) {
            float velocity = .1905f * speed;
            auto pole = [&](float hz) { return 1.f - std::exp(-6.2831853f * hz / sr); };
            gap = pole(.443f * velocity / 4.e-6f);
            contact = pole(velocity / (6.2831853f * (.85e-6f + wear * 2.7e-6f)));
            bass = pole(velocity / .0015f);
            sub = pole(velocity / .0045f);
        }
    };
    Stereo read(Stereo x, const Coefficients &c) {
        gap = gap * (1 - c.gap) + x * c.gap;
        contact = contact * (1 - c.contact) + gap * c.contact;
        bass = bass * (1 - c.bass) + contact * c.bass;
        sub = sub * (1 - c.sub) + contact * c.sub;
        return contact + (bass + sub * (-1.f)) * .25f;
    }
};

// The two strips share a material model but never share filter or domain state.
struct RecordStage {
    Magnet magL, magR;
    Stereo filtered{};
    Stereo write(Stereo source, const Controls &c, float sr, float recordBlend) {
        float tone = 1 - c[Wear];
        float alpha = 1 - std::exp(-6.2831853f * (500 + 18500 * tone * tone) / sr);
        filtered = filtered * (1 - alpha) + source * alpha;
        float gain = 1 + 3 * c[Drive];
        Stereo field = filtered * gain;
        Stereo next{};
        if (recordBlend > 0) {
            float dcRate = 50.26548f / sr;
            next = Stereo{magL.write(field.l, dcRate), magR.write(field.r, dcRate)} * recordBlend;
        } else {
            magL = {};
            magR = {};
        }
        if (recordBlend < 1)
            next = next + Stereo{std::tanh(field.l), std::tanh(field.r)} * (1 - recordBlend);
        return next;
    }
};

enum class EchoSource { Live, Tape, Both };
inline float timeScale(float value) { return std::exp2(2 * value - 1); }

// History independent of recorder length. The echo strip always moves forward.
// Fractional transport accounts for wow and flutter, including during feedback.
class EchoStrip {
    std::vector<Stereo> data;
    int cursor = 0, filled = 0;
    double fraction = 0;
    Stereo previous{};
    Stereo at(int age) const {
        if (age < 1 || age > filled)
            return {};
        int i = cursor - age;
        return data[i < 0 ? i + int(data.size()) : i];
    }
  public:
    RecordStage stage;
    std::array<Replay, 3> heads{};
    EchoStrip() : data(16 * 48000 + 4) {}
    void prepare(int sr) { data.resize(16 * sr + 4); }
    int capacity() const { return int(data.size()) - 4; }
    void clear() {
        cursor = filled = 0;
        fraction = 0;
        previous = {};
        stage = {};
        heads = {};
    }
    Stereo read(double delay) const {
        double age = delay - fraction;
        int n = int(age);
        float f = float(age - n);
        return at(n) * (1 - f) + at(n + 1) * f;
    }
    void push(Stereo sample, float motion) {
        double start = fraction;
        fraction += motion;
        while (fraction >= 1) {
            float t = float((1 - start) / motion);
            data[cursor] = previous * (1 - t) + sample * t;
            if (++cursor == int(data.size()))
                cursor = 0;
            filled = std::min(int(data.size()), filled + 1);
            fraction -= 1;
            start -= 1;
        }
        previous = sample;
    }
};

class Deck {
    struct Cell {
        Stereo audio;
        uint32_t generation = 0;
    };
    std::vector<Cell> cells;
    uint32_t generation = 1;
    double phase = 0, wobble = 0, lastStep = 0;
    std::array<double, 3> offsets{};
    std::array<bool, 3> limited{};
    float rate = 0, speed = 1, spacing = 0;
    Stereo previous{};
    Motor motor;
    RecordStage recorder;
    Replay playback;
    EchoStrip strip;
    float liveGain = 1, tapeGain = 0;
    float feedback = 0;
    float headBlend = 1, recordBlend = 1, motorBlend = 1;
    void clearSignal() {
        playback = {};
        recorder = {};
        previous = {};
        writing = false;
    }
    int size = 1;
    bool writing = false;
    int savedIndex = -1;
    Stereo saved{};
    int wrap(int i) const {
        if (i < 0)
            return i + size;
        return i >= size ? i - size : i;
    }
    Stereo at(int i) const {
        const auto &c = cells[wrap(i)];
        return c.generation == generation ? c.audio : Stereo{};
    }
    Stereo read(double p) const {
        int i = int(std::floor(p));
        float a = float(p - i);
        return at(i) * (1 - a) + at(i + 1) * a;
    }

  public:
    Model model;
    EchoSource echoSource = EchoSource::Live;
    bool regenerate = false, printEcho = false;
    Deck() : cells(12 * 192000) {}
    // Called outside process(), once per host rate change.
    void prepare(float sr) {
        if (sr >= 8000 && sr <= 192000) {
            const size_t want = size_t(int(sr * 64));
            const bool shrink = want < cells.capacity();
            cells.resize(want);
            if (shrink)
                cells.shrink_to_fit();
            strip.prepare(int(sr));
        }
        reset();
    }
    int capacity() const { return int(cells.size()); }
    void erase() {
        ++generation;
        strip.clear();
        clearSignal();
    }
    void reset() {
        erase();
        phase = wobble = 0;
        motor = {};
        rate = spacing = 0;
    }
    // Optional audio-thread overview. A complete pass visits every sample,
    // including material recorded before a direction or length change. The
    // UI only sees published extrema, never the live tape buffer.
    struct Range {
        Stereo low{}, high{};
    };
    template <int Columns> struct Scanner {
        uint32_t version = 0;
        int length = 0, index = 0, column = 0, boundary = 0;
        Range range{};
        template <class Publish> void advance(const Deck &deck, Publish publish) {
            if (version != deck.generation) {
                version = deck.generation;
                index = 0;
                publish(-1, Range{});
            }
            if (index == 0) {
                column = 0;
                length = deck.size;
                boundary = length / Columns;
                range = {};
            }
            int limit = std::min(index + 32, length);
            while (index < limit) {
                const auto &cell = deck.cells[index++];
                if (cell.generation == version) {
                    range.low.l = std::min(range.low.l, cell.audio.l);
                    range.high.l = std::max(range.high.l, cell.audio.l);
                    range.low.r = std::min(range.low.r, cell.audio.r);
                    range.high.r = std::max(range.high.r, cell.audio.r);
                }
                if (index == boundary) {
                    publish(column, range);
                    range = {};
                    ++column;
                    boundary = int(int64_t(column + 1) * length / Columns);
                }
            }
            if (index == length)
                index = 0;
        }
    };
    double position() const { return phase / size; }
    float seconds() const { return rate > 0 ? size / rate : 0; }
    float ratio() const { return speed; }
    float distance() const { return spacing / size; }

    float headDistance(int i) const { return float(offsets[i] * speed / size); }
    float headMs(int i) const { return rate ? float(1000 * offsets[i] / rate) : 0; }
    bool headLimited(int i) const { return limited[i]; }

    Output process(float sr, Stereo input, Controls c, Transport t, HeadPositions target = regular,
                   int loopFrames = 0, HeadPositions delays = {}, bool startTake = false) {
        input = {clean(input.l), clean(input.r)};
        if (!std::isfinite(sr) || sr < 8000 || sr > 192000)
            return {input, {}, {}};
        for (auto &x : c)
            x = unit(x);
        bool init = rate != sr;
        if (init) {
            reset();
            rate = sr;
        }
        if (t.erase)
            erase();
        size = std::clamp(loopFrames > 0 ? loopFrames : int(std::round(sr * (1 + 11 * c[Length]))),
                          176, capacity());
        if (t.home || startTake || phase >= size) {
            phase = wobble = 0;
            motor = {};
            clearSignal();
        }
        if (t.home)
            strip.clear();
        float goal = std::exp2(4 * c[Speed] - 2);
        float gap = sr * (.02f + .8f * c[Spacing]);
        float slew = std::min(1.f, 100.f / sr);
        speed = init || t.home || startTake ? goal : speed + slew * (goal - speed);
        spacing = init || t.home ? gap : spacing + slew * (gap - spacing);
        float scale = timeScale(c[Spacing]);
        for (int i = 0; i < 3; ++i) {
            float r = std::isfinite(target[i]) ? std::clamp(target[i], .25f, 3.25f) : regular[i];
            bool locked = std::isfinite(delays[i]) && delays[i] > 0;
            double requested = locked ? double(delays[i]) * scale : double(gap) * r / speed;
            double maxFrames = std::min(16. * sr, double(strip.capacity()));
            limited[i] = requested > maxFrames;
            double aim = std::clamp(requested, 2., maxFrames);
            offsets[i] = init || t.home ? aim : offsets[i] + slew * (aim - offsets[i]);
            if (std::abs(aim - offsets[i]) < .00001)
                offsets[i] = aim;
        }
        auto fade = [&](float &blend, bool enabled) {
            float target = enabled ? 1.f : 0.f;
            blend = init || t.home ? target : blend + std::clamp(target - blend, -slew, slew);
        };
        fade(headBlend, model.heads);
        fade(recordBlend, model.magnetic);
        fade(motorBlend, model.motor);
        if (!t.play) {
            if (writing) {
                recorder = {};
            }
            writing = false;
            return {input, {}, {}};
        }
        float direction = t.reverse ? -1.f : 1.f;
        float periodic = .023f * std::sin(wobble) + .004f * std::sin(11 * wobble);
        float motion = 1 + c[Wow] * ((1 - .55f * motorBlend) * periodic + motorBlend * motor.deviation(sr));
        wobble += 4.4 / sr;
        if (wobble > 6.28318530718)
            wobble -= 6.28318530718;
        double step = direction * speed * motion;
        // At low speed interpolation may still need the old contents of
        // the most recently written cell until the next boundary.
        auto beforeWrite = [&](int i) {
            if (writing && lastStep * step > 0 && wrap(i) == savedIndex)
                return saved;
            return at(i);
        };
        int index = int(phase);
        float fraction = float(phase - index);
        Stereo loop = beforeWrite(index) * (1 - fraction) + beforeWrite(index + 1) * fraction;
        Replay::Coefficients coeff(sr, speed * motion, c[Wear]);
        auto repro = [&](Replay &head, Stereo raw) {
            auto colored = head.read(raw, coeff);
            return raw * (1 - headBlend) + colored * headBlend;
        };
        loop = repro(playback, loop);
        Stereo echo{};
        float sum = 0;
        for (int i = 0; i < 3; i++) {
            float level = c[Head1 + i];
            sum += level;
            echo = echo + repro(strip.heads[i], strip.read(offsets[i])) * level;
        }
        // Preserve independent head gains. Only coincident loud peaks
        // need headroom, regardless of how many knobs are turned up.
        auto limit = [](float x) {
            float excess = std::abs(x) - .8f;
            return excess <= 0 ? x : std::copysign(.8f + .2f * std::tanh(5 * excess), x);
        };
        echo = {limit(echo.l), limit(echo.r)};
        // Normalize only the return. Compensate for record gain before
        // applying the magnetic stage so Drive cannot multiply loop gain.
        auto smooth = [&](float &v, float target) {
            v = init || t.home || std::abs(target - v) < .00002f ? target : v + slew * (target - v);
        };
        smooth(liveGain, echoSource == EchoSource::Both ? .5f : echoSource == EchoSource::Live ? 1.f : 0.f);
        tapeGain = 1 - liveGain;
        smooth(feedback, c[Feedback] * (regenerate ? 1.35f : .89f));
        float send = feedback / (std::max(1.f, sum) * (1 + 3 * c[Drive]));
        Stereo feed = input * liveGain + loop * tapeGain + echo * send;
        if (!t.erase)
            strip.push(strip.stage.write(feed, c, sr, recordBlend), motion);
        Output out{input * (1 - c[Mix]) + (echo + loop * c[Loop]) * c[Mix], loop, echo};
        if (t.record && !t.erase) {
            Stereo source = input;
            if (printEcho)
                source = source + echo;
            if (t.dub)
                source = source + loop * .97f;
            Stereo next = recorder.write(source, c, sr, recordBlend);
            // Cross each integer location once, including at fractional speeds.
            // Backfill the traversed interval without repeatedly overdubbing a cell.
            if (!writing || lastStep * step <= 0) {
                lastStep = step;
                previous = next;
            }
            for (int j = 0; j < 5; j++) {
                double p = t.reverse ? std::ceil(phase) + j : std::floor(phase) - j;
                double f = (phase - p) / lastStep;
                if (f >= 1)
                    break;
                if (j == 0) {
                    savedIndex = wrap(int(p));
                    saved = at(int(p));
                }
                cells[wrap(int(p))] = {next * float(1 - f) + previous * float(f), generation};
            }
            previous = next;
            lastStep = step;
            writing = true;
        } else {
            if (writing)
                recorder = {};
            writing = false;
        }
        out.end = t.reverse && phase > 0 && phase + step <= 0;
        phase += step;
        if (phase < 0)
            phase += size;
        if (phase >= size) {
            phase -= size;
            out.end = true;
        }
        return out;
    }
};
} // namespace tape