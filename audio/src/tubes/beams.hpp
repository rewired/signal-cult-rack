#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace tubes {
namespace beam_detail {
struct Beam {
    double scale, mu, offset, early, roll, soft, knee;
    double floor, slope, tail, width, capture, length;
    double eta, theta, delta;

    // Cathode-relative volts, returned currents in amperes. G1 conduction
    // belongs to the driving circuit. Coefficients from tests/fit_beams.py.
    std::array<double, 2> operator()(double a, double g, double s) const noexcept {
        if (!(s > 0) || !std::isfinite(a) || !std::isfinite(g) || !std::isfinite(s))
            return {};
        a = std::clamp(a, 0., 2000.);
        g = std::clamp(g, -500., 0.);
        s = std::min(s, 800.);
        // Smooth positive drive with bounded plate feedback.
        const double u = s + offset + mu*g + early*a*s/(s + a*roll + 1.)
                       + eta*g*g/(s + 100. - 10.*g) + theta*s*(250./(s + 250.) - .5);
        const double t = .5*(u + std::sqrt(u*u + soft*soft));
        const double q = t/(s + 20.);
        const double base = 1e-6 * scale * t * q * s / (std::sqrt(s + 20.) * (1. + delta*q));
        // Beam knee and a separate narrow capture term for the screen
        // current peak. Both branches share drive and screen voltage.
        auto sq = [](double x) { return x*x; };
        const double plate = a / std::sqrt(std::sqrt(sq(sq(a)) + sq(sq(knee*t + 1.))));
        const double screen = floor + slope*sq(.68 - q) + tail/(1. + sq(a/(width*t + 1.)))
                            + capture/(1. + sq(sq(a/(length*t + 1.))));
        return {base*plate, base*screen};
    }
};
} // namespace beam_detail

inline std::array<double, 2> V6V6GT(double a, double g, double s) noexcept {
    constexpr beam_detail::Beam model{
        32.728541264, 6.4424569255, -20.761210814, .036147430146, .01, 50., .10081253266,
        .001, 0., .18323174344, 1.6065512438, .4993112214, .06630370009, -15., .7, 0.};
    return model(a, g, s);
}

inline std::array<double, 2> KT88(double a, double g, double s) noexcept {
    constexpr beam_detail::Beam model{
        112.59945285, 10.270648758, 10.593304952, .19154825839, .69711142297, .60018681824, .14459545756,
        .005118084254, .18337950699, .22798055749, .40128730622, .34047498783, .029349251438,
        64.980622656, .25631548159, .34454885007};
    return model(a, g, s);
}
} // namespace tubes
