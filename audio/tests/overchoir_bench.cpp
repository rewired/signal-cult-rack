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
        for (int mode : {0, 1, 2, 3}) {
            for (auto& voice : *voices)
                voice.restart();
            double checksum = 0;
            std::array<double, 9> ns{};
            for (int pass = -1; pass < int(ns.size()); ++pass) {
                auto start = Clock::now();
                for (int i = 0; i < samples; ++i) {
                    for (int ch = 0; ch < count; ++ch) {
                        bool common = mode != 3 && ch > 0;
                        auto p = (*voices)[ch].process(48000, float((i + ch) % 400) * .02f - 4, mode != 0,
                                                       mode == 2 && pass >= 0, ch / 12.f, .03f, .25f, .2f,
                                                       .4f, common ? &(*voices)[0] : nullptr);
                        checksum += p.left + p.right;
                    }
                }
                if (pass >= 0)
                    ns[pass] =
                        std::chrono::duration<double, std::nano>(Clock::now() - start).count() / samples;
            }
            std::sort(ns.begin(), ns.end());
            std::printf("%d voices %s median %.2f ns/sample (checksum %.4f)\n", count,
                        mode == 0   ? "Internal"
                        : mode == 1 ? "Live mono"
                        : mode == 2 ? "Held"
                                    : "Live poly",
                        ns[4], checksum);
        }
}
