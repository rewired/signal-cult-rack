#pragma once
#include "basic.hpp"
#include "surface.hpp"

namespace tubes {
struct Fitted6P1 : Mounted6P1 {
#include "fit.inc"
    static_assert(sizeof(coefficients) / sizeof(double) == 2 * 12 * 18);
    static Currents currents(double p, double g) noexcept { return Surface::read(coefficients, p, g); }
};
inline const CurrentTable& fittedMap() {
    static const CurrentTable table{Fitted6P1{}};
    return table;
}

struct Calibrated6P1 : Mounted6P1 {
    static Currents currents(double p, double g) noexcept { return fittedMap().read(p, g); }
};

struct CalibratedCircuit : BufferedStage<Calibrated6P1> {
    CalibratedCircuit() {
        q1 = q2 = {Fitted6P1::pinch, Fitted6P1::idss};
    }
};
} // namespace tubes
