#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tape {
inline constexpr const char *lengths[] = {"1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars"};
inline int division(float value) { return int(std::clamp(value, 0.f, 1.f) * 7 + .5f); }

// Ordered by sounding duration. A quarter note is 24 ticks.
struct Note { const char *name; float ticks; };
inline constexpr Note notes[] = {
    {"Free", 0}, {"1/32T", 2}, {"1/32", 3}, {"1/16T", 4}, {"1/32.", 4.5f}, {"1/16", 6},
    {"1/8T", 8}, {"1/16.", 9}, {"1/8", 12}, {"1/4T", 16}, {"1/8.", 18}, {"1/4", 24},
    {"1/2T", 32}, {"1/4.", 36}, {"1/2", 48}, {"1/1T", 64}, {"1/2.", 72}, {"1/1", 96}
};
inline constexpr int noteCount = sizeof(notes) / sizeof(notes[0]);
inline int noteIndex(float value) { return std::clamp(int(value + .5f), 0, noteCount - 1); }

// All durations are measured in audio frames. No host dependency or allocation.
struct ClockTake {
    int elapsed = 0, period = 0, ppqn = 0, previous = 0;
    int total = 0, intervals = 0;
    int frames = 0, remaining = 0, selected = 0;
    bool seen = false, pending = false, backwards = false;
    static constexpr int pulses[] = {0, 1, 2, 4, 8, 12, 24, 48, 96};

    void listen(int rate, bool pulse, int mode) {
        if (elapsed < 5 * rate)
            ++elapsed;
        if (pulse) {
            if (seen && elapsed >= rate / 500 && elapsed <= rate * 4) {
                // A restart gap needs confirmation. Ignore one outlying interval.
                if (!period || std::abs(elapsed - period) < period / 4 ||
                    std::abs(elapsed - previous) < elapsed / 10) {
                    // Average one quarter of steady ticks to reduce sample-grid jitter.
                    if (intervals >= ppqn || std::abs(elapsed - period) > std::max(2, period / 100))
                        total = intervals = 0;
                    total += elapsed;
                    ++intervals;
                    period = elapsed;
                    ppqn = pulses[std::clamp(mode, 0, 8)];
                    if (!ppqn) {
                        // Prefer common clock sources near 120 BPM. Pulse rate alone
                        // cannot distinguish all tempo and resolution combinations.
                        double hz = double(rate) / period;
                        ppqn = hz < 4 ? 1 : hz < 19.596 ? 4 : 24;
                    }
                }
            }
            previous = elapsed;
            seen = true;
            elapsed = 0;
        }
    }
    float quarterFrames() const {
        return intervals ? float(double(total) * ppqn / intervals) : 0.f;
    }
    int64_t duration(int div) const {
        return intervals ? std::llround(double(total) * ppqn * (1 << div) / (4 * intervals)) : 0;
    }
    bool start(bool pulse, bool play, int div, bool reverse, int capacity) {
        if (!pending || !pulse || !play || !period || previous != period)
            return false;
        auto n = duration(div);
        if (n < 176 || n > capacity)
            return false;
        pending = false;
        backwards = reverse;
        selected = div;
        frames = remaining = int(n);
        return true;
    }
    bool advance(bool play) { return play && remaining > 0 && --remaining == 0; }
};
} // namespace tape
