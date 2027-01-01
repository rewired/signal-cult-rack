#include "../src/drums/voice.hpp"
#include <cassert>
#include <cstdio>

using namespace drums;

template <Instrument I> void check(float rate, Machine m) {
    Voice<I> a, b;
    assert(a.next() == 0);
    a.strike(rate, m, .5f, .5f, .5f, .5f, 1, 1);
    b.strike(rate, m, .5f, .5f, .5f, .5f, 1, .5f);
    double energy = 0;
    for (int j = 0; j < 2 * rate; ++j) {
        float s = a.next();
        assert(std::isfinite(s) && std::abs(s) <= 2);
        assert(std::abs(s - 2 * b.next()) < .00001f);
        energy += s * s;
    }
    assert(energy > .0001 * rate && a.next() == 0);
    for (int j = 0; j < 5000; ++j) {
        if (j % 17 == 0)
            a.strike(rate, Machine(j % 3), j & 1, (j >> 1) & 1, 1, 1, 1, 1, true);
        float s = a.next();
        assert(std::isfinite(s) && std::abs(s) <= 2);
    }
    if constexpr (I == Hats) {
        a = {};
        b = {};
        a.strike(rate, m, .5f, .5f, .5f, .5f, 1, 1, true);
        b.strike(rate, m, .5f, .5f, .5f, .5f, 1, 1, false);
        for (int i = 0; i < rate * .4f; ++i) {
            a.next();
            b.next();
        }
        assert(a.env > .01f && b.next() == 0);
        a.strike(rate, m, .5f, .5f, .5f, .5f, 1, 1, false);
        for (int i = 0; i < rate * .4f; ++i)
            a.next();
        assert(a.next() == 0);
    }
}

template <Instrument I> void render(FILE* file, Machine m) {
    Voice<I> v;
    for (int j = 0; j < 48000; ++j) {
        if (j == 0 || j == 24000)
            v.strike(48000, m, .5f, .5f, .5f, .5f, .8f, j == 0 ? 1.f : .7f, j == 0);
        float sample = v.next();
        std::fwrite(&sample, sizeof(sample), 1, file);
    }
}

int main(int argc, char** argv) {
    for (float rate : {44100.f, 48000.f, 96000.f, 192000.f})
        for (auto m : {Six, Eight, Nine}) {
            check<Kick>(rate, m);
            check<Snare>(rate, m);
            check<Hats>(rate, m);
        }
    Voice<Hats> reference, oversampled;
    reference.strike(48000, Nine, .5f, .5f, .5f, .5f, 1, 1);
    oversampled = reference;
    oversampled.changeRate(192000);
    for (int i = 0; i < 2048; ++i) {
        reference.next();
        for (int n = 0; n < 4; ++n) oversampled.next();
        assert(reference.seed == oversampled.seed);
        assert(std::abs(reference.env - oversampled.env) < .0003f);
    }
    oversampled.changeRate(48000);
    assert(std::abs(reference.step[0] - oversampled.step[0]) < 1e-7f);
    Voice<Snare> snare;
    snare.strike(48000, Nine, .5f, .5f, .5f, .5f, 1, 1);
    auto step = snare.step[0];
    for (int i = 0; i < 2048; ++i) snare.next();
    snare.changeRate(96000);
    assert(std::abs(snare.step[0] * 2 - step) < 1e-7f);
    for (int i = 0; i < 48000; ++i) snare.next();
    assert(snare.crossfade == 0 && snare.transient == 0);
    std::puts("36 voice/rate checks passed");
    if (argc == 2) {
        FILE* file = std::fopen(argv[1], "wb");
        if (!file)
            return 1;
        for (auto m : {Six, Eight, Nine}) {
            render<Kick>(file, m);
            render<Snare>(file, m);
            render<Hats>(file, m);
        }
        return std::fclose(file) != 0;
    }
}
