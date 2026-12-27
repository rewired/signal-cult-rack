#pragma once
#include <algorithm>
#include <cmath>

// Timing core for Scenes. No Rack types, no allocation. Call step() once per sample.
namespace scenes {
// Scenes holds eight pads and docks up to 32 more.
constexpr int count = 8, total = 40, beatsPerBar = 4;
enum Grid { Now, Beat, Bar };

// Centre of Drift's eight WT bins.
inline float volts(int scene) { return (scene + .5f) * 10.f / count; }
inline int fromVolts(float v, int steps = count) {
    return std::isfinite(v) ? std::clamp(int(std::floor(v * steps / 10.f)), 0, steps - 1) : 0;
}
// Score's current-section puts its first section at 0 V and its last at 10 V.
inline int fromSection(float v, int sections) {
    return std::isfinite(v) && sections > 1 ? std::clamp(int(std::round(v / 10.f * (sections - 1))), 0, sections - 1) : 0;
}

struct SceneClock {
    int active = -1, queued = -1, beat = 0;
    Grid grid = Bar;
    bool waiting = true;

    // pulse and reset are edges. request is a scene or -1. Returns the scene to recall or -1.
    // The beat is evaluated before the request: a request on the bar edge waits a bar,
    // as it does in Drift, which sees SCENE OUT one sample later.
    int step(bool clocked, bool pulse, bool reset, int request) {
        int recall = -1;
        // A stopped source has no future boundary. Apply the pending look once.
        if (!clocked && queued >= 0)
            recall = queued;
        if (reset || !clocked)
            waiting = true;
        if (clocked && pulse) {
            if (waiting)
                beat = 0;
            waiting = false;
            if (queued >= 0 && (grid == Beat || beat == 0))
                recall = queued;
            beat = (beat + 1) % beatsPerBar;
        }
        if (recall >= 0)
            queued = -1;
        if (request >= 0) {
            if (!clocked || grid == Now) {
                recall = request;
                queued = -1;
            } else
                queued = request;
        }
        if (recall >= 0)
            active = recall;
        return recall;
    }
    // Drift needs the next scene before the bar.
    int out() const { return queued >= 0 ? queued : std::max(active, 0); }
};
}
