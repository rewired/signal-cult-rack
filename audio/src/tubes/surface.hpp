#pragma once
#include "triode.hpp"

namespace tubes {
// Tensor cubic B-splines for sqrt(current in microamps). The asinh axis
// concentrates plate knots around the 2 V knee. Negative tails cut off.
struct Surface {
    static double axis(double x, double* w) noexcept {
        double i = std::floor(x), t = x - i, u = 1 - t;
        w[0] = u * u * u / 6;
        w[1] = (4 - 6 * t * t + 3 * t * t * t) / 6;
        w[2] = (4 - 6 * u * u + 3 * u * u * u) / 6;
        w[3] = t * t * t / 6;
        return i;
    }
    static Currents read(const double* coeff, double plate, double grid) noexcept {
        if (!std::isfinite(plate) || !std::isfinite(grid))
            return {};
        double p = std::clamp(plate, 0., 30.), g = std::clamp(grid, 0., 4.);
        double a[4], b[4];
        int i = int(axis(5 + 2 * std::asinh(2 * (p - 2)), a));
        int j = int(axis(2 * g, b));
        auto current = [&](const double* c) {
            double q = 0;
            for (int l = 0; l < 4; ++l) {
                auto r = c + 18 * (j + l) + i;
                q += b[l] * (a[0] * r[0] + a[1] * r[1] + a[2] * r[2] + a[3] * r[3]);
            }
            return q > 0 ? q * q * 1e-6 : 0.;
        };
        return {current(coeff), current(coeff + 12 * 18)};
    }
};
} // namespace tubes
