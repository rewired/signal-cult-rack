#pragma once
#include "filters.hpp"
#include "../filtercult/oxo/AcidFilter.hpp"
namespace analog {
// Gate, accent and slide arrive as Schmitt states from Rack. A patched accent
// overrides velocity. A held gate is a tie, so a pitch change need not retrigger.
struct TieglideCV {
    bool held = false, accent = false, started = false, shortDecay = false;
    double pitch = 0, env = 0, amp = 0, sweep = 0, memory = 0;
    Frame tick(double fs, const Frame& in, const Controls& p) {
        bool gate = in[1] > 0, hit = gate && !held;
        bool stress = gate && (in[6] ? in[3] > 0 : in[2] >= p[5]);
        bool strike = stress && !accent;
        if (!started || in[4] <= 0 || p[3] <= 0)
            pitch = in[0];
        else
            follow(pitch, in[0], fs * p[3] * .001);
        started |= gate;
        if (hit || strike) {
            env = 1;
            shortDecay = stress;
            if (strike)
                memory += .52 * (1 - memory);
        }
        double decay = shortDecay ? p[1] : p[0];
        env *= std::exp(-1 / (fs * .001 * decay));
        memory *= std::exp(-1 / (fs * (.035 + 1.4 * p[4])));
        double push = p[2] * (shortDecay ? env : 0);
        follow(sweep, push * (1 + .7 * p[4] * memory), fs * (.002 + .046 * p[8]));
        follow(amp, gate ? .65 + .34 * push : 0., fs * .001 * (gate ? p[6] : p[7]));
        held = gate;
        accent = stress;
        return {pitch, gate ? 10. : 0., 10 * env, 10 * amp, 10 * sweep, 10 * memory};
    }
};

inline double edge(double phase, double dt) {
    if (phase < dt) {
        double a = phase / dt - 1;
        return -a * a;
    }
    if (phase > 1 - dt) {
        double a = (phase - 1) / dt + 1;
        return a * a;
    }
    return 0;
}
struct TieglideBass {
    TieglideCV articulation;
    oxo::s2::AcidFilter filter;
    double phase = 0;
    Frame tick(double fs, const Frame& in, const Controls& p) {
        Controls timing = {p[0], p[1], p[2], p[3], p[4], 7., 1.5, 35., p[8]};
        auto e = articulation.tick(fs, in, timing);
        double dt = tuned(261.625565, e[0] + p[5] / 12, fs) / fs;
        phase += dt;
        phase -= std::floor(phase);
        double saw = 2 * phase - 1 - edge(phase, dt);
        double square =
            (phase < .5 ? 1. : -1.) + edge(phase, dt) - edge(phase < .5 ? phase + .5 : phase - .5, dt);
        double osc = mix(saw, .72 * square, p[6]);
        double x = in[7] ? in[5] / 5 : osc;
        filter.SetCutoff(tuned(p[7], p[9] * e[2] * .1 + .35 * e[4], fs), fs);
        double y = filter.Process(x, p[8], int(96 * p[10]));
        return {y * e[3] * .65, 5 * osc, e[2], e[3], e[4], e[5]};
    }
};
} // namespace analog
