#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace tubes {
namespace pentode_detail {
// Compact empirical model, calibrated by tests/fit_pentodes.py.
// The two transitions use different scales. At low plate voltage the
// plate loses current and interception by the screen increases.
struct Fit {
    double mu, bias, soft, gain, slope, k0, k1, roll, width;
    double ratio, decline, surge, wide, flatten, shoulder, trim;
};

inline std::array<double, 2> evaluate(const Fit& p, double a, double g, double s) noexcept {
    if (!std::isfinite(a) || !std::isfinite(g) || !std::isfinite(s) || s <= 0.)
        return {};
    a = std::clamp(a, 0., 2000.);
    s = std::min(s, 1000.);
    g = std::clamp(g, -250., 0.);
    double b = (g + .054*s) / 6.;
    double x = s / p.mu + g + p.bias + p.trim / (1. + b*b);
    double u = .5 * (x + std::sqrt(x*x + p.soft*p.soft));
    double emit = .001*p.gain*u*std::sqrt(u) * s/(s + 1.) * (1. + p.flatten*u)/(1. + .04*u);
    double t = a / (p.k0 + p.k1*u);
    double knee = 1. / (1. + t*(t + p.roll));
    double v = a / (p.width*s + 1.);
    double wing = 1. / (1. + v*v);
    double ia = emit * (1. - knee) * (1. - p.wide*wing)
                * (1. + p.slope*(a - s)/(1. + u + p.slope*s));
    double ig = emit * (p.ratio / (1. + p.decline*a) + p.surge*knee + p.shoulder*wing);
    return {ia, ig};
}
} // namespace pentode_detail

// Cathode-relative plate, control grid and screen volts -> plate and screen amps.
// G1 collection above zero is handled by the external stage.
inline std::array<double, 2> EL84(double a, double g, double s) noexcept {
    constexpr pentode_detail::Fit fit{
        17.11759338, -4.120867467, 3.380980108, 5.018502121, .003772818588,
        .1, .4764976224, 1.512196749, .1100167398, .1212926227,
        .0003433233, .3385289226, .3246761468, .02286239845, .1813331839, 2.
    };
    return pentode_detail::evaluate(fit, a, g, s);
}

inline std::array<double, 2> EL34(double a, double g, double s) noexcept {
    constexpr pentode_detail::Fit fit{
        11.80416437, -.1681443303, 12., 1.64013797, .00538652892,
        12.86897471, 0., .1, .2596113745, .1279269556,
        0., .15, .5, .1009392557, .25, 1.628835715
    };
    return pentode_detail::evaluate(fit, a, g, s);
}
} // namespace tubes
