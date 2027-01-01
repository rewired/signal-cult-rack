#pragma once
#include "filters.hpp"
namespace analog {
// Evaluate one lag per decimated sample against a fixed history window.
// The oldest index is at most 2*200 + 192 samples behind the writer.
struct PitchTrace {
    double ring[1024]{}, corr[201]{};
    int head = 0, lag = 1, anchor = 0, divider = 0;
    double low = 0, high = 0, anti = 0, env = 0, slow = 0, pitch = 0, confidence = 0, pulse = 0;
    bool open = false, transient = false;
    void analyse(double x, double rate, double floorHz, double certainty) {
        ring[head] = x;
        head = (head + 1) & 1023;
        int limit = std::clamp(int(rate / floorHz) + 1, 10, 200);
        if (lag == 1)
            anchor = head;
        double a = 0, b = 0, c = 0;
        for (int i = 1; i <= 192; i++) {
            double u = ring[(anchor - i) & 1023], v = ring[(anchor - i - lag) & 1023];
            a += u * u;
            b += v * v;
            c += u * v;
        }
        corr[lag] = 2 * c / (a + b + 1e-12);
        if (lag++ < limit)
            return;
        lag = 1;
        int best = 0;
        for (int i = std::max(3, int(rate / 1200)); i < limit; i++) {
            if (corr[i] > corr[i - 1] && corr[i] >= corr[i + 1] && corr[i] > corr[best] + .04)
                best = i;
        }
        confidence = open ? unit(corr[best]) : 0;
        if (best && confidence >= certainty) {
            double l = corr[best - 1], m = corr[best], r = corr[best + 1];
            double period = best + .5 * (l - r) / (l + r - 2 * m);
            pitch = std::log2(rate / (period * 261.625565));
        }
    }
    Frame tick(double fs, const Frame& in, const Controls& p) {
        double x = in[0] * p[0];
        double hp = x - follow(low, x, .5 + fs / (2 * pi * p[1]));
        double band = follow(high, hp, .5 + fs / (2 * pi * p[2]));
        double magnitude = std::abs(band);
        follow(env, magnitude, fs * .001 * (magnitude > env ? p[3] : p[4]));
        follow(slow, env, fs * .045);
        open = env > p[5] * (open ? .65 : 1.);
        bool onset = open && env > slow * (1.15 + 3 * p[6]);
        if (onset && !transient)
            pulse = .001;
        transient = onset;
        int div = std::max(1, int(std::round(fs / 8000)));
        double smooth = follow(anti, band, .5 + fs / (2 * pi * 1400));
        if (++divider >= div) {
            divider = 0;
            analyse(smooth, fs / div, p[7], p[8]);
        }
        if (!open)
            confidence = 0;
        bool firing = pulse > 0;
        if (firing)
            pulse -= 1 / fs;
        return {env, pitch, open ? 10. : 0., firing ? 10. : 0., band, confidence * 10};
    }
};
} // namespace analog
