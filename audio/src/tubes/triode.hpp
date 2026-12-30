#pragma once

#include <algorithm>
#include <cmath>

namespace tubes {

// SI units. Voltages are relative to the cathode. Positive currents enter the tube.
struct Currents {
    double plate, grid;
};

struct Capacitances {
    double plateCathode, gridCathode, gridPlate;
};

struct OperatingPoint {
    double plate, grid;
    Currents current;
    bool valid;
};

// A resistively loaded triode with a fixed cathode, biased grid and optional
// coupling capacitor driven by an ideal voltage source. One state per section.
// Device supplies currents(plateV, gridV) and capacitance. No model selection
// or voltage limits specific to a particular tube belong to this circuit.
struct Load {
    double supply, plateOhms, bias, gridOhms, couplingFarads;
};

template <typename Device> class TriodeStage {
    Device device;
    OperatingPoint last{};
    double previousInput = 0.0;

    struct Open {
        double operator()(double) const noexcept { return 0.; }
    };

    template <class Driver>
    OperatingPoint solve(const Load& l, double input, double rate, const Driver& sink) noexcept {
        if (!(l.plateOhms > 0 && l.gridOhms > 0 && l.couplingFarads >= 0) || !std::isfinite(l.plateOhms) ||
            !std::isfinite(l.gridOhms) || !std::isfinite(l.supply) || !std::isfinite(l.bias) ||
            !std::isfinite(input) || !std::isfinite(l.couplingFarads))
            return {};

        // Backward Euler companion conductances. At DC all capacitors are open.
        const auto cap = device.capacitance;
        const double cross = rate * cap.gridPlate;
        const double plate = rate * cap.plateCathode + cross;
        const double grid = rate * (cap.gridCathode + l.couplingFarads) + cross;
        const double a = 1. / l.plateOhms + plate;
        const double d = 1. / l.gridOhms + grid;
        const double drive = rate * l.couplingFarads * (input - previousInput);
        const double rp = l.supply / l.plateOhms + plate * last.plate - cross * last.grid;
        const double rg = l.bias / l.gridOhms + grid * last.grid - cross * last.plate + drive;
        double p = last.valid ? last.plate : l.supply * .5;
        double g = last.valid ? last.grid + drive / d : l.bias;

        // Bounded Newton solve of the two nodal current balances. Differentiate
        // the device only, to avoid cancellation across the large input capacitor.
        if (!std::isfinite(p) || !std::isfinite(g) || !std::isfinite(rp) || !std::isfinite(rg))
            return {};
        auto current = device.currents(p, g);
        for (int i = 0; i < 16; ++i) {
            double fp = a * p - cross * g + current.plate - rp;
            double pulled = sink(g);
            double fg = d * g - cross * p + current.grid + pulled - rg;
            if (std::abs(fp) < 1e-12 && std::abs(fg) < 1e-12)
                return {p, g, current, true};
            constexpr double h = 1e-5;
            auto cp = device.currents(p + h, g);
            auto cg = device.currents(p, g + h);
            double j00 = a + (cp.plate - current.plate) / h;
            double j01 = -cross + (cg.plate - current.plate) / h;
            double j10 = -cross + (cp.grid - current.grid) / h;
            double j11 = d + (cg.grid - current.grid + sink(g + h) - pulled) / h;
            double det = j00 * j11 - j01 * j10;
            if (!std::isfinite(det) || det == 0.)
                break;
            double dp = (j11 * fp - j01 * fg) / det;
            double dg = (j00 * fg - j10 * fp) / det;
            // Backtrack across steep knees. Scale both residuals to volts.
            const double error = std::max(std::abs(fp / a), std::abs(fg / d));
            for (int k = 0; k < 10; ++k) {
                double x = p - dp, y = g - dg;
                if (!std::isfinite(x) || !std::isfinite(y))
                    return {};
                auto test = device.currents(x, y);
                double ep = (a * x - cross * y + test.plate - rp) / a;
                double eg = (d * y - cross * x + test.grid + sink(y) - rg) / d;
                if (std::max(std::abs(ep), std::abs(eg)) < error) {
                    p = x;
                    g = y;
                    current = test;
                    break;
                }
                if (k == 9)
                    return {};
                dp *= .5;
                dg *= .5;
            }
        }
        return {};
    }

  public:
    explicit TriodeStage(Device model = {}) : device(model) {}

    OperatingPoint reset(const Load& load, double input = 0.) noexcept {
        last = {};
        previousInput = 0.;
        last = solve(load, input, 0., Open{});
        if (last.valid)
            previousInput = input;
        return last;
    }

    OperatingPoint process(const Load& load, double input, double sampleRate) noexcept {
        return processDriven(load, input, sampleRate, Open{});
    }

    // Additional current leaving the grid, evaluated inside the feedback loop.
    template <class Driver>
    OperatingPoint processDriven(const Load& load, double input, double sampleRate,
                                 const Driver& sink) noexcept {
        if (sampleRate > 0 && std::isfinite(sampleRate)) {
            if (!last.valid)
                return reset(load, input);
            auto next = solve(load, input, sampleRate, sink);
            if (next.valid) {
                previousInput = input;
                return last = next;
            }
        }
        // Never commit a failed step, including its capacitor history.
        auto held = last;
        held.valid = false;
        return held;
    }
};

} // namespace tubes
