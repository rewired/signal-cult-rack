#include "../src/tubes/ecc83_coupled.hpp"
#include <cassert>
#include <cstdio>

using namespace tubes;
template<class Stage> void burst(const char* name, int hz) {
    Stage stage;
    auto dc = stage.process({}, 0., 96000);
    double lo = 0, hi = 0, peak = 0, shift = 0;
    for (int i = 0; i < 20160; ++i) {
        double x = i < 960 ? 4 * std::sin(6.28318530718 * hz * i / 96000) : 0.;
        auto y = stage.process({}, x, 96000);
        assert(y.tube.valid);
        if (i < 960) {
            lo = std::min(lo, y.audio);
            hi = std::max(hi, y.audio);
            peak = std::max(peak, y.tube.current.grid);
            shift = stage.inputCap + dc.tube.grid;
        }
    }
    printf("%s %d Hz: %.1f / %.1f V, %.2f uA, %.4f V shift\n",
           name, hz, lo, hi, peak * 1e6, shift);
    assert(peak > 1e-5 && shift > .2 && std::abs(stage.inputCap + dc.tube.grid) < .001);
}

int main() {
    for (int hz : {500, 1000, 2000}) {
        burst<ECC83Circuit>("A", hz);
        burst<CoupledCircuit>("B", hz);
    }
    auto zero = CoupledECC83{}.currents(100, 0);
    printf("B grid at 0 V: %.3f uA\n", zero.grid * 1e6);
    assert(zero.grid > 18e-6 && zero.grid < 20e-6);
    for (int i = -500; i <= 500; ++i) {
        double g = i * .001;
        auto y = CoupledECC83{}.currents(100, g);
        double k = .002242 * std::pow(std::log1p(std::exp(3.4*(g + 100./103.2)))/3.4, 1.26);
        assert(std::abs(y.grid + y.plate - k) < 1e-8);
        assert(y.grid > 0 && y.plate > 0);
    }
    for (int seed = 0; seed <= 8; ++seed) {
        auto a = CoupledECC83::section(seed, 0).currents(160, -1.3);
        auto b = CoupledECC83::section(seed, 1).currents(160, -1.3);
        assert((a.plate == b.plate) == (seed == 0));
        assert(a.plate == CoupledECC83::section(seed, 0).currents(160, -1.3).plate);
        CoupledCircuit stage;
        stage.stage = TriodeStage<CoupledECC83>(CoupledECC83::section(seed, 0));
        for (int i = 0; i < 50000; ++i) {
            auto y = stage.process({225 + 75*std::sin(.03*i), -2 + 2*std::sin(.02*i),
                                    61e3 + 39e3*std::cos(.07*i)}, 7.2*std::sin(.2*i), 96000);
            assert(y.tube.valid && std::isfinite(y.audio));
        }
    }
    auto current = ECC83::plate;
    double gm = (current(250, -1.99) - current(250, -2.01)) / .02;
    double rp = 2 / (current(251, -2) - current(249, -2));
    printf("250 V, -2 V: %.4f mA, %.3f mS, %.2f kOhm\n", current(250,-2)*1000, gm*1000, rp/1000);
    assert(std::abs(current(250,-2) - .0012) < .00002);
    assert(std::abs(gm - .0016) < .0001 && std::abs(rp - 62500) < 3000);
    for (double rate : {88200., 96000., 192000., 384000.}) {
        ECC83Circuit stage;
        auto dc = stage.process({}, 0., rate);
        assert(dc.tube.valid && std::abs(dc.audio) < 1e-8);
        double power = 0, gridMax = 0;
        int failures = 0;
        for (int i = 0; i < 50000; ++i) {
            double t = 6.28318530718 * 1000 * i / rate;
            ECC83Circuit::Settings s;
            if (i >= 20000)
                s = {225 + 75*std::sin(.03*i), -2 + 2*std::sin(.02*i), 61e3 + 39e3*std::cos(.07*i)};
            auto a = stage.process(s, (i < 20000 ? .1 : 7.2)*std::sin(t), rate);
            failures += !a.tube.valid;
            gridMax = std::max(gridMax, a.tube.current.grid);
            assert(std::isfinite(a.audio) && std::abs(a.audio) < 350);
            if (i >= 10000 && i < 20000)
                power += a.audio*a.audio;
        }
        double gain = std::sqrt(power / 50.);
        printf("%.0f Hz: idle %.3f mA, gain %.2f, peak grid %.2f uA, failures %d\n",
               rate, dc.tube.current.plate*1000, gain, gridMax*1e6, failures);
        assert(gain > 45 && gain < 75 && gridMax > 10e-6 && failures == 0);
    }
}
