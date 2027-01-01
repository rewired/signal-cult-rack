#pragma once
#include "filters.hpp"
#include "../ampcone/amp.hpp"
namespace analog {
struct Cell {
    double bass = 0, light = 0, fast = 0, stored = 0;
    double detect(double x, double fs, double emphasis) {
        return std::abs(x - emphasis * follow(bass, x, fs * .001));
    }
    double gain(double detector, double external, double fs, const Controls& p) {
        double energy = unit(detector * p[0] * 2 + external);
        follow(light, energy, fs * (energy > light ? .001 : .002 + .08 * p[4]));
        follow(fast, light, fs * (light > fast ? .008 : .015 + .16 * p[3]));
        follow(stored, light, fs * (light > stored ? .32 : .25 + 4 * p[3]));
        return 1 / (1 + 5 * fast + 8 * p[2] * stored);
    }
};
struct OptoDyn {
    Cell a, b;
    Frame tick(double fs, const Frame& in, const Controls& p) {
        if (in[4] > 0) {
            a = {};
            b = {};
            return {in[0], in[1]};
        }
        double x = in[0] / 5, y = in[1] / 5;
        double left = a.detect(in[5] ? in[2] / 5 : x, fs, p[6]);
        double right = b.detect(in[5] ? in[2] / 5 : y, fs, p[6]);
        double peak = std::max(left, right);
        double g = a.gain(mix(left, peak, p[7]), in[3] / 10, fs, p);
        double h = b.gain(mix(right, peak, p[7]), in[3] / 10, fs, p);
        double common = std::min(g, h);
        g = mix(g, common, p[7]);
        h = mix(h, common, p[7]);
        auto output = [&](double v, double gain) {
            double u = v * gain * std::exp2(p[1] / 6.0206);
            return 5 * mix(v, mix(u, sat(1.6 * u), p[5]), p[8]);
        };
        return {output(x, g), output(y, h), 10 * (1 - common), 10 * std::max(a.light, b.light),
                10 * std::max(a.stored, b.stored)};
    }
};

// Oversample both paths through the same half-band pair for a phase-aligned blend.
struct Pedal {
    cone::Phase up;
    cone::Decimator down;
    double bass = 0, amp = 0, tone = 0, dc = 0;
    double tick(double input, double fs, const Controls& p) {
        // Preserve the 48 kHz response at the oversampled processing rate.
        const double alpha = .1 + .8 * p[2];
        const double pole = fs == 48000 ? alpha : 1 - std::pow(1 - alpha, 48000. / fs);
        auto step = [&](double x) {
            double pre = x - (1 - p[1]) * follow(bass, x, fs * .001);
            double target = (1 + 90 * p[0] * p[0]) * pre;
            double stepLimit = (800 + 180000 * p[2] * p[2]) / (2 * fs);
            amp += std::clamp((target - amp) * pole, -stepLimit, stepLimit);
            double rail = .45 + 3 * p[6], v = rail * sat(amp / rail);
            double t = (.08 + p[3]) * (1 + (v < 0 ? -1 : 1) * p[4] * .75);
            double q = v / t;
            double curves[] = {std::clamp(q, -1., 1.) * t,
                               .7 * t * sat(1.7 * q),
                               1.6 * t * std::tanh(q * .7),
                               t * std::clamp(q, -.45, 1.),
                               t * sat(q),
                               v};
            int i = std::min(4, int(p[9]));
            double clipped = mix(curves[i], curves[i + 1], p[9] - i);
            tone += (clipped - tone) * (1 - std::exp(-pi * p[5] / fs));
            double wet = tone - follow(dc, tone, fs * .04);
            return mix(x, wet * p[8], p[7]);
        };
        double half = 2 * up.push(input / 5);
        double a = step(up.delay()), b = step(half);
        return 5 * down.process(a, b);
    }
};
struct SlewClip {
    Pedal left, right;
    Frame tick(double fs, const Frame& in, const Controls& p) {
        return {left.tick(in[0], fs, p), right.tick(in[1], fs, p)};
    }
};
} // namespace analog
