#pragma once
#include "ecc83.hpp"

namespace tubes {
// Dempwolf & Zoelzer, DAFx-11, eqs. 10–12 and Table 1 (SI units).
// Omit the numerical grid leakage offset: it would bias our 1 MOhm return.
struct EmissionCurve {
    static constexpr int scale = 256, end = 20 * scale;
    double values[end + 1];
    EmissionCurve(double gain, double c, double power) {
        for (int i = 0; i <= end; ++i) {
            double x = double(i) / scale - 8;
            double v = std::max(x, 0.) + std::log1p(std::exp(-std::abs(c*x))) / c;
            values[i] = gain * std::pow(v, power);
        }
    }
    double operator()(double v) const noexcept {
        double x = std::clamp((v + 8) * scale, 0., double(end));
        int i = std::min(int(x), end - 1);
        return values[i] + (x - i) * (values[i + 1] - values[i]);
    }
};
struct Specimen {
    double mu;
    EmissionCurve cathode, grid;
    Currents currents(double p, double g) const noexcept {
        double ig = grid(g);
        return {std::max(0., cathode(g + p / mu) - ig), ig};
    }
};
inline const Specimen* specimens() {
    static const Specimen table[] = {
        {103.2, {.002242, 3.40, 1.26}, {.0006177, 9.901, 1.314}},
        {100.2, {.002173, 3.19, 1.28}, {.0005911, 11.76, 1.358}},
        {86.9, {.001371, 4.56, 1.349}, {.0003263, 11.99, 1.156}}
    };
    return table;
}

struct CoupledECC83 {
    static constexpr auto capacitance = ECC83::capacitance;
    int primary = 0, secondary = 0;
    double weight = 0;
    static CoupledECC83 section(unsigned seed, unsigned side) noexcept {
        if (!seed)
            return {};
        // Both halves share the same dominant specimen and vary in blend.
        unsigned key = seed * 2654435761u;
        int a = int((key >> 16) % 3);
        int b = (a + 1 + int(key & 1)) % 3;
        double center = .15 + .2 * ((key >> 8) & 255) / 255.;
        double spread = .04 + .08 * (key & 255) / 255.;
        return {a, b, center + (side ? spread : -spread)};
    }
    Currents currents(double p, double g) const noexcept {
        if (!std::isfinite(p) || !std::isfinite(g))
            return {};
        auto a = specimens()[primary].currents(p, g);
        if (!weight)
            return a;
        auto b = specimens()[secondary].currents(p, g);
        return {a.plate + weight * (b.plate - a.plate), a.grid + weight * (b.grid - a.grid)};
    }
};
using CoupledCircuit = ValveCircuit<CoupledECC83>;
} // namespace tubes
