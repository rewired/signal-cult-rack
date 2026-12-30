#pragma once

#include "triode.hpp"
#include <array>

namespace tubes {

// One section at rated filament voltage, referenced to the filament return.
// Rounded microamp readings from Korg 6P1 data sheet rev. 3.1, pp. 3 and 5.
// https://www.musikding.de/docs/datenblatt/nutube6P1.pdf
// Rows: grid 0..4 V in 0.5 V steps. Columns: plate voltage. Overlapping
// traces near cutoff are estimated. Clipped high-current tails of the top
// rows are continued linearly for numerical continuity outside the plot.
class Nutube6P1 {
    static constexpr std::array<double, 18> volts{0, 1, 1.5, 2,  2.25, 2.5, 3,  4,  5,
                                                  6, 8, 10,  12, 15,   18,  21, 24, 30};
    using Row = std::array<double, volts.size()>;
    using Family = std::array<Row, 9>;
    static constexpr Family anodes{
        {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .1, .3, .6, 3},
         {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .1, .3, .4, 1.1, 2.7, 5.3, 14.3},
         {0, 0, 0, 0, 0, 0, 0, .1, .1, .3, .6, 1.3, 2.3, 4.9, 8.8, 14, 20.5, 36.8},
         {0, 0, 0, .3, .3, .4, .8, 1.6, 2.6, 3.6, 6, 9.1, 12.6, 19, 26.6, 35.3, 45.3, 67.7},
         {0, 0, 0, 3, 4.3, 5.4, 7.1, 10, 12.8, 15.5, 20.9, 26.8, 32.8, 42.7, 53.7, 65.6, 78.3, 105.7},
         {0, 0, 0, 10, 13.7, 17.1, 20.8, 25.9, 30.3, 34.4, 42.4, 50.9, 59.3, 72.4, 86.6, 101.5, 116.9, 149.1},
         {0, 0, 0, 10.3, 20.2, 29.2, 37.6, 46.8, 53.5, 59.4, 70.8, 82.7, 93.6, 110.1, 127.8, 145.9, 164, 201},
         {0, 0, 0, 10.3, 24.3, 38.7, 51.8, 65.6, 75.1, 83.1, 97.8, 112.9, 126.6, 146.5, 167.9, 189.7, 211,
          255},
         {0, 0, 0, 10.3, 27, 44.9, 64, 83.2, 95.5, 105.7, 124.4, 143.5, 160.1, 183.6, 208, 232, 256, 304}}};
    static constexpr Family grids{
        {{},
         {},
         {0, 0, .1, .2, .1, .1, .1, .1, .1, .1, .2, .2, .1, .1, .2, .2, .1, .3},
         {.5, .9, 1, 1.1, 1.2, 1.3, 1.3, 1.3, 1.3, 1.3, 1.4, 1.7, 1.7, 1.9, 2.4, 2.4, 2.8, 3},
         {5.4, 7.9, 8.5, 7.8, 7.5, 7.3, 6.9, 6.4, 6.3, 6.1, 6.1, 6.2, 6.1, 6.4, 6.7, 6.9, 7.3, 7.9},
         {18.8, 23, 24.3, 20.7, 19.3, 18.1, 16.9, 16.1, 15.8, 15.6, 15.3, 14.7, 14.5, 14.5, 14.4, 14.6, 14.8,
          15.3},
         {43.7, 50.1, 52.2, 48, 44, 40, 36.6, 34.1, 32.9, 31.8, 30.4, 29.2, 28.1, 27.1, 26.5, 25.9, 25.7,
          25.5},
         {75.7, 84.7, 86.5, 81.5, 75.6, 69.7, 64.8, 60.3, 57.9, 56.1, 53.3, 50.9, 49.2, 47.2, 45.2, 43.2, 42,
          40.4},
         {100, 100, 100, 100, 100, 100, 100, 95.1, 91.3, 88.6, 83.8, 79.3, 76.4, 73.4, 69.7, 66.5, 63.8,
          60.1}}};

    // Local monotone Hermite interpolation preserves the grid current peak.
    static double slope(double left, double right) noexcept {
        return left * right > 0 ? 2 * left * right / (left + right) : 0.;
    }
    static double cubic(double a, double b, double m, double n, double t) noexcept {
        double delta = b - a;
        return a + t * (m + t * (3 * delta - 2 * m - n + t * (m + n - 2 * delta)));
    }

  public:
    static constexpr Capacitances capacitance{4.3e-12, 9.1e-12, 2.5e-12};

    static Currents currents(double plate, double grid) noexcept {
        return interpolateCurrents(plate, grid, slope);
    }

    template <class GridSlope>
    static Currents interpolateCurrents(double plate, double grid, GridSlope gridSlope) noexcept {
        if (!std::isfinite(plate) || !std::isfinite(grid))
            return {};
        double p = std::clamp(plate, 0., 30.);
        double g = std::clamp(2 * grid, 0., 8.);
        int i = int(std::upper_bound(volts.begin() + 1, volts.end() - 1, p) - volts.begin()) - 1;
        int j = std::min(int(g), 7);
        double width = volts[i + 1] - volts[i];
        double t = (p - volts[i]) / width;
        auto at = [&](const Row& row) {
            double mid = (row[i + 1] - row[i]) / width;
            double m = i ? slope(mid, (row[i] - row[i - 1]) / (volts[i] - volts[i - 1])) : mid;
            double n = i + 2 < int(volts.size())
                           ? slope(mid, (row[i + 2] - row[i + 1]) / (volts[i + 2] - volts[i + 1]))
                           : mid;
            return cubic(row[i], row[i + 1], m * width, n * width, t);
        };
        auto interpolate = [&](const Family& family) {
            double a = at(family[j]), b = at(family[j + 1]);
            double m = j ? gridSlope(a - at(family[j - 1]), b - a) : 0.;
            double n = j < 7 ? gridSlope(b - a, at(family[j + 2]) - b) : 0.;
            return cubic(a, b, m, n, g - j) * 1e-6;
        };
        return {interpolate(anodes), interpolate(grids)};
    }
};

} // namespace tubes
