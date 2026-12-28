#include "../src/strata/engine.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

int main() {
    constexpr int samples = 480000;
    using Clock = std::chrono::steady_clock;
    for (int mode : {0, 1, 2}) {
        strata::Engine engine;
        double checksum = 0;
        std::array<double, 9> ns{};
        for (int pass = -1; pass < int(ns.size()); ++pass) {
            auto start = Clock::now();
            for (int i = 0; i < samples; ++i) {
                auto p = engine.process(48000, float(i % 400) * .02f - 4, mode != 0,
                                        mode == 2 && (pass >= 0 || i > 48000), 0, .03f, .25f, .2f, .4f);
                checksum += p.left + p.right;
            }
            if (pass >= 0)
                ns[pass] = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / samples;
        }
        std::sort(ns.begin(), ns.end());
        std::printf("%s median %.2f ns/sample (checksum %.4f)\n",
                    mode == 0 ? "Internal" : mode == 1 ? "Live" : "Held", ns[4], checksum);
    }
}
