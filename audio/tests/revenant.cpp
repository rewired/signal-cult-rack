#include "../src/revenant/engine.hpp"
#include <cassert>
#include <cstdio>
using namespace revenant;
static void clockTests() {
    for (int sr : {44100, 48000, 96000, 192000}) {
        for (int ticks : {3, 4, 6, 9, 12, 16, 24, 48, 96}) {
            GrainClock c;
            double phase = 1, step = 0;
            int starts = 0;
            // Ten minutes at 120 BPM. Advance directly between successive
            // quarter notes, checking the predicted number of starts.
            for (int i = 0; i <= 1200; ++i) {
                c.frame = uint64_t(i) * (sr / 2);
                assert(c.tick(true, true, float(sr)));
                if (!i) continue;
                assert(c.period == unsigned(sr / 2));
                step = c.sync(phase, ticks, 1, float(sr), true);
                phase += step * (sr / 2);
                int whole = int(phase + 1e-10);
                starts += whole;
                phase -= whole;
            }
            assert(starts == 1200 * 24 / ticks);
            c.tick(false, false, float(sr));
            assert(!c.period && !c.seen);
        }
        GrainClock c;
        double phase = 0, step = 0;
        int starts = 0;
        for (int i = 0; i < sr * 4; ++i) {
            bool edge = c.tick(true, i % (sr / 2) == ((i / (sr / 2)) & 1), sr);
            if (edge && c.period)
                step = c.sync(phase, 24, 1, sr, true);
            phase += step;
            if (phase >= 1 - 1e-10) {
                ++starts;
                phase -= 1;
            }
        }
        assert(starts == 7);
    }
}

static void readerTests() {
    Engine m;
    Event e;
    e.manual = true;
    for (int quality : {Linear, Cubic, Sinc}) {
        m.quality = quality;
        for (float position : {0.f, 100.f}) {
            m.prepare(48000);
            m.control[Size] = 100;
            m.control[Position] = position;
            m.control[Route] = 0;
            e.input = {1, 1};
            for (int i = 0; i < 4800; ++i)
                m.tick(e);
            e.input = {};
            float peak = 0;
            for (int i = 0; i < 4800; ++i) {
                e.strike = i == 0;
                m.tick(e);
                peak = std::max(peak, m.ring[1][m.wrap(m.head - 1)].peak());
            }
            assert(position ? peak == 0 : peak > .1f);
            assert(m.queued == 7);
            m.tick(e);
            assert(m.active == 1 && m.voices[0].layer == 1);
            e.reset = true;
            m.tick(e);
            assert(!m.queued && !m.active);
            e.reset = false;
        }
    }
    m.prepare(48000);
    e.freeze = e.strike = true;
    m.control[Size] = 2000;
    for (int sign : {-1, 1}) {
        e.octave = sign * 4.f;
        m.control[Reverse] = sign < 0 ? 100.f : 0.f;
        e.reset = true;
        m.tick(e);
        assert(m.voices[0].total == 96000);
        assert(m.voices[0].pos >= 0 && m.voices[0].pos < m.len);
    }
    // A +12 st reader would fold 18 kHz into 12 kHz without filtering.
    Grain g;
    g.band = 8;
    for (int i = 0; i < m.len; ++i)
        m.ring[0][i] = {float(std::sin(i * 6.283185307179586 * .375)), 0};
    m.held = false;
    double energy[3]{};
    for (int q : {Linear, Cubic, Sinc}) {
        g.quality = q;
        for (int i = 32; i < 4096; i += 2) {
            g.pos = i;
            float y = m.sample(g).l;
            energy[q] += y * y;
        }
    }
    assert(energy[Linear] > 900 && energy[Sinc] < energy[Linear] * .0001);
    g.pos = 128.25;
    m.held = true;
    m.heldStart = 0;
    std::fill(m.snapshot.begin(), m.snapshot.end(), Stereo{2, -2});
    m.copied = 256;
    auto partial = m.sample(g);
    m.copied = m.len;
    auto full = m.sample(g);
    // The contiguous loop can reduce the taps in SIMD order.
    assert(std::abs(full.l - partial.l) < 2e-6f && std::abs(full.r - partial.r) < 2e-6f);
    assert(full.l > 1.9f && full.r < -1.9f);
}

