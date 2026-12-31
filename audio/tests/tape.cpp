#include "../src/tape/engine.hpp"
#include "../src/tape/clock.hpp"
#include <cassert>
#include <cstdio>

using namespace tape;

int main() {
    for (int sr : {8000, 44100, 48000, 96000, 192000}) {
        for (int ppqn : {1, 4, 24}) {
            ClockTake clock;
            for (int i = 0; i <= sr / 2; ++i) {
                bool pulse = false;
                for (int k = 0; k <= ppqn; ++k)
                    pulse |= i == int(std::round(double(k) * sr / (2 * ppqn)));
                clock.listen(sr, pulse, 0);
            }
            assert(clock.ppqn == ppqn);
            for (int i = 0; i < 8; ++i) {
                auto take = clock;
                take.pending = true;
                assert(!take.start(false, true, i, false, sr * 64));
                assert(!take.start(true, false, i, false, sr * 64));
                assert(take.start(true, true, i, true, sr * 64));
                assert(take.frames == int(std::round(sr * (1 << i) / 8.)));
                assert(take.backwards && !take.advance(false));
                for (int frame = 1; frame <= take.frames; ++frame)
                    assert(take.advance(true) == (frame == take.frames));
                assert(!take.advance(true) && !take.start(true, true, i, false, sr * 64));
            }
        }
    }
    ClockTake fixed;
    fixed.listen(48000, true, 2);
    fixed.elapsed = 11999;
    fixed.listen(48000, true, 2);
    assert(fixed.ppqn == 2 && fixed.duration(7) == 768000);
    fixed.pending = true;
    assert(!fixed.start(true, true, 7, false, 48000));
    Deck deck;
    deck.prepare(48000);
    assert(deck.capacity() >= 48000 * 64);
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
    // With non-overlapping echoes a level change must only affect that
    // head, including when the sum of all three levels exceeds unity.
    for (bool reverse : {false, true}) {
        for (int changed = 0; changed < 3; ++changed) {
            for (float level : {0.f, .5f, 1.f}) {
                deck.reset();
                Controls settings{};
                settings[Speed] = .5f;
                settings[Head1] = settings[Head2] = settings[Head3] = 1;
                settings[Head1 + changed] = level;
                settings[Mix] = .44f;
                Transport write{true, true, false, reverse, false, false};
                RecordStage referenceStage;
                float reference = referenceStage.write({.4f, -.4f}, settings, 48000, 0).l;
                for (int i = 0; i <= 2880; ++i) {
                    auto o = deck.process(48000, i == 0 ? Stereo{.4f, -.4f} : Stereo{}, settings, write);
                    if (i == 1)
                        write.record = false;
                    if (i >= 960 && i % 960 == 0) {
                        const int head = i / 960 - 1;
                        float expected = reference * (head == changed ? level : 1.f);
                        assert(reference > .2f && std::abs(o.echo.l - expected) < .0001f);
                        assert(std::abs(o.mix.r + .44f * expected) < .0001f);
                    }
                }
            }
        }
    }
    // At 120 BPM a sixteenth, eighth triplet and dotted eighth must arrive
    // at 125, 166 2/3 and 375 ms regardless of direction and nominal speed.
    for (bool reverse : {false, true}) {
        for (float speed : {.25f, .5f, .75f}) {
            for (int j = 0; j < 3; ++j) {
                deck.reset();
                Controls settings{};
                settings[Speed] = speed;
                settings[Head1 + j] = 1;
                Transport write{true, true, false, reverse, false, false};
                settings[Spacing] = .5f;
                HeadPositions delays{1000 * notes[5].ticks, 1000 * notes[6].ticks, 1000 * notes[10].ticks};
                const int frames[] = {6000, 8000, 18000};
                for (int i = 0; i <= frames[j]; ++i) {
                    auto o = deck.process(48000, i ? Stereo{} : Stereo{.5f, -.5f}, settings, write,
                                          regular, 48000, delays);
                    if (i < frames[j] - 2)
                        assert(o.echo.l == 0);
                    if (i == frames[j])
                        assert(o.echo.l > .2f);
                }
            }
        }
    }
    // Delay time is not capped by the recorder length, even at 1/16.
    for (float scale : {0.f, .5f, 1.f}) {
        deck.reset();
        Controls s{};
        s[Speed] = .5f;
        s[Spacing] = scale;
        s[Head1] = 1;
        Transport play{true, false, false, false, false, false};
        int arrival = int(24000 * timeScale(scale));
        for (int i = 0; i <= arrival; ++i) {
            auto out = deck.process(48000, i ? Stereo{} : Stereo{.5f, 0}, s, play, regular, 6000,
                                    {24000, 0, 96000});
            assert(i == arrival ? out.echo.l > .2f : out.echo.l == 0);
            assert(out.loop.l == 0);
        }
        assert(!deck.headLimited(2));
        assert(std::abs(deck.headMs(1) - (40 + 1600 * scale)) < .01f);
        assert(deck.headDistance(0) == arrival / 6000.f);
    }
    // Reorder the taps and verify their independent arrival times.
    for (bool reverse : {false, true}) {
        for (int j = 0; j < 3; ++j) {
            deck.reset();
            Controls settings{};
            settings[Speed] = .5f;
            settings[Head1 + j] = 1;
            Transport write{true, true, false, reverse, false, false};
            HeadPositions positions{3.25f, .25f, 1.5f};
            int arrival = int(960 * positions[j]);
            for (int i = 0; i <= arrival; ++i) {
                auto o = deck.process(48000, i ? Stereo{} : Stereo{.5f, -.5f}, settings, write, positions);
                assert(i == arrival ? o.echo.l > .2f : o.echo.l == 0);
            }
        }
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
    // High sample rate 64 s scanner must not overflow 32-bit int boundary math (REV-37).
    {
        Deck hi;
        hi.prepare(192000);
        Controls hiC{};
        hiC[Length] = 1.f;
        Transport hiT{true, false, false, false, false, false};
        hi.process(192000, {}, hiC, hiT, regular, int(192000 * 64));
        Deck::Scanner<176> scanner;
        int lastColumn = -1;
        scanner.advance(hi, [&](int col, const Deck::Range&) {
            if (col >= 0)
                lastColumn = col;
        });
        assert(scanner.length == int(192000 * 64));
        scanner.column = 173;
        scanner.boundary = int(int64_t(174) * scanner.length / 176);
        scanner.index = scanner.boundary - 4;
        while (scanner.index != 0) {
            scanner.advance(hi, [&](int col, const Deck::Range&) {
                if (col >= 0)
                    lastColumn = col;
            });
            assert(scanner.boundary >= 0);
        }
        assert(lastColumn == 175);
    }
    puts("Tape tests passed");
}
