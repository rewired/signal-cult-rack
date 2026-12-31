#pragma once
#include "nutube6p1.hpp"

namespace tubes {

// Korg Nutube Basic Circuit, 6P1 data sheet p. 6. One circuit per section.
// The drawing does not identify Q1/Q2. Use a matched square-law N-JFET pair.
struct Follower {
    double pinch = 1.5, idss = .004;
    // Load current = conductance * source - injected. Solve analytically
    // including the ohmic region when gate + pinch exceeds the drain rail.
    double source(double gate, double rail, double conductance, double injected) const noexcept {
        double top = gate + pinch;
        double unloaded = injected / conductance;
        if (unloaded >= top)
            return unloaded;
        double beta = idss / (pinch * pinch);
        double excess = std::max(top - rail, 0.);
        double demand = conductance * top - injected + beta * excess * excess;
        double drop = 2 * demand / (conductance + std::sqrt(conductance * conductance + 4 * beta * demand));
        return top - drop;
    }
};

// A regular voltage grid keeps the solver's repeated current queries cheap.
// Generated once before processing. Interpolate in double so the Newton
// differences remain meaningful even for small changes in voltage.
struct CurrentTable {
    static constexpr int P = 16, G = 64;
    struct Pair {
        float p, g;
    };
    Pair table[4 * G + 1][30 * P + 1];
    template <class Law = Nutube6P1>
    explicit CurrentTable(Law = {}) {
        for (int j = 0; j <= 4 * G; ++j)
            for (int i = 0; i <= 30 * P; ++i) {
                auto c = Law::currents(double(i) / P, double(j) / G);
                table[j][i] = {float(c.plate), float(c.grid)};
            }
    }
    Currents read(double p, double g) const noexcept {
        if (!std::isfinite(p) || !std::isfinite(g))
            return {};
        double x = std::clamp(p, 0., 30.) * P, y = std::clamp(g, 0., 4.) * G;
        int i = std::min(int(x), 30 * P - 1), j = std::min(int(y), 4 * G - 1);
        x -= i;
        y -= j;
        const auto* a = &table[j][i];
        const auto* b = &table[j + 1][i];
        auto lerp = [x, y](double l, double r, double u, double v) {
            return (l + (r - l) * x) * (1 - y) + (u + (v - u) * x) * y;
        };
        return {lerp(a[0].p, a[1].p, b[0].p, b[1].p), lerp(a[0].g, a[1].g, b[0].g, b[1].g)};
    }
};
inline const CurrentTable& tubeMap() {
    static const CurrentTable table;
    return table;
}

struct Mounted6P1 : Nutube6P1 {
    static Currents currents(double p, double g) noexcept { return tubeMap().read(p, g); }
    // Includes grounded shield and estimated Q2 input + wiring capacitance.
    static constexpr Capacitances capacitance{4.3e-12 + 4.5e-12 + 5e-12, 9.1e-12 + 10.9e-12, 2.5e-12};
};

template <class Device>
struct BufferedStage {
    struct Settings {
        double supply = 12., bias = 2.5, load = 330e3;
    };
    struct Sample {
        double audio;
        OperatingPoint tube;
    };
    Follower q1{}, q2{};
    // R9 and C15 feed a 41 ohm filament from regulated 3.3 V. With no
    // heater ripple and a warm tube, C15 is at its DC equilibrium.
    static constexpr double heater = 3.3 * 41 / (150 + 41);
    static constexpr double rSource = 10e3, rOut = 100e3;

    static Load network(Settings s) noexcept {
        double w = std::clamp(s.bias / 3.3, 0., 1.);
        return {s.supply, s.load, s.bias, 33e3 + 10e3 * w * (1 - w), 0.};
    }

    Sample reset(Settings s) noexcept {
        auto op = triode.reset(network(s));
        ready = op.valid;
        c1 = -s.supply * .5;
        c3 = q1.source(-c1, s.supply, 1 / rSource, 0) - op.grid;
        c2 = q2.source(op.plate, s.supply, 1 / rSource, 0);
        output = 0;
        return {0, op};
    }

    Sample process(Settings s, double input, double rate) noexcept {
        if (!std::isfinite(input) || !std::isfinite(rate) || rate <= 0 || !std::isfinite(s.supply) ||
            !std::isfinite(s.bias) || !std::isfinite(s.load) || s.load <= 0)
            return {output, {}};
        if (!ready && !reset(s).tube.valid)
            return {};
        // R1 || R3 = 500k, C1 = 100 nF. The voltage divider tracks rail changes.
        double k = rate * .05;
        double gate = (s.supply * .5 + k * (input - c1)) / (1 + k);
        double gc = rate * 10e-6;
        auto source = [&](double grid) {
            return q1.source(gate, s.supply, 1 / rSource + gc, gc * (grid + c3));
        };
        auto sink = [&](double grid) { return gc * ((grid + c3) - source(grid)); };
        auto op = triode.processDriven(network(s), 0., rate, sink);
        if (!op.valid)
            return {output, op};
        c1 = input - gate;
        c3 = source(op.grid) - op.grid;
        // Eliminate the output node of C2 in series with R2.
        double gOut = gc / (1 + gc * rOut);
        double post = q2.source(op.plate, s.supply, 1 / rSource + gOut, gOut * c2);
        output = (post - c2) * (rOut * gOut);
        c2 = post - output;
        return {output, op};
    }

  private:
    TriodeStage<Device> triode;
    double c1 = 0, c2 = 0, c3 = 0, output = 0;
    bool ready = false;
};
using BasicCircuit = BufferedStage<Mounted6P1>;
} // namespace tubes
