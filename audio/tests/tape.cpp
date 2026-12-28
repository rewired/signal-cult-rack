#include "../src/tape/engine.hpp"
#include <cassert>
#include <cstdio>

using namespace tape;

int main() {
    Deck deck;
    deck.model = {false, false, false}; // Exact timing of the reference path.
    for (int sr : {44100, 48000, 96000, 192000}) {
        for (bool reverse : {false, true}) {
            for (float speed : {0.f, .5f, 1.f}) {
                deck.reset();
                Controls c{};
                c[Speed] = speed;
                c[Head1] = c[Head2] = c[Head3] = 1;
                c[Mix] = 1;
                Transport t{true, true, false, reverse, false, false};
                int period = int(sr / std::exp2(4 * speed - 2));
                int taps = 0;
                for (int i = 0; i < period; ++i) {
                    auto o = deck.process(sr, i == 0 ? Stereo{1, -1} : Stereo{}, c, t);
                    assert(o.end == (i == period - 1));
                    // The last fractional cell interpolates into the loop start.
                    if (i <= period - 4)
                        assert(o.loop.l == 0 && o.loop.r == 0);
                    assert(o.mix.l == o.echo.l && o.echo.r == -o.echo.l);
                    for (int j = 1; j <= 3; ++j)
                        if (i == int(std::round(period * .02 * j)) && o.echo.l > .02f)
                            ++taps;
                }
                assert(taps == 3);
                t.record = false;
                assert(deck.process(sr, {}, c, t).loop.l > .25f);
                t.play = false;
                double pos = deck.position();
                assert(deck.process(sr, {.5f, 0}, c, t).mix.l == .5f && deck.position() == pos);
                t = {true, true, true, reverse, true, false};
                deck.process(sr, {0, 1}, c, t);
                t.record = false;
                auto overdub = deck.process(sr, {}, c, t);
                assert(overdub.loop.l > 0 && overdub.loop.r > 0);
                t.erase = true;
                assert(deck.process(sr, {}, c, t).loop.l == 0);
            }
        }
    }
    // With only the first head open, subsequent repeats must come from
    // feedback. Reading a frozen take must never accumulate new repeats.
    for (float feedback : {0.f, .5f}) {
        deck.reset();
        Controls settings{};
        settings[Speed] = .5f;
        settings[Head1] = 1;
        settings[Feedback] = feedback;
        Transport write{true, true, false, false, false, false};
        float first = 0, second = 0;
        for (int i = 0; i <= 1920; ++i) {
            auto out = deck.process(48000, i ? Stereo{} : Stereo{1, 0}, settings, write);
            if (i == 960)
                first = out.echo.l;
            if (i == 1920)
                second = out.echo.l;
            assert(out.echo.r == 0);
        }
        assert(first > .5f && second < first);
        assert(feedback ? second > .1f : second == 0);
        write.record = false;
        write.home = true;
        for (int pass = 0; pass < 3; ++pass)
            assert(deck.process(48000, {}, settings, write).loop.l == first);
        write.record = true;
        deck.process(48000, {}, settings, write);
        assert(deck.process(48000, {}, settings, write).loop.l == 0);
    }
    Controls c;
    c.fill(1);
    Transport t{true, true, true, false, false, false};
    for (int i = 0; i < 250000; ++i) {
        c[Length] = (i % 9999) / 9999.f;
        t.reverse = (i / 8192) % 2;
        auto out = deck.process(48000, {i ? 4.f : NAN, -4}, c, t);
        assert(std::isfinite(out.mix.l) && std::abs(out.mix.r) <= 2.001f);
        assert(deck.position() >= 0 && deck.position() < 1);
    }
    t = {true, false, false, false, true, false};
    assert(deck.process(44100, {}, c, t).mix.l == 0);
    puts("Tape tests passed");
}
