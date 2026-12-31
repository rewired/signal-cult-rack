#include "../src/tubes/calibrated.hpp"
#include <cassert>
#include <cstdio>
using namespace tubes;
constexpr double tau = 6.283185307179586;
struct Reading {
    double rms, thd, gain;
};
Reading measure(BasicCircuit::Settings s, double rms, double rate = 48000, double freq = 1000) {
    BasicCircuit fx;
    assert(fx.reset(s).tube.valid);
    int window = int(rate / 10);
    double x = 0, y = 0, sq = 0, dc = 0;
    for (int i = 0; i < window * 10; i++) {
        double phi = tau * freq * i / rate;
        auto sample = fx.process(s, rms * std::sqrt(2.) * std::sin(phi), rate);
        assert(sample.tube.valid);
        if (i < window * 9)
            continue;
        double v = sample.audio;
        x += v * std::sin(phi);
        y += v * std::cos(phi);
        sq += v * v;
        dc += v;
    }
    double h1 = std::hypot(x, y) * std::sqrt(2.) / window;
    double power = sq / window - (dc / window) * (dc / window);
    return {std::sqrt(power), 100 * std::sqrt(std::max(0., power - h1 * h1)) / h1, 20 * std::log10(h1 / rms)};
}

int main() {
    for (int i = 1; i < 300; ++i)
        for (int j = 1; j < 40; ++j) {
            auto a = Nutube6P1::currents(i * .1, j * .1), b = Mounted6P1::currents(i * .1, j * .1);
            assert(std::abs(a.plate - b.plate) < .25e-6 && std::abs(a.grid - b.grid) < .1e-6);
        }
    // Korg Basic Circuit p.6. Gain values are approximate and the bias
    // trim is unspecified. Hold it fixed across the sweep.
    struct Point {
        double rail, kOhms, db;
    };
    for (Point t : {Point{5, 330, 9}, {12, 100, 9}, {12, 220, 13}, {12, 330, 14}, {30, 330, 17}}) {
        auto m = measure({t.rail, 2.5, t.kOhms * 1e3}, .245, 96000);
        printf("%gV %gk: %.2fdB (target %g), residual %.2f%%\n", t.rail, t.kOhms, m.gain, t.db, m.thd);
        assert(std::abs(m.gain - t.db) < (t.rail == 5 ? 3.2 : .8));
    }
    for (double v : {12., 24.}) {
        auto m = measure({v, 2.5, 330e3}, .5, 96000);
        printf("Independent check %gV: %.3f Vrms / %.2f%%\n", v, m.rms, m.thd);
        assert(m.rms > 2 && m.rms < 4 && m.thd < 8);
    }
    // Korg p. 7, voltage sweep at -10 dBu. Check the audio band at the
    // Rack 48 kHz internal 2x rate, without the host resampling filters.
    for (double hz : {100., 1000., 10000., 20000.}) {
        auto m = measure({}, .245, 96000., hz);
        printf("%g Hz: %.3f dBu out\n", hz, 20 * std::log10(m.rms/.775));
        assert(m.rms > 0 && std::isfinite(m.gain));
    }
    for (double v : {5., 9., 12., 24., 30.})
        for (double load : {100e3, 220e3, 330e3})
            for (int i = 0; i <= 33; ++i) {
                CalibratedCircuit c;
                double bias = i / 10.;
                auto op = c.reset({v, bias, load}).tube;
                assert(op.valid && op.plate >= 0 && op.plate <= v + 1e-6);
                assert(op.grid <= bias + 1e-6 && op.current.grid >= 0);
                assert(std::abs(op.current.plate - (v - op.plate) / load) < 1e-12);
            }
    auto stress = [](auto stage) {
        for (double rate : {44100., 48000., 96000., 192000.}) {
            auto c = stage;
            auto initial = c.reset({});
            assert(initial.tube.valid);
            auto copy = c;
            assert(!c.process({}, NAN, rate).tube.valid);
            assert(c.process({}, 1, rate).audio == copy.process({}, 1, rate).audio);
            int failed = 0;
            for (int i = 0; i < 24000; i++) {
                double x = std::sin(tau * 53 * i / rate);
                auto s = c.process(
                    {17.5 + 12.5 * x, 1.65 * (1 + std::sin(.01 * i)), 215e3 + 115e3 * std::cos(.03 * i)},
                    i < 12000 ? 5 * std::sin(.9 * i) : 0, rate);
                assert(std::isfinite(s.audio));
                failed += !s.tube.valid;
            }
            printf("%g Hz stress: %d failures\n", rate, failed);
            if (failed)
                return false;
        }
        return true;
    };
    if (!stress(BasicCircuit{}) || !stress(CalibratedCircuit{}))
        return 1;
}