int main() {
    {
        Engine e;
        e.prepare(0);
        assert(e.sr == 8000);
        assert(e.advance(std::nextafter(.5, 0.), -.5) == 0);
        assert(e.advance(std::nextafter(1., 0.), -1.) == 0);
        assert(e.advance(.25, -.5) == e.len - .25);
        assert(e.advance(e.len - .5, .5) == 0);
    }
    clockTests();
    readerTests();

    for (auto s : specs)
        assert(std::abs(s.value(s.norm(s.initial)) - s.initial) < .001f);
    for (float skew : {-100.f, 0.f, 100.f})
        for (float c : {-100.f, 100.f})
            for (int shape = 0; shape <= 100; shape++) {
                assert(window(0, shape, skew, c) == 0 && window(1, shape, skew, c) == 0);
                for (int i = 1; i < 100; i++) {
                    float a = window(i * .01f, shape, skew, c);
                    assert(a >= 0 && a <= 1.00001f);
                }
            }
    for (float sr : {44100.f, 48000.f, 96000.f, 192000.f}) {
        Engine m;
        m.prepare(sr);
        Event e;
        e.manual = true;
        m.control[Route] = 100;
        for (int i = 0; i < sr * .25f; i++) {
            e.input = {float(std::sin(i * .1f)), 0};
            m.tick(e);
        }
        e.strike = true;
        m.tick(e);
        e.strike = false;
        e.input = {};
        for (int i = 0; i < sr * .23f; i++)
            m.tick(e);
        assert(m.energy[1] > .01f);
        m.prepare(sr);
        e.input = {2, -3};
        m.control[Mix] = 0;
        auto r = m.tick(e);
        assert(r.main.l == 2 && r.main.r == -3 && !r.grain);
        m.control[Mix] = 100;
        m.control[Feedback] = 0;
        m.control[Spread] = 0;
        for (int i = 0; i < m.len; i++)
            m.tick(e);
        e.freeze = true;
        e.input = {0, 0};
        m.tick(e);
        for (int i = 0; i < m.len + 100; i++)
            m.tick(e);
        e.strike = true;
        e.octave = 1;
        assert(m.tick(e).grain);
        assert(m.active == 1 && m.voices[0].rate == 2);
        e.strike = false;
        float peak = 0;
        for (int i = 0; i < sr * .2f; i++) {
            r = m.tick(e);
            peak = std::max(peak, r.main.l);
            assert(std::abs(r.main.r + 1.5f * r.main.l) < .001f);
        }
        assert(peak > 1.9f);
        e.capture = true;
        e.strike = true;
        m.tick(e);
        e.capture = e.strike = false;
        for (int i = 0; i < sr * .2f; i++)
            assert(m.tick(e).main.peak() == 0);
        e.freeze = false;
        e.manual = false;
        e.reset = true;
        m.control[Feedback] = 100;
        m.control[Density] = 30;
        m.control[Size] = 70;
        m.control[Reverse] = 100;
        m.control[Evolve] = 100;
        m.control[DPitch] = 12;
        m.control[DSize] = -20;
        m.control[DShape] = 10;
        assert(m.tick(e).grain);
        assert(m.voices[0].rate == -2 && m.voices[1].rate == -2);
        assert(m.voices[1].total < m.voices[0].total && m.voices[1].shape == 50);
        e.reset = false;
        e.octave = 0;
        int pulses = 0;
        float age = 0;
        for (int i = 0; i < sr; i++) {
            e.input.l = 4 * std::sin(3000 * i / sr);
            r = m.tick(e);
            age = std::max(age, r.age);
            pulses += r.grain;
        }
        assert(age > 0 && pulses >= 29 && pulses <= 31);
        m.control[Insert] = 100;
        e.returned = true;
        e.ret = {2, 0};
        m.tick(e);
        assert(m.ring[1][m.wrap(m.head - 1)].l != 0);
        int accepted = 0;
        m.control[Size] = 2000;
        m.control[Density] = 500;
        m.control[Feedback] = 110;
        m.control[Decay] = 100;
        for (int i = 0; i < sr; i++) {
            e.octave = i % 2 ? -8 : 8;
            e.ret = {100, -100};
            e.freeze = i % 8192 > 4000;
            e.capture = e.freeze && i % 1000 == 0;
            r = m.tick(e);
            accepted += r.grain;
            assert(m.active <= Engine::capacity && r.main.peak() <= 10 && r.send.peak() <= 10 &&
                   std::isfinite(r.age));
        }
        assert(accepted >= 499 && accepted <= 501);
        printf("PASS %.0f Hz: freeze, capture, pitch, reverse, generations, insert, overload\n", sr);
    }
}
