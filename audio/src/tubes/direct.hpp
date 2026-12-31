#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace tubes {

// WE 300B, AC filament midpoint reference. Volts in, amperes out.
// See direct.md for the Class A1 fit. The circuit handles grid current.
inline std::array<double, 2> V300B(double a, double g, double /*screen*/) noexcept {
    if (!(a > 0.) || !std::isfinite(a) || !std::isfinite(g))
        return {};
    // Extrapolate smoothly past the fitted swing, bound solver excursions.
    a = std::min(a, 1500.);
    g = std::clamp(g, -600., 100.);
    const double d = (a - 300.) / 300.;
    const double v = g + a / 3.92385025 - 1.91133509 + 1.99286111 * d * d;
    const double w = 1. + .38397793 * d;
    const double y = .5 * (v + std::sqrt(v * v + 85.49423667 * w * w));
    return {.00104728159 * y * std::sqrt(y) * a / (a + 2.), 0.};
}

} // namespace tubes
