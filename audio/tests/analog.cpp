// g++ -std=c++20 -O2 audio/tests/analog.cpp -o build/analog-test
#include "../src/analog/layout.hpp"
#include <cassert>
#include <cstdio>
#include <random>
using namespace analog;
template <class T> Controls defaults() {
    Controls p{};
    int i = 0;
    for (auto& c : Layout<T>::controls)
        p[i++] = c.initial;
    return p;
}
template <class T> void stress(double fs) {
    T core{};
    std::mt19937 rng(1244);
    Frame in{};
    Controls p{};
    double energy = 0;
    for (int k = 0; k < 20000; k++) {
        if (k % 43 == 0) {
            int i = 0;
            for (auto& c : Layout<T>::controls)
                p[i++] = mix(c.low, c.high, (rng() % 3) * .5);
        }
        for (double& x : in)
            x = (int(rng() % 2401) - 1200) * .01;
        auto out = core.tick(fs, in, p);
        for (double x : out) {
            assert(std::isfinite(x) && std::abs(x) < 500);
            energy += x * x;
        }
    }
    assert(energy > 0);
}
int main() {
    for (double fs : {44100., 48000., 96000., 192000.}) {
        stress<PoleMix15>(fs);
        stress<OptoDyn>(fs);
        stress<SlewClip>(fs);
        stress<HPLPMatrix>(fs);
        stress<TieglideCV>(fs);
        stress<TieglideBass>(fs);
        stress<PitchTrace>(fs);
        auto m = defaults<PoleMix15>();
        m[1] = 0;
        m[2] = 0;
        m[4] = 0;
        PoleMix15 morph;
        Frame out{};
        for (int i = 0; i < fs * .02; i++)
            out = morph.tick(fs, {.01, 0}, m);
        assert(std::abs(out[0] - .01) < 1e-6 && out[1] == 0);
        m[2] = 1;
        assert(std::abs(morph.tick(fs, {.01, 0}, m)[0]) < 1e-6);
        auto a = defaults<OptoDyn>();
        OptoDyn comp;
        for (int i = 0; i < fs * .1; i++)
            out = comp.tick(fs, {5, 0}, a);
        double shortMemory = out[4];
        assert(out[2] > 1);
        for (int i = 0; i < fs; i++)
            out = comp.tick(fs, {5, 0}, a);
        assert(out[4] > shortMemory * 2);
        out = comp.tick(fs, {0, 0, 0, 0, 1}, a);
        assert(out[4] == 0);
        TieglideCV art;
        TieglideBass venom;
        auto t = defaults<TieglideCV>(), v = defaults<TieglideBass>();
        t[8] = v[8];
        for (int i = 0; i < 4000; i++) {
            Frame in = {i > 500 ? 1. : 0., i < 2500 ? 1. : 0., 9, 0, 1};
            auto e = art.tick(fs, in, t);
            auto y = venom.tick(fs, in, v);
            for (int j = 2; j < 6; j++)
                assert(e[j] == y[j]);
            if (i == 501)
                assert(e[0] > 0 && e[0] < 1);
            if (i == 2800)
                assert(e[1] == 0 && e[5] > 0);
        }
        for (double sign : {-1., 1.}) {
            HPLPMatrix matrix;
            for (int i = 0; i < fs; ++i) {
                auto result = matrix.tick(fs, {i ? 0. : sign},
                                          {150,.5,2200,.45,.15,0,1,1,1,0});
                if (i > fs * .9) assert(std::abs(result[0]) < .001);
            }
        }
        Pedal pedal;
        double inputPower = 0, outputPower = 0;
        for (int i = 0; i < fs / 2; ++i) {
            double x = .001 * std::sin(2 * pi * 4000 * i / fs);
            double y = pedal.tick(x, fs, {0,1,0,.5,0,12000,1,1,1,5});
            if (i >= fs / 4) {
                inputPower += x*x;
                outputPower += y*y;
            }
        }
        assert(std::abs(10 * std::log10(outputPower / inputPower) + 9) < .1);
        for (double hz : {65.40639, 110., 261.625565, 440., 880.}) {
            PitchTrace analyzer;
            auto p = defaults<PitchTrace>();
            int triggers = 0;
            bool high = false;
            for (int i = 0; i < fs * .35; i++) {
                out = analyzer.tick(fs, {4 * std::sin(2 * pi * hz * i / fs)}, p);
                if (out[3] > 0 && !high)
                    ++triggers;
                high = out[3] > 0;
            }
            double cents = 1200 * (out[1] - std::log2(hz / 261.625565));
            std::printf("%.0f Hz, %.2f Hz input, %+.2f cents, confidence %.2f\n", fs, hz, cents, out[5] / 10);
            std::fflush(stdout);
            assert(out[5] > 8 && std::abs(cents) < 15 && triggers > 0);
        }
    }
    puts("Analog suite PASS");
}
