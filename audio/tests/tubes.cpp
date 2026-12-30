#include "../src/tubes/nutube6p1.hpp"
#include <cassert>
#include <cstdio>

using namespace tubes;

// An independent linear device with an exact solution, including negative bias.
struct Linear {
    static constexpr Capacitances capacitance{};
    Currents currents(double p, double g) const noexcept { return {p / 1e5 + g * 1e-4, g / 1e5}; }
};

// Korg 6P1 data sheet, Fig. 2. Use the Thevenin equivalent of the plate
// supply and the 10 MOhm probe. Trim bias to the specified resting current.
static void measureGain(double rate) {
    TriodeStage<Nutube6P1> stage;
    double factor = 10e6 / (10e6 + 330e3);
    Load fixture{12 * factor, 330e3 * factor, 0., 10e3, 1e-6};
    double lo = 1.5, hi = 3.5;
    for (int i = 0; i < 32; ++i) {
        fixture.bias = (lo + hi) / 2;
        auto point = stage.reset(fixture);
        assert(point.valid);
        if (point.current.plate < 18.2e-6)
            lo = fixture.bias;
        else
            hi = fixture.bias;
    }
    auto point = stage.reset(fixture);
    assert(point.valid && std::abs(point.current.plate - 18.2e-6) < 1e-11);
    double previous = point.plate, out = 0, power = 0;
    double alpha = rate * .033 / (1 + rate * .033);
    int window = int(rate / 10);
    for (int i = 0; i < window * 3; ++i) {
        double input = .245 * std::sqrt(2.) * std::sin(6.283185307179586 * 1000 * i / rate);
        point = stage.process(fixture, input, rate);
        assert(point.valid);
        out = alpha * (out + point.plate - previous);
        previous = point.plate;
        if (i >= window * 2)
            power += out * out;
    }
    double gain = std::sqrt(power / window) / .245;
    std::printf("Fig. 2, %g Hz: bias %.4f V, gain %.3f\n", rate, fixture.bias, gain);
    assert(gain >= 3.7 && gain <= 6.4);
}

int main() {
    TriodeStage<Linear> linear;
    Load simple{200, 1e5, -2, 1e5, 1e-6};
    auto dc = linear.reset(simple);
    assert(dc.valid && std::abs(dc.grid + 1.) < 1e-8 && std::abs(dc.plate - 105.) < 1e-8);
    auto step = linear.process(simple, 1., 48000.);
    assert(step.valid && std::abs(step.grid + 1. - .048 / .04802) < 1e-9);
    auto nominal = Nutube6P1::currents(12, 2);
    assert(std::abs(nominal.plate - 32e-6) < 1e-6 && std::abs(nominal.grid - 6e-6) < .3e-6);
    // Independent points between stored plate voltages, read at 27 V.
    auto check = Nutube6P1::currents(27, 2.5);
    assert(std::abs(check.plate - 132.8e-6) < 1e-6 && std::abs(check.grid - 15e-6) < .3e-6);
    assert(Nutube6P1::currents(1.5, 3).grid > Nutube6P1::currents(4, 3).grid);
    TriodeStage<Nutube6P1> tube;
    int errors = 0;
    for (double v : {5., 9., 12., 24., 30.})
        for (double ra : {100e3, 220e3, 330e3})
            for (double rg : {10e3, 33e3})
                for (int b = 0; b <= 40; ++b) {
                    Load l{v, ra, b * .1, rg, 10e-6};
                    auto pt = tube.reset(l);
                    if (!pt.valid) {
                        if (++errors < 5)
                            std::printf("failed DC: %g %g %g %g\n", v, ra, rg, l.bias);
                        continue;
                    }
                    assert(std::abs((v - pt.plate) / ra - pt.current.plate) < 1e-12);
                    assert(std::abs((l.bias - pt.grid) / rg - pt.current.grid) < 1e-12);
                }
    std::printf("DC failures: %d\n", errors);
    for (double rate : {44100., 48000., 96000., 192000.}) {
        measureGain(rate);
        for (double v : {12., 24.}) {
            for (double rms : {.245, .5}) {
                Load load{v, 330e3, 2.5, 33e3, 10e-6};
                auto rest = tube.reset(load);
                assert(rest.valid);
                auto copy = tube;
                assert(!tube.process(load, NAN, rate).valid);
                assert(!tube.process(load, 1., 0).valid);
                assert(tube.process(load, .1, rate).plate == copy.process(load, .1, rate).plate);
                double sum[6]{}, cosine[6]{};
                int count = int(rate / 10);
                for (int i = 0; i < count * 5; ++i) {
                    double phi = 6.283185307179586 * 1000 * i / rate;
                    auto p = tube.process(load, rms * std::sqrt(2.) * std::sin(phi), rate);
                    if (!p.valid)
                        ++errors;
                    if (i >= count * 4)
                        for (int k = 1; k <= 5; ++k) {
                            sum[k] += p.plate * std::sin(k * phi);
                            cosine[k] += p.plate * std::cos(k * phi);
                        }
                }
                double fundamental = std::hypot(sum[1], cosine[1]);
                double power = 0;
                for (int k = 2; k <= 5; ++k)
                    power += sum[k] * sum[k] + cosine[k] * cosine[k];
                assert(fundamental > 0 && power > 0 && std::isfinite(power));
                std::printf("%g Hz %g V, %g Vrms in: DC %.3f V, fundamental %.3f Vrms, H2-H5 %.2f %%\n", rate,
                            v, rms, rest.plate, fundamental * std::sqrt(2.) / count,
                            100 * std::sqrt(power) / fundamental);
            }
            Load load{v, 330e3, 2.5, 33e3, 10e-6};
            for (int i = 0; i < 2048; ++i)
                if (!tube.process(load, (i % 7) ? 5. : -5., rate).valid)
                    ++errors;
        }
    }
    std::printf("Total failures: %d\n", errors);
    return errors ? 1 : 0;
}
