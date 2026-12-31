#pragma once
#include "triode.hpp"

namespace tubes {
// Fixed bias, warm cathode. See tests/fit_ecc83.py and README.md.
struct ECC83 {
    static constexpr Capacitances capacitance{.33e-12, 1.6e-12, 1.7e-12};
    static double plate(double p, double g) {
        if (p <= 0)
            return 0;
        double z = 617.006764 * (1 / 107.433644 + (g + .62434901) / std::sqrt(p*p + 76.169729));
        double e = p / 617.006764 * (std::max(z, 0.) + std::log1p(std::exp(-std::abs(z))));
        return 2 * std::pow(e, 1.44979051) * p / (1557.25185 * (p + 13.26486));
    }
    // Smooth positive-grid conduction estimate, 0.1 mA at +0.5 V.
    static double grid(double g) { return g > 0 ? .0004 * g * g : 0.; }
};

struct ECC83Map {
    float ia[513][301];
    ECC83Map() {
        for (int j = 0; j <= 512; ++j)
            for (int i = 0; i <= 300; ++i)
                ia[j][i] = float(ECC83::plate(i, j / 64. - 6));
    }
};
inline const ECC83Map& ecc83Map() {
    static const ECC83Map table;
    return table;
}

struct MountedECC83 : ECC83 {
    static Currents currents(double p, double g) noexcept {
        if (!std::isfinite(p) || !std::isfinite(g))
            return {};
        double x = std::clamp(p, 0., 300.), y = std::clamp((g + 6) * 64, 0., 512.);
        int i = std::min(int(x), 299), j = std::min(int(y), 511);
        auto at = [&](int row) {
            const auto* a = ecc83Map().ia[row];
            return double(a[i]) + (x - i) * (double(a[i + 1]) - a[i]);
        };
        return {at(j) * (1 - (y - j)) + at(j + 1) * (y - j), grid(g)};
    }
};

template <class Device> struct ValveCircuit {
    struct Settings {
        double supply = 250, bias = -1.3, load = 100e3;
    };
    struct Sample {
        double audio;
        OperatingPoint tube;
    };
    TriodeStage<Device> stage{};
    double inputCap = 0, outputCap = 0, output = 0;
    bool ready = false;
    Sample process(Settings s, double input, double rate) noexcept {
        Load network{s.supply, s.load, s.bias, 1e6, 0};
        if (!std::isfinite(input) || !std::isfinite(rate) || rate <= 0)
            return {};
        if (!ready) {
            auto dc = stage.reset(network);
            if (!dc.valid)
                return {};
            inputCap = -dc.grid;
            outputCap = dc.plate;
            ready = true;
        }
        // Eliminate the series 22 nF / 33k input network. Grid current
        // charges the capacitor, shifting the operating point in overload.
        double k = rate * 22e-9;
        auto sink = [&](double g) { return (g + inputCap - input) * (k / (1 + 33e3 * k)); };
        auto pt = stage.processDriven(network, 0, rate, sink);
        if (!pt.valid)
            return {output, pt};
        inputCap -= sink(pt.grid) / k;
        // Buffered output with a 22 nF / 1M high-pass.
        outputCap += (pt.plate - outputCap) / (1 + .022 * rate);
        output = pt.plate - outputCap;
        return {output, pt};
    }
};
using ECC83Circuit = ValveCircuit<MountedECC83>;
} // namespace tubes
