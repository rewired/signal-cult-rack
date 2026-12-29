#include "../src/tape/engine.hpp"
#include "../src/tape/clock.hpp"
#include <cassert>
#include <cstdio>

using namespace tape;

constexpr int sr = 48000;
constexpr int lap = 2 * sr;

Controls saw() {
    Controls c{};
    c[Speed] = c[Spacing] = c[Mix] = .5f;
    c[Head1] = .83f;
    c[Head2] = .58f;
    c[Head3] = .4f;
    c[Wear] = .1f;
    return c;
}

Stereo burst(int i) {
    float x = i < 2400 ? .16f * (2 * (i % 180) / 180.f - 1) : 0;
    return {x, -x};
}

int main() {
    Deck d;
    d.prepare(sr);
    HeadPositions delays{6000, 12000, 24000};
    Transport play{true, false, false, false, false, false};
    // No REC at any point. Three taps, including delays beyond the entire loop.
    for (auto source : {EchoSource::Live, EchoSource::Tape, EchoSource::Both}) {
        d.reset();
        d.echoSource = source;
        auto c = saw();
        for (int i = 0; i <= 25000; ++i) {
            auto out = d.process(sr, burst(i), c, play, regular, 6000, delays);
            assert(out.loop.l == 0 && out.echo.l == -out.echo.r);
            if (source == EchoSource::Tape || i < 6000)
                assert(out.echo.l == 0);
            else if (i == 6030 || i == 12030 || i == 24030)
                assert(std::abs(out.echo.l) > .005f);
        }
    }
    // A silent input plays the recorded track into the Tape and Both sends.
    for (auto source : {EchoSource::Live, EchoSource::Tape, EchoSource::Both}) {
        d.reset();
        d.echoSource = source;
        auto c = saw();
        double wet = 0, dry = 0;
        for (int i = 0; i < 2 * lap; ++i) {
            auto t = play;
            t.record = i < lap;
            auto out = d.process(sr, burst(i), c, t, regular, lap, delays);
            if (i >= lap) {
                dry += out.loop.l * out.loop.l;
                wet += out.echo.l * out.echo.l;
            }
        }
        assert(dry > 1);
        assert(source == EchoSource::Live ? wet < 1.e-5 : wet > 1);
    }
    d.echoSource = EchoSource::Live;
    // The test patch records one bar. Identical audio must survive changes to
    // feedback during capture and PLAY. Only an explicit print changes it.
    std::vector<float> reference(lap);
    for (int test = 0; test < 4; ++test) {
        d.reset();
        d.printEcho = test == 3;
        auto c = saw();
        double delta = 0, repeats = 0;
        for (int i = 0; i < 2 * lap; ++i) {
            auto t = play;
            t.record = i < lap;
            c[Feedback] = (test == 1 || (test == 2 && !t.record)) ? .8f : 0.f;
            auto out = d.process(sr, burst(i % lap), c, t, regular, lap, delays);
            if (i >= lap) {
                if (!test)
                    reference[i - lap] = out.loop.l;
                delta += std::abs(out.loop.l - reference[i - lap]);
                if (i > lap + 31000)
                    repeats += out.echo.l * out.echo.l;
            }
        }
        assert(test == 3 ? delta > 1 : delta == 0);
        if (test == 2)
            assert(repeats > .01);
    }
    d.printEcho = false;
    // A clocked take must leave a live echo in flight.
    d.reset();
    for (int i = 0; i <= 6030; ++i) {
        auto t = play;
        t.record = i >= 3000;
        auto out = d.process(sr, burst(i), saw(), t, regular, lap, delays, i == 3000);
        if (i == 6030)
            assert(std::abs(out.echo.l) > .01);
    }
    // Compare decay with one, three and coincident heads and with record drive.
    for (int mode = 0; mode < 5; ++mode) {
        d.reset();
        auto c = saw();
        c[Feedback] = mode == 0 ? .8f : 1.f;
        if (mode == 1)
            c[Head2] = c[Head3] = 0;
        if (mode >= 3)
            c[Drive] = 1;
        double energy[6]{};
        for (int i = 0; i < sr * 6; ++i) {
            auto out = d.process(sr, burst(i), c, play, regular, lap,
                                 mode == 4 ? HeadPositions{6000, 6000, 6000} : delays);
            assert(std::abs(out.echo.l) <= 1);
            energy[i / sr] += 25 * out.echo.l * out.echo.l;
        }
        std::printf("Saw mode %d, first and last second %.6f -> %.6f V RMS\n", mode,
                    std::sqrt(energy[0] / sr), std::sqrt(energy[5] / sr));
        assert(energy[0] > 1 && energy[5] < .05 * energy[0]);
    }
    puts("Tape saw regression passed");
}
