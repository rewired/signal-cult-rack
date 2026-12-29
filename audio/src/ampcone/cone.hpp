#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace cone {
struct Driver {
    // SI units. Illustrative paper driver, not a measured transducer.
    double mass = .018, stiffness = 4800, damping = 2.4, motor = 8;
    double resistance = 6.2, inductance = .00055, stroke = .003;
    double nonlinear = 1, asymmetry = .22, breakup = 1, heat = 1;
    double thermalSeconds = 12, thermalKelvinPerWatt = 2;
    double sourceOhms = 0; // Series resistance outside the voice coil.
};

struct Mode {
    double b, a1, a2, z1 = 0, z2 = 0;
    Mode(double fs, double hz, double q, double gain) {
        const double w = 6.283185307179586 * hz / fs;
        const double a = std::sin(w) / (2 * q);
        b = gain * a / (1 + a);
        a1 = -2 * std::cos(w) / (1 + a);
        a2 = (1 - a) / (1 + a);
    }
    double tick(double x) {
        const double y = b * x + z1;
        z1 = z2 - a1 * y;
        z2 = -b * x - a2 * y;
        return y;
    }
};

// Odd phase of a 33-tap Kaiser halfband FIR. The other phase is a delay.
struct Phase {
    double history[16]{};
    int head = 0;
    double push(double x) {
        constexpr double h[] = {-.00039438, .00176022, -.00503723, .01162430,
                                -.02374143, .04605688, -.09459878, .31431866};
        head = (head + 15) & 15;
        history[head] = x;
        double y = 0;
        for (int j = 0; j < 8; ++j)
            y += h[j] * (history[(head + j) & 15] + history[(head + 15 - j) & 15]);
        return y * (.25 / 0.24998824000000003);
    }
    double delay() const { return history[(head + 8) & 15]; }
};

template <int Factor> class Speaker {
    static_assert(Factor == 1 || Factor == 2);
    Driver p;
    double dt, thermalStep, ir, halfDt, pole, lp1 = 0, lp2 = 0;
    std::array<Mode, 6> modes;
    Phase up, even, odd;
    double previousOdd = 0, rawPole = 0;

    double step(double volts) {
        // Freeze the secant stiffness and reciprocal motor at predicted mid-stroke.
        // Solve both midpoint equations together, including back EMF.
        const double r = (x + halfDt * v) / p.stroke;
        const double k = p.stiffness * (1 + p.nonlinear * (.55 * r * r + p.asymmetry * r));
        const double bl = p.motor / (1 + p.nonlinear * .38 * r * r);
        const double re = p.resistance * (1 + .00393 * temperature);
        const double inv = 1 / (ir + re + p.sourceOhms);
        const double freeCurrent = (volts + ir * current) * inv;
        const double mr = p.mass / halfDt;
        const double vm = (mr * v + bl * freeCurrent - k * x) / (mr + p.damping + k * halfDt + bl * bl * inv);
        const double im = freeCurrent - bl * inv * vm;
        acceleration = (vm - v) / halfDt;
        current = 2 * im - current;
        x += dt * vm;
        v = 2 * vm - v;
        power = re * im * im;
        temperature += thermalStep * (p.heat * p.thermalKelvinPerWatt * power - temperature);
        return acceleration;
    }

  public:
    double raw = 0;
    void updateMechanical(const Driver& driver) {
        p.mass = driver.mass;
        p.stiffness = driver.stiffness;
        p.damping = driver.damping;
        p.motor = driver.motor;
        p.asymmetry = driver.asymmetry;
        p.breakup = driver.breakup;
        p.heat = driver.heat;
        p.sourceOhms = driver.sourceOhms;
    }
    // End-of-step position, velocity, current and temperature rise. Midpoint acceleration and loss.
    double x = 0, v = 0, current = 0, temperature = 0, acceleration = 0, power = 0;
    Speaker(double fs, Driver driver)
        : p(driver), dt(1 / (fs * Factor)), thermalStep(dt / p.thermalSeconds), ir(2 * p.inductance / dt),
          halfDt(dt / 2), pole(1 - std::exp(-6.283185307179586 * 5200 / fs)), modes{{{fs, 870, 3, .45},
                                                                                     {fs, 1510, 5, -.43},
                                                                                     {fs, 2150, 7, .85},
                                                                                     {fs, 2840, 9, 1.4},
                                                                                     {fs, 3690, 6, -.55},
                                                                                     {fs, 4460, 10, 1.1}}} {}

    double process(double volts) {
        double a;
        if constexpr (Factor == 2) {
            const double half = 2 * up.push(volts);
            even.push(step(up.delay()));
            a = .5 * even.delay() + odd.push(previousOdd);
            previousOdd = step(half);
        } else {
            a = step(volts);
        }
        // Relative on-axis pressure proxy. Modal filter bank at host rate.
        rawPole += pole * (a - rawPole);
        raw += pole * (rawPole - raw);
        double sum = 0;
        for (auto& mode : modes)
            sum += mode.tick(a);
        lp1 += pole * (a + p.breakup * sum - lp1);
        lp2 += pole * (lp1 - lp2);
        return lp2;
    }
};
} // namespace cone
