#include "../src/tubes/calibrated.hpp"
#include <cassert>
#include <cstdio>

using namespace tubes;
namespace {
// Isolate the voltage lookup grid from the interpolation of the published curves.
struct Direct : Mounted6P1 {
    static Currents currents(double p, double g) { return Nutube6P1::currents(p, g); }
};
struct Centered : Mounted6P1 {
    static Currents currents(double p, double g) {
        return interpolateCurrents(p, g, [](double l, double r) {
            if (l * r <= 0)
                return 0.;
            return std::copysign(std::min({std::abs(l + r) / 2, 2 * std::abs(l), 2 * std::abs(r)}), l);
        });
    }
};
const CurrentTable centeredMap{Centered{}};
struct Trial : Mounted6P1 {
    static Currents currents(double p, double g) { return centeredMap.read(p, g); }
};

// Coherent 1 kHz acquisition. Average complete cycles before projecting onto
// harmonic bins so neither DC nor slow capacitor settling counts as THD.
struct Spectrum {
    double rms, total, h2, h3, thd;
};
Spectrum analyze(const double* v, int period) {
    double amps[21]{}, sum = 0;
    for (int k = 1; k <= 20; ++k) {
        double x = 0, y = 0;
        for (int i = 0; i < period; ++i) {
            double phase = 6.283185307179586 * i * k / period;
            x += v[i] * std::sin(phase);
            y += v[i] * std::cos(phase);
        }
        amps[k] = std::hypot(x, y) * std::sqrt(2.) / period;
        if (k > 1)
            sum += amps[k] * amps[k];
    }
    assert(amps[1] > 0);
    return {amps[1], std::sqrt(sum + amps[1] * amps[1]), 100 * amps[2] / amps[1], 100 * amps[3] / amps[1], 100 * std::sqrt(sum) / amps[1]};
}

template <class Device>
Spectrum run(const char* label, double rail, double bias, double input, Follower fet = {},
             int period = 96, double load = 330e3) {
    BufferedStage<Device> circuit;
    circuit.q1 = circuit.q2 = fet;
    typename BufferedStage<Device>::Settings s{rail, bias, load};
    auto dc = circuit.reset(s).tube;
    assert(dc.valid && period >= 48 && period <= 192);
    double wave[192]{}, samples[3][192]{};
    for (int i = 0; i < period; ++i)
        wave[i] = input * std::sqrt(2.) * std::sin(6.283185307179586 * i / period);
    for (int cycle = 0; cycle < 2100; ++cycle)
        for (int i = 0; i < period; ++i) {
            auto a = circuit.process(s, wave[i], period * 1000.);
            assert(a.tube.valid);
            if (cycle >= 2000) {
                samples[0][i] += a.tube.grid / 100;
                samples[1][i] += a.tube.plate / 100;
                samples[2][i] += a.audio / 100;
            }
        }
    auto g = analyze(samples[0], period), p = analyze(samples[1], period), o = analyze(samples[2], period);
    if (!label)
        return o;
    printf("%-9s %3d %2g %3g %.3f %.3f %.3f %.3f %.3f %.2f %.3f %.3f %.3f %.3f %.3f\n", label,
           period, rail, load / 1000, bias, dc.grid, input, o.rms, o.total, 20 * std::log10(o.rms / input),
           g.h2, p.h2, o.h2, o.h3, o.thd);
    return o;
}
} // namespace

