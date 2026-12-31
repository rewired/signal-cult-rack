#include "../particles/controls.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <memory>
#include <iostream>
using namespace particles;

int main() {
    for (const auto& layout : specs) {
        assert(!layout.modes.empty() && !layout.options.empty());
        for (auto v : layout.defaults)
            assert(v >= 0 && v <= 1);
    }
    for (float rate : {44100.f, 48000.f, 96000.f}) {
        float dt = 1 / rate;
        Imprint scan;
        float line[] = {0, 0, 1, 1, 0, 0, 1, 1};
        Controls c{.5, 1, .25, .5, 1, 0, 1, 0};
        int edges = 0;
        bool old = false;
        for (int i = 0; i < rate * .95f / 12.05f; i++) {
            auto v = scan.process(dt, c, 0, 0, line, 8, i == 0);
            edges += v.trigger && !old;
            old = v.trigger;
            assert(std::abs(v.audio) <= 1 && std::isfinite(v.octaves));
        }
        assert(edges == 3);
        assert(!scan.process(dt, c, 0, 0, nullptr, 0, false).trigger);
        float frame[] = {0, 0, 1, 1};
        float still[] = {0, 0, 0, 0};
        assert(!scan.process(dt, c, 2, 0, frame, 2, true, 2, frame).trigger);
        assert(scan.process(dt, c, 2, 0, frame, 2, true, 2, still).trigger);
        assert(!scan.process(dt, c, 2, 0, nullptr, 0, false).audio);
        Dust voice;
        assert(voice.process(dt, c, 0, 0, true, false, 0, 1).click == 0);
        assert(voice.process(dt, c, 0, 0, true, true, 0, 1).click == 0); // level at zero
        c[7] = 1;
        auto hit = voice.process(dt, c, 0, 0, true, true, 0, 1);
        assert(hit.click == 1 && hit.audio.l + hit.audio.r > 0);
        auto echo = std::make_unique<Decay>();
        c = {0, 0, 0, 0, 0, .5, 0, 1};
        Stereo wet{};
        float peak = 0;
        for (int i = 0; i < rate * .03; i++) {
            auto v = echo->process(dt, c, 0, 1, {float(i == 0), 0}, false, wet);
            if (i < int(.025f * rate) - 1)
                assert(v.l == 0);
            assert(v.r == 0);
            peak += v.l;
        }
        assert(std::abs(peak - 1) < .001f);
        echo->reset();
        assert(echo->process(dt, c, 0, 1, {}, false, wet).l == 0);
        auto glitch = std::make_unique<Corrupt>();
        c[0] = 1;
        assert(glitch->process(dt, c, 0, 0, {1, -1}, true, false).r == -1);
        assert(glitch->process(dt, c, 0, 0, {1, -1}, true, true).l == 0 && glitch->active);
        assert(glitch->blankImage);
        for (int i = 0; i < rate * .01; i++)
            glitch->process(dt, c, 0, 0, {}, true, false);
        assert(!glitch->active);
        glitch->reset();
        c[7] = 0;
        assert(glitch->process(dt, c, 0, 0, {.5f, -.5f}, true, true).l == .5f);
        assert(glitch->active && !glitch->blankImage);
        glitch->reset();
        assert(!glitch->active);
        // Compare a contiguous render to the same input in uneven blocks.
        Dust continuous, blocked;
        c.fill(.5f);
        std::vector<Stereo> reference;
        const int blocks[] = {1, 511, 128, 63, 4096, 32768};
        int frames = 0;
        for (int block : blocks)
            frames += block;
        for (int i = 0; i < frames; ++i)
            reference.push_back(continuous.process(dt, c, 1, 0, false, false, 0, 1).audio);
        int index = 0;
        for (int block : blocks) {
            for (int i = 0; i < block; i++) {
                auto a = reference[index++];
                auto b = blocked.process(dt, c, 1, 0, false, false, 0, 1);
                assert(a.l == b.audio.l && a.r == b.audio.r);
            }
        }
        Random random;
        for (int i = 0; i < 600000; i++) {
            if (!(i % 128))
                for (auto& x : c)
                    x = random.next();
            auto v = voice.process(dt, c, i % 3, i % 3, false, false, 0, 1);
            auto e = echo->process(dt, c, i % 2, 4, v.audio, i % 7 == 0, wet);
            auto g = glitch->process(dt, c, (i / 3000) % 4, 0, e, false, false);
            assert(std::abs(g.l) <= 1.001 && std::abs(g.r) <= 1.001);
        }
        std::cout << rate << " Hz OK\n";
    }
    // Non-finite and negative input robustness (REV-03).
    assert(unit(NAN) == 0.f && limit(NAN) == 0.f);
    assert(unit(INFINITY) == 0.f && limit(-INFINITY) == 0.f);
    Memory<16> mem;
    mem.push({0.5f, -0.5f});
    auto badRead = mem.read(NAN);
    assert(badRead.l == 0.f && badRead.r == 0.f);
    Imprint imp;
    float pixels[8] = {0.f, 0.2f, 0.8f, 1.f, 0.1f, 0.9f, 0.3f, 0.7f};
    Controls badC{NAN, NAN, 0.1f, 0.5f, -2.f, 0.5f, 0.5f, 0.5f};
    for (int mode = 0; mode < 4; ++mode) {
        auto o = imp.process(1.f / 48000.f, badC, mode, 0, pixels, 4, false, 2, pixels);
        assert(std::isfinite(o.octaves) && std::isfinite(o.audio) && std::isfinite(o.pan));
    }
    auto dec = std::make_unique<Decay>();
    Controls decC{0.5f, 0.9f, 0.2f, 0.5f, 0.f, 0.5f, 0.2f, 0.5f};
    Stereo wet{};
    auto decOut = dec->process(1.f / 48000.f, decC, 0, 2, {NAN, INFINITY}, false, wet);
    assert(std::isfinite(decOut.l) && std::isfinite(decOut.r));
    decOut = dec->process(1.f / 48000.f, decC, 0, 2, {0.25f, -0.25f}, false, wet);
    assert(std::isfinite(decOut.l) && std::isfinite(decOut.r));
}
