#include "../src/strangepact/engine.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace strangepact;
int main() {
    Engine e;
    Settings s;
    constexpr float dt = 1.f / 48000;
    for (int model = 0; model < 4; ++model) {
        s.model[0] = model;
        e.reset();
        double power = 0;
        int edges = 0;
        for (int i = 0; i < 96000; ++i) {
            e.tick(s, dt, false);
            if (i >= 48000)
                power += e.voice[0].audio * e.voice[0].audio;
            if (i == 0)
                assert(e.trigger == 0);
            edges += e.trigger >= .001f;
        }
        printf("Model %d RMS %.3f V, %d events\n", model, std::sqrt(power / 48000), edges);
        assert(power > 48 && edges > 0);
    }
    // Each model must be audible with either column's defaults, even in isolation.
    for (int model = 0; model < 4; ++model) {
        s.model[0] = s.model[1] = model;
        s.p[Couple] = 0;
        e.reset();
        double power[2] = {};
        for (int i = 0; i < 240000; ++i) {
            e.tick(s, dt, false);
            if (i >= 192000)
                for (int j = 0; j < 2; ++j)
                    power[j] += e.voice[j].audio * e.voice[j].audio;
        }
        assert(power[0] > 480 && power[1] > 480);
    }
    s = Settings{};
    s.p[Delay] = .55f;
    e.reset();
    for (int i = 0; i < 10000; ++i)
        e.tick(s, dt, i == 97);
    auto end = e;
    e.reset();
    for (int i = 0; i < 10000; ++i)
        e.tick(s, dt, i == 97);
    assert(e.left == end.left && e.right == end.right && e.activity == end.activity);
    for (int mode = 0; mode < 6; ++mode)
        for (int model = 0; model < 4; ++model) {
            s.mode = mode;
            s.model[0] = model;
            s.model[1] = (model + 1) % 4;
            std::fill_n(s.p, Count, 1.f);
            s.in[0] = std::numeric_limits<float>::quiet_NaN();
            for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
                e.reset();
                for (int i = 0; i < 10000; ++i) {
                    s.in[1] = i % 2 ? 100 : -100;
                    e.tick(s, 1 / rate, i % 131 == 0);
                    assert(std::abs(e.left) <= 5 && std::abs(e.right) <= 5);
                    assert(e.activity >= 0 && e.activity <= 1);
                    for (auto v : e.voice)
                        assert(std::abs(v.pos.x) <= 2 && std::abs(v.pos.y) <= 2 && std::abs(v.pos.z) <= 2);
                }
            }
        }
}
