#include "../src/overchoir/engine.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <memory>

int main() {
    constexpr int samples = 48000;
    using Clock = std::chrono::steady_clock;
    auto voices = std::make_unique<std::array<overchoir::Engine, 16>>();
    for (int count : {1, 4, 16})
        for (int mode : {0, 1, 2, 3, 4, 5, 6}) {
            overchoir::Engine* bank[16];
            for (int ch = 0; ch < count; ch++) {
                bank[ch] = &(*voices)[ch];
                bank[ch]->restart();
            }
            double checksum = 0;
            std::array<double, 9> ns{};
            for (int pass = -1; pass < int(ns.size()); ++pass) {
                auto start = Clock::now();
                for (int i = 0; i < samples; ++i) {
                    bool shaped = mode >= 4;
                    float sweep = float(i / 16) / 3000;
                    for (int ch = 0; ch < count; ch++) {
                        bool common = mode != 3 && mode != 6 && ch > 0;
                        overchoir::Shape shape =
                            shaped ? overchoir::Shape{.85f, sweep, .9f, ch, count} : overchoir::Shape{};
                        bank[ch]->prepare(48000, float((i + ch) % 400) * .02f - 4, mode != 0 && mode != 4,
                                          mode == 2 && pass >= 0, ch / 12.f, shaped ? sweep : .03f, .25f, .2f,
                                          .4f, common ? bank[0] : nullptr, shape);
                    }
                    if (shaped && i % 16 == 0)
                        overchoir::Engine::distribute(bank, count);
                    for (int ch = 0; ch < count; ch++) {
                        auto p = bank[ch]->render();
                        checksum += p.left + p.right;
                    }
                }
                if (pass >= 0)
                    ns[pass] =
                        std::chrono::duration<double, std::nano>(Clock::now() - start).count() / samples;
            }
            std::sort(ns.begin(), ns.end());
            const char* names[] = {"Internal",       "Live mono",  "Held",      "Live poly",
                                   "Sweep internal", "Sweep mono", "Sweep poly"};
            std::printf("%d voices %s median %.2f ns/sample (checksum %.4f)\n", count, names[mode], ns[4],
                        checksum);
        }
}
