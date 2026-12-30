#include "../src/revenant/engine.hpp"
#include <cassert>
#include <cstdio>
using namespace revenant;
int main() {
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
    for (float sr : {44100.f, 48000.f, 96000.f}) {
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
            assert(m.active <= Engine::capacity && r.main.peak() <= 10 && r.send.peak() <= 10 &&
                   std::isfinite(r.age));
        }
        printf("PASS %.0f Hz: freeze, capture, pitch, reverse, generations, insert, overload\n", sr);
    }
}