int main() {
    puts("model     kHz V  kohm trim gridDC inV outH1 outRMS dB gridH2 plateH2 outH2 outH3 THD%");
    constexpr double trim = Fitted6P1::trim;
    Follower fitted{Fitted6P1::pinch, Fitted6P1::idss};
    for (double v : {5., 12., 30.}) {
        for (double db : {-20., -15., -10., -8., -5., -3., 0.}) {
            double rms = .775 * std::pow(10., db / 20.);
            auto b = run<Calibrated6P1>("B", v, trim, rms, fitted);
            if (v == 12 && db == -10) {
                assert(std::abs(b.thd - .73) < .1 && std::abs(b.total - 1.23) < .07);
                auto exact = run<Fitted6P1>("B-direct", v, trim, rms, fitted);
                assert(std::abs(exact.thd - b.thd) < .02);
            }
            // Hold-out levels read from Korg p. 7, excluded from fitting.
            if (db == -15 || db == -8) {
                double target = db == -15 ? (v == 5 ? 2.24 : v == 12 ? .36 : .47)
                                          : (v == 5 ? 6.89 : v == 12 ? 1.08 : 1.16);
                assert(std::abs(b.thd - target) < .25 * target);
            }
        }
    }
    for (double r : {100e3, 220e3}) {
        auto m = run<Calibrated6P1>("B-load", 12, trim, .245, fitted, 96, r);
        assert(std::abs(20 * std::log10(m.rms / .245) - (r == 100e3 ? 9 : 13)) < .5);
    }
    for (double v : {12., 24.}) {
        run<Calibrated6P1>("B", v, trim, .5, fitted);
        run<Calibrated6P1>("B-fixed", v, 2.5, .5, fitted);
        double lo = 0., hi = 1.5, goal = v == 12 ? 3.1 : 6.5;
        for (int i = 0; i < 10; ++i) {
            double mid = (lo + hi) / 2;
            auto hit = run<Calibrated6P1>(nullptr, v, trim, mid, fitted);
            (hit.total < goal ? lo : hi) = mid;
        }
        run<Calibrated6P1>("B-match", v, trim, (lo + hi) / 2, fitted);
    }
    auto a = run<Mounted6P1>("rack", 12, 2.5, .245);
    auto d = run<Direct>("direct", 12, 2.5, .245);
    auto hi = run<Mounted6P1>("rate", 12, 2.5, .245, {}, 192);
    assert(std::abs(a.thd - d.thd) < .02 && std::abs(a.thd - hi.thd) < .02);
    double loBias = 2.5, hiBias = 3.3;
    for (int i = 0; i < 20; ++i) {
        double b = (loBias + hiBias) / 2;
        BasicCircuit c;
        auto dc = c.reset({12, b, 330e3}).tube;
        assert(dc.valid);
        (dc.grid < 2.5 ? loBias : hiBias) = b;
    }
    run<Mounted6P1>("grid2.5", 12, hiBias, .5);
    run<Trial>("both", 5, 2., .245);
    run<Trial>("slope", 12, 2.5, .245);
    run<Mounted6P1>("trim", 12, 2., .245);
    run<Trial>("both", 12, 2., .245);
    Follower pair{.8, .002};
    for (double v : {5., 12., 30.}) {
        for (double input : {.0775, .245, .436, .775}) {
            run<Mounted6P1>("rack", v, 2.5, input);
            auto t = run<Trial>("trial", v, 2., input, pair);
            if (v == 12 && input == .245)
                assert(t.thd < 1 && t.thd > .5 && std::abs(t.rms - 1.2) < .12);
        }
    }
    for (double r : {100e3, 220e3})
        run<Trial>("trial", 12, 2., .245, pair, 96, r);
    for (double v : {12., 24.}) {
        run<Mounted6P1>("rack", v, 2.5, .5);
        run<Trial>("trial", v, 2., .5, pair);
        run<Mounted6P1>("halfOnly", v, 2.5, .25);
        run<Trial>("half", v, 2., .25, pair);
        // Probe the published 5% landmarks using output level, independent
        // of any fixed input attenuation. Compare near the first crossing.
        double target = v == 12 ? 3.1 : 6.5;
        double lo = 0, hi = 1.4;
        for (int i = 0; i < 10; ++i) {
            double mid = (lo + hi) / 2;
            auto hit = run<Trial>(nullptr, v, 2., mid, pair);
            (hit.total < target ? lo : hi) = mid;
        }
        auto hit = run<Trial>("landmark", v, 2., (lo + hi) / 2, pair);
        assert(std::abs(hit.total - target) < .02);
    }
}
