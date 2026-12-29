#include "../src/tape/engine.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>

using namespace tape;
constexpr double tau = 6.283185307179586;
static double db(double x) { return 20 * std::log10(std::max(1e-12, x)); }

// Spectral ratios are normalized to the fundamental, independent of gain.
void spectrum(int sr, bool magnetic, bool high) {
    Magnet stage;
    int hz = high ? sr * 21 / 100 : 997;
    double re[6]{}, im[6]{};
    for (int i = -sr / 4; i < sr; ++i) {
        double phase = tau * hz * i / sr;
        float x = 1.5f * std::sin(phase);
        float y = magnetic ? stage.write(x, 50.26548f / sr) : std::tanh(x);
        if (i < 0)
            continue;
        for (int k = 0; k <= 5; ++k) {
            re[k] += y * std::cos(k * phase);
            im[k] += y * std::sin(k * phase);
        }
    }
    auto amp = [&](int k) { return 2 * std::hypot(re[k], im[k]) / sr; };
    double thd = 0;
    for (int k = 2; k <= 5; ++k)
        thd += amp(k) * amp(k);
    assert(std::abs(re[0] / sr) < .0001 && amp(1) > .8);
    if (high) {
        double fold = db(amp(3) / amp(1));
        if (magnetic)
            assert(fold < -30);
        std::printf("  folded H3 %.1f dBc\n", fold);
    } else {
        std::printf("%d %s 997Hz %.2f dB THD2-5 %.2f%% DC %.2g", sr, magnetic ? "magnetic" : "soft",
                    db(amp(1)), 100 * std::sqrt(thd) / amp(1), re[0] / sr);
    }
}

double replay(float speed) {
    Replay head;
    Replay::Coefficients c(48000, speed, .25f);
    double sum = 0;
    for (int i = 0; i < 48000; ++i) {
        float x = std::sin(tau * 10000 * i / 48000);
        float y = head.read({x, x}, c).l;
        if (i >= 24000)
            sum += y * y;
    }
    return db(std::sqrt(sum / 12000));
}

void pitch(Deck &deck, float speed) {
    deck.reset();
    Controls c{};
    c[Speed] = .5f;
    Transport t{true, true, false, false, false, false};
    // Record a whole number of cycles at normal speed and replay at three speeds.
    for (int i = 0; i < 48000; ++i) {
        float x = .25f * std::sin(tau * 3150 * i / 48000);
        deck.process(48000, {x, x}, c, t);
    }
    c[Speed] = .5f + .25f * std::log2(speed);
    c[Wow] = .5f;
    t.record = false;
    t.home = true;
    double last = 0, lo = 1e9, hi = 0;
    float prev = 0;
    for (int i = 0; i < 96000; ++i) {
        Stereo y = deck.process(48000, {}, c, t).loop;
        t.home = false;
        assert(y.l == y.r);
        if (prev <= 0 && y.l > 0) {
            double crossing = i - y.l / (y.l - prev);
            if (i > 2000 && deck.position() > .04 && deck.position() < .96) {
                double hz = 48000 / (crossing - last);
                lo = std::min(lo, hz);
                hi = std::max(hi, hz);
            }
            last = crossing;
        }
        prev = y.l;
    }
    std::printf("%.1fx 3150Hz %.1f..%.1f Hz, replay 10kHz %.2f dB\n", speed, lo, hi, replay(speed));
    assert(lo > speed * 3000 && hi < speed * 3300 && hi - lo > 10);
}

void stress(Deck &deck, int sr, bool dub) {
    deck.reset();
    Controls c = defaults;
    c[Length] = 0;
    c[Drive] = .6f;
    c[Mix] = 1;
    c[Feedback] = dub ? 0 : 1;
    Transport t{true, true, dub, false, false, false};
    auto start = std::chrono::steady_clock::now();
    double energy = 0;
    for (int i = 0; i < 3 * sr; ++i) {
        float x = (i % 2000 < 8) ? .6f : 0;
        auto y = deck.process(sr, {x, -x}, c, t);
        assert(y.mix.l == -y.mix.r && std::abs(y.mix.l) < 4);
        energy += y.mix.l * y.mix.l;
    }
    assert(energy > 1);
    auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%d %s %.2f ms per stereo second\n", sr, dub ? "overdub" : "feedback", elapsed * 1000 / 3);
    t.record = false;
    for (int i = 0; i < sr; ++i) {
        t.erase = i == 0;
        auto y = deck.process(sr, {}, c, t);
        assert(y.mix.l == 0 && y.echo.r == 0 && y.loop.l == 0);
    }
}

void overview(Deck &deck) {
    deck.reset();
    Controls c{};
    c[Speed] = .5f;
    Transport t{true, true, false, false, false, false};
    for (int i = 0; i < 48000; ++i) {
        Stereo pulse{i == 1200 ? .7f : 0.f, i == 36000 ? -.7f : 0.f};
        deck.process(48000, pulse, c, t);
    }
    Deck::Scanner<176> scan;
    std::array<Deck::Range, 176> bins{};
    auto collect = [&](int i, Deck::Range r) {
        if (i < 0)
            bins = {};
        else
            bins.at(i) = r;
    };
    t.play = t.record = false;
    for (int i = 0; i < 1500; ++i) {
        deck.process(48000, {}, c, t);
        scan.advance(deck, collect);
    }
    assert(bins[4].high.l > .2f && bins[4].low.r == 0);
    assert(bins[132].low.r < -.2f && bins[132].high.l < .01f);
    deck.erase();
    scan.advance(deck, collect);
    for (auto r : bins)
        assert(r.high.l == 0 && r.low.r == 0);
}

int main() {
    Deck deck;
    overview(deck);
    Domains up, down;
    up.advance(-1);
    down.advance(1);
    assert(up.advance(0) < 0 && down.advance(0) > 0);
    for (int sr : {44100, 48000, 96000, 192000}) {
        for (bool magnetic : {false, true}) {
            spectrum(sr, magnetic, false);
            spectrum(sr, magnetic, true);
        }
        stress(deck, sr, false);
        stress(deck, sr, true);
    }
    assert(replay(.5f) < replay(1) && replay(1) < replay(2));
    for (float speed : {.5f, 1.f, 2.f})
        pitch(deck, speed);
}
