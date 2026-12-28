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
struct Transport {
    bool play, record, dub, reverse, home, erase;
};
struct Output {
    Stereo mix, loop, echo;
    bool end = false;
};
inline float unit(float x) { return std::isfinite(x) ? std::clamp(x, 0.f, 1.f) : 0.f; }
inline float clean(float x) { return std::isfinite(x) ? std::clamp(x, -4.f, 4.f) : 0.f; }

// One physical track, measured in samples at nominal speed. The three
// repro heads follow the write head in either direction of travel.
class Deck {
    struct Cell {
        Stereo audio;
        uint32_t generation = 0;
    };
    std::vector<Cell> cells;
    uint32_t generation = 1;
    double phase = 0, wobble = 0, lastStep = 0;
    float rate = 0, speed = 1, spacing = 0;
    Stereo previous{}, filtered{};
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
    Deck() : cells(12 * 192000) {}
    void erase() {
        ++generation;
        filtered = previous = {};
        writing = false;
    }
    void reset() {
        erase();
        phase = wobble = 0;
        rate = spacing = 0;
    }
    double position() const { return phase / size; }
    float seconds() const { return rate > 0 ? size / rate : 0; }
    float ratio() const { return speed; }
    float distance() const { return spacing / size; }

    Output process(float sr, Stereo input, Controls c, Transport t) {
        if (!std::isfinite(sr) || sr < 8000 || sr > 192000)
            return {};
        for (auto &x : c)
            x = unit(x);
        input = {clean(input.l), clean(input.r)};
        bool init = rate != sr;
        if (init) {
            reset();
            rate = sr;
        }
        if (t.erase)
            erase();
        size = std::min(int(cells.size()), int(std::round(sr * (1 + 11 * c[Length]))));
        if (t.home || phase >= size) {
            phase = wobble = 0;
            writing = false;
            filtered = {};
        }
        float goal = std::exp2(4 * c[Speed] - 2);
        float gap = std::min(float(size) * .3f, sr * (.02f + .8f * c[Spacing]));
        float slew = std::min(1.f, 100.f / sr);
        speed = init || t.home ? goal : speed + slew * (goal - speed);
        spacing = init || t.home ? gap : std::min(.3f * size, spacing + slew * (gap - spacing));
        if (!t.play) {
            writing = false;
            return {input, {}, {}};
        }
        float direction = t.reverse ? -1.f : 1.f;
        float motion = 1 + c[Wow] * (.023f * std::sin(wobble) + .004f * std::sin(11 * wobble));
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
        Stereo echo{};
        float sum = 0;
        for (int i = 0; i < 3; i++) {
            float level = c[Head1 + i];
            sum += level;
            echo = echo + read(phase - direction * spacing * (i + 1)) * level;
        }
        echo = echo * (1.f / std::max(1.f, sum));
        Output out{input * (1 - c[Mix]) + (echo + loop * c[Loop]) * c[Mix], loop, echo};
        if (t.record && !t.erase) {
            Stereo source = input + echo * (.96f * c[Feedback]);
            if (t.dub)
                source = source + loop * .97f;
            float tone = 1 - c[Wear];
            float alpha = 1 - std::exp(-6.2831853f * (500 + 18500 * tone * tone) / sr);
            filtered = filtered * (1 - alpha) + source * alpha;
            float gain = 1 + 3 * c[Drive];
            Stereo next{std::tanh(gain * filtered.l), std::tanh(gain * filtered.r)};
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
            writing = false;
            filtered = {};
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