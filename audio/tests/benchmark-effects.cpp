// Build with -O3 and run on an idle machine. Report medians, not CI timing gates.
#include "../src/tension/engine.hpp"
#include "../src/revenant/engine.hpp"
#include <chrono>
#include <cstdio>
#include <memory>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

template<class F> void measure(const char* label, F render) {
    constexpr int frames = 144000;
    double runs[5], checksum = 0;
    for (double& ns : runs) {
        auto tick = render();
        auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < frames; ++i)
            checksum += tick(i, (i % 101 - 50) * .01f);
        auto elapsed = std::chrono::steady_clock::now() - start;
        ns = std::chrono::duration<double, std::nano>(elapsed).count() / frames;
    }
    std::sort(runs, runs + 5);
    std::printf("%-26s %7.1f ns/frame   checksum %.10g\n", label, runs[2], checksum);
}

int main() {
#if defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
    for (int mode : {0, 1, 2}) {
        measure(mode == 0 ? "Tension" : mode == 1 ? "Tension pitch + shake" : "Tension Eco", [mode] {
            auto t = std::make_unique<tension::Tank>();
            t->eco = mode == 2;
            return [t = std::move(t), mode](int i, float x) {
                float pitch[] = {x, x + .1f, x - .1f};
                auto y = t->tick(x, .5f, .5f, .5f, pitch, mode == 1 ? 3 : 0, i == 17, mode == 1 ? 1.f : 0.f);
                return y[0] + y[1] + t->direct[0] + t->direct[1] + t->direct[2];
            };
        });
    }
    const char* names[] = {"Revenant", "Revenant FDBK 0", "Revenant stress", "Revenant cubic", "Revenant sinc"};
    for (int mode = 0; mode < 5; ++mode) {
        measure(names[mode], [mode] {
            auto t = std::make_unique<revenant::Engine>();
            t->prepare(48000);
            if (mode == 1) t->control[revenant::Feedback] = 0;
            if (mode == 2) {
                t->control[revenant::Density] = 500;
                t->control[revenant::Size] = 2000;
            }
            if (mode >= 3) t->quality = mode - 2;
            return [t = std::move(t)](int, float x) {
                revenant::Event e;
                e.input = {x, x};
                auto y = t->tick(e);
                return y.main.l + y.main.r + y.send.l + y.env + y.age + y.phase;
            };
        });
    }
}
