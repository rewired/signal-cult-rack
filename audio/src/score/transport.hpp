#pragma once
#include "core.hpp"

namespace score {
// Convert a position in quarter notes to frames at the written tempo. Never arrive before a boundary.
inline int64_t framesAt(double beats, double tempo, int rate) {
    return int64_t(std::ceil(beats * rate * 60 / tempo - 1e-6));
}
// A receiver keeps its own tempo in the document, but moves with its source.
// Round down. An early attack would still read the previous chord.
inline Moment convert(Moment m, double from, double to) {
    auto turn = [&](int64_t x) { return x < 0 ? x : int64_t(x * from / to); };
    return from == to ? m : Moment{turn(m.last), turn(m.now), turn(m.next), m.backward};
}
// The look-ahead closes a gate just before the next attack. It must not fall back while moving on,
// or the same note would sound twice.
struct Horizon {
    int64_t edge = 0;
    int heading = 0;
    int64_t from(int64_t now, int64_t delta) {
        int way = delta > 0 ? 1 : delta < 0 ? -1 : heading;
        if (!way)
            way = 1;
        int64_t ahead = now + way * (2 * std::clamp<int64_t>(std::abs(delta), 1, 64) + 1);
        if (way == heading)
            ahead = way > 0 ? std::max(edge, ahead) : std::min(edge, ahead);
        heading = way;
        return edge = ahead;
    }
};
// Counts pulses and interpolates between them. Waits at the next pulse and never runs backwards.
struct ClockFollower {
    int64_t count = 0, last = -1;
    double since = 0, period = 0;
    double gap = 0; // Length of the last interval that looked like a pause.
    bool seen = false;
    Horizon horizon;
    void restart() {
        horizon = {};
        count = 0;
        last = -1;
    }
    // A musical reset keeps the measured pace. A new cable or PPQN does not.
    void forgetSource() {
        restart();
        since = period = gap = 0;
        seen = false;
    }
    // The document changed its tempo, so old frame positions no longer compare.
    void rebase() {
        last = -1;
        horizon = {};
    }
    // Call for every sample, also while stopped, so the tempo is known at the start.
    void listen(bool pulse, double dt) {
        since += dt;
        if (!pulse)
            return;
        // One long interval is a pause. Two of the same length are a new tempo.
        bool pause = period > 0 ? since > 2 * period : since > 4;
        if (seen && (!pause || std::abs(since - gap) < .1 * since))
            period = since;
        gap = pause ? since : 0;
        seen = true;
        since = 0;
        if (count)
            ++count;
    }
    bool step(int perBeat, double tempo, int rate, Moment& at) {
        if (!count) {
            // A reset can arrive a few samples after its own pulse.
            if (!seen || since > .001)
                return false;
            count = 1;
        }
        double length = period > 0 ? period : 60. / tempo / perBeat;
        if (since > 2 * length)
            return false;
        int64_t limit = framesAt(double(count) / perBeat, tempo, rate) - 1;
        int64_t now = framesAt((count - 1 + std::min(since / length, 1.)) / perBeat, tempo, rate);
        now = std::max(last, std::min(now, limit));
        at = {last, now, horizon.from(now, last < 0 ? 1 : now - last)};
        last = now;
        return true;
    }
};
// A ramp from 0 to 1 covers the form once. A jump across the seam starts the next or previous round.
struct PhaseFollower {
    static constexpr double reversal = .0005; // 5 mV
    int64_t round = 0, last = -1;
    double previous = -1;
    int heading = 1;
    void restart() {
        round = 0;
        last = -1;
        previous = -1;
        heading = 1;
    }
    void rebase() {
        last = -1;
    }
    void step(double phase, double units, double tempo, int rate, Moment& at) {
        phase = std::clamp(phase, 0., 1.);
        if (previous >= 0) {
            if (phase - previous < -.5) {
                ++round;
                heading = 1;
            } else if (phase - previous > .5) {
                heading = -1;
                if (round)
                    --round;
            } else if (phase != previous) {
                // Noise on a resting voltage must not play the same note again and again.
                int way = phase > previous ? 1 : -1;
                if (way != heading && std::abs(phase - previous) < reversal)
                    phase = previous;
                else
                    heading = way;
            }
        }
        previous = phase;
        // Rounding up near 10 V must never move into the following traversal.
        const auto end = framesAt((double(round) + 1.) * units / 8, tempo, rate);
        const auto now = std::min(end - 1, framesAt((round + phase) * units / 8, tempo, rate));
        // A position input can stop at any sample. GateEdge supplies the
        // retrigger gap on an actual crossing, without predicting a future one.
        at = {last, now, now, heading < 0};
        last = now;
    }
};
} // namespace score
