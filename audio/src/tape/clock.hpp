#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tape {
inline constexpr const char *lengths[] = {"1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars"};
inline int division(float value) { return int(std::clamp(value, 0.f, 1.f) * 7 + .5f); }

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
