#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace analog {
using Frame = std::array<double, 8>;
using Controls = std::array<double, 14>;
constexpr double pi = 3.141592653589793;
inline double mix(double a, double b, double t) {
    return a + (b - a) * t;
}
inline double sat(double x) {
    return x / std::sqrt(1 + x * x);
}
inline double unit(double x) {
    return std::clamp(x, 0., 1.);
}
inline double follow(double& state, double target, double samples) {
    return state += (target - state) / std::max(1., samples);
}
inline double tuned(double hz, double octaves, double fs) {
    return std::clamp(hz * std::exp2(octaves), 5., fs * .395);
}

// Solve the affine four-pole cascade with a bounded input nonlinearity.
// A monotone residual keeps the feedback root bracketed in [-2, 2].
struct PoleMixer {
    double z[4]{};
    static double response(int mode, const double* t) {
        // Ascending powers of L. H = 1-L, B = 2 L H, A = 1-2 L.
        constexpr double weights[][5] = {
            {0, 0, 0, 0, 1},  {0, 0, 0, 1, 0},   {0, 0, 1, 0, 0},   {0, 1, 0, 0, 0},  {0, 2, -2, 0, 0},
            {0, 0, 4, -8, 4}, {1, -2, 2, 0, 0},  {1, -2, 0, 0, 0},  {1, -4, 4, 0, 0}, {1, -1, 0, 0, 0},
            {1, -2, 1, 0, 0}, {1, -3, 3, -1, 0}, {1, -4, 6, -4, 1}, {0, 1, -2, 0, 0}, {0, 0, 1, -2, 0}};
        double out = 0;
        for (int i = 0; i < 5; i++)
            out += weights[mode][i] * t[i];
        return out;
    }
    Frame tick(double x, double fs, const Controls& p, double side) {
        double g[4], gain = 1, history = 0;
        for (int i = 0; i < 4; i++) {
            double q = std::tan(pi * tuned(p[0], side * p[6] + (i - 1.5) * p[3], fs) / fs);
            g[i] = q / (1 + q);
            gain *= g[i];
            history = mix(z[i], history, g[i]);
        }
        double k = 4.4 * p[1], bias = p[5] * .6, offset = sat(bias);
        double a = x * (1 + 7 * p[4]) + bias - k * history, b = k * gain;
        double u = std::clamp((a - bias) / (1 + b), -2., 2.), lo = -2, hi = 2;
        for (int i = 0; i < 6; i++) {
            double v = a - b * u, d = 1 / std::sqrt(1 + v * v);
            double f = u - v * d + offset;
            if (std::abs(f) < 1e-10)
                break;
            if (f > 0)
                hi = u;
            else
                lo = u;
            double next = u - f / (1 + b * d * d * d);
            u = next > lo && next < hi ? next : (lo + hi) * .5;
        }
        double t[5] = {u};
        for (int i = 0; i < 4; i++) {
            t[i + 1] = mix(z[i], t[i], g[i]);
            z[i] = 2 * t[i + 1] - z[i];
        }
        double y = mix(response(int(std::round(p[8])), t), response(int(std::round(p[9])), t), p[2]);
        return {mix(x, y, p[7]), t[1], t[2], t[3], t[4], u - y};
    }
};
struct PoleMix15 {
    PoleMixer left, right;
    Frame tick(double fs, const Frame& in, const Controls& p) {
        auto l = left.tick(in[0] / 5, fs, p, -1), r = right.tick(in[1] / 5, fs, p, 1);
        return {5 * l[0], 5 * r[0], 5 * l[1], 5 * l[2], 5 * l[3], 5 * l[4], 5 * l[5], 5 * r[5]};
    }
};

// Trapezoidal state variable section. Amplitude-dependent loss limits
// oscillation at high peak settings. External loop has one sample of delay.
struct Section {
    double b = 0, l = 0;
    double tick(double x, double hz, double peak, double colour, double fs, bool high) {
        double g = std::tan(pi * std::clamp(hz / fs, .0001, .4));
        double energy = b * b + l * l;
        double loss = 1.6 - 1.72 * peak + (.22 + colour) * energy / (1 + energy);
        double hp = (x - (loss + g) * b - l) / (1 + g * (loss + g));
        double bp = b + g * hp, lp = l + g * bp;
        b = std::clamp(2 * bp - b, -4., 4.);
        l = std::clamp(2 * lp - l, -4., 4.);
        double raw = high ? hp : lp;
        return mix(raw, 1.3 * sat(raw * 1.6), colour);
    }
};
struct HPLPMatrix {
    Section hp, lp;
    double h = 0, l = 0, loop = 0, loopBias = 0;
    Frame tick(double fs, const Frame& in, const Controls& p) {
        int route = int(std::round(p[9]));
        double drive = 1 + 6 * p[4], fb = p[6] * sat(loop), tracking = in[2] * p[8];
        double a = sat(in[0] * drive / 5 + fb), b = sat(in[1] * drive / 5 + fb);
        double hf = tuned(p[0], tracking, fs), lf = tuned(p[2], tracking, fs);
        double oldH = h, oldL = l;
        if (route == 1) {
            l = lp.tick(a, lf, p[3], p[7], fs, false);
            h = hp.tick(mix(a, l, p[5]), hf, p[1], p[7], fs, true);
        } else {
            h = hp.tick(route == 3 ? sat(a + p[5] * oldL) : a, hf, p[1], p[7], fs, true);
            double feed = route == 0   ? mix(a, h, p[5])
                          : route == 3 ? sat(b - p[5] * oldH)
                          : route == 2 ? a
                                       : b;
            l = lp.tick(feed, lf, p[3], p[7], fs, false);
        }
        double y = route == 0 ? l : route == 1 ? h : (h + l) * .5;
        // AC-couple the feedback return. Bound the small-signal loop gain
        // of the coloured LP path without reducing resonance in either section.
        const double bias = follow(loopBias, y, fs * .02);
        loop = route == 5 ? 0 : (y - bias) / (1. + 1.15 * p[7]);
        return {5 * (route >= 4 ? h : y), 5 * (route >= 4 ? l : y), 5 * h, 5 * l};
    }
};
} // namespace analog
