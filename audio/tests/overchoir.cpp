#include "../src/overchoir/engine.hpp"
#include <cassert>
#include <cstdio>
#include <limits>

using overchoir::Engine;

int main() {
    for (int i = 0; i <= 65536; ++i) {
        float phase = i / 65536.f;
        assert(std::abs(Engine::sine(phase) + std::cos(6.283185307179586 * phase)) < 0.000004);
    }
    for (int sr : {44100, 48000, 96000}) {
        Engine e;
        double fundamental = 0, sub = 0;
        for (int i = 0; i < sr * 2; ++i) {
            auto out = e.process(sr, 0, false, false, 1, 0, 0, 0, 0);
            assert(out.left == out.right);
            if (i >= sr) {
                double phase = 6.283185307 * 130.81278 * i / sr;
                fundamental += out.left * std::cos(2 * phase);
                sub += out.left * std::cos(phase);
            }
        }
        assert(std::abs(fundamental) > sr && std::abs(sub) < 0.02 * sr);
        // Two successive tones imprint different bands, including after wraparound.
        for (int n = 0; n < 5 * sr; ++n) {
            float hz = n < 3 * sr ? 130.81278f : 1046.502f;
            e.process(sr, 4 * std::sin(6.283185307 * hz * n / sr), true, false, 0, 0, 0, 0, 0);
        }
        assert(e.read(16, 0) > 10 * e.read(4, 0));
        assert(e.read(4, 0.75f) > 10 * e.read(16, 0.75f));
        auto memory = e.memory;
        for (int n = 0; n < sr; ++n) {
            auto out = e.process(sr, 0, false, true, -1, 0.75f, -1, 0.4f, 1);
            assert(std::isfinite(out.left) && std::isfinite(out.right));
        }
        assert(memory == e.memory && !e.seeded);
        assert(e.target[4] > 0.5f && e.target[16] > 0.5f);
        assert(e.phase[4] != e.twin[4]);
        for (int n = 0; n < sr; ++n) {
            auto out = e.process(sr, std::numeric_limits<float>::quiet_NaN(), true, false, 6, 0, 0, 1, 1);
            assert(std::isfinite(out.left));
        }
        assert(e.target[6] == 0);
        assert(e.read(16, 0) < 0.001f);
        // Disconnect clears the visible history without erasing 401 frames at once.
        e.process(sr, 0, false, false, 0, 0, 0, 0, 0);
        assert(e.seeded && e.available == 0 && e.read(4, 0.75f) == 0);
        for (int i = 0; i < sr / 4; ++i) {
            auto out = e.process(sr, 0, true, false, 0, 0.75f, 0, 0, 0);
            if (i > sr / 5)
                assert(std::abs(out.left) < 0.0001f && std::abs(out.right) < 0.0001f);
        }
        // Fundamental RT60 and the slowest Flow time constant are in seconds.
        e.excite.patched = true;
        e.excite.update(sr, 0, 1, .2f);
        e.excite.strike(10);
        for (int i = 0; i < std::lround(.06 * sr); ++i)
            e.render();
        assert(std::abs(e.excite.envelope[0] - .001f) < .00001f);
        assert(e.excite.envelope.back() < 1e-12f);
        auto& ab = e.memoryAB;
        ab.valid[0] = ab.valid[1] = true;
        for (int i = 0; i < .75 * sr; i += 16)
            ab.update(sr, 1, 1, 1);
        assert(ab.position.front() == 1 && std::abs(ab.position.back() - .63212f) < .001f);
        std::printf("%d Hz passed, %.3f V fundamental\n", sr, -2 * fundamental / sr);
    }
}
