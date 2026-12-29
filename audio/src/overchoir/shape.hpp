#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace overchoir {

struct Shape {
    float body = 0, material = 0, weave = 0;
    int channel = 0, voices = 1;
    static constexpr const char* names[] = {"STRING", "MEMBRANE", "PLATE", "GLASS", "REED", "CLUSTER"};
    int section() const { return std::min(4, int(material * 5)); }
    float mix() const { return material * 5 - section(); }

    // Stylized modal families. All start at 1 so the pitch input stays in tune.
    struct Mode {
        float ratio, level;
    };
    static Mode mode(int family, int i) {
        if (!i)
            return {1, 1};
        float n = i + 1.f;
        switch (family) {
        case 1: { // Circular membrane, first 24 normalized modes.
            constexpr float modes[] = {1,      1.593f, 2.136f, 2.296f, 2.653f, 2.917f, 3.156f, 3.5f,
                                       3.598f, 3.652f, 4.059f, 4.23f,  4.61f,  4.69f,  4.9f,   5.13f,
                                       5.32f,  5.51f,  5.66f,  5.89f,  6.14f,  6.31f,  6.59f,  6.86f};
            return {modes[i], (i % 3 == 0 ? .58f : 1.35f)};
        }
        case 2:
            return {1 + .57f * i + .065f * i * i, (i % 2 ? 2.1f : 1.2f)};
        case 3:
            return {1 + 1.04f * i + .11f * i * i, (i % 3 == 1 ? 3.5f : .54f)};
        case 4:
            return {n, (i % 2 ? .09f : 1.8f)};
        case 5:
            return {1.f + 2.f * (i / 4) + .011f * (i % 4), 1.5f};
        default:
            return {n, 1.f};
        }
    }

    // Smooth approximations to three bell curves, evaluated at actual partial Hz.
    static float resonance(float hz, float position) {
        constexpr float centers[][3] = {
            {320, 730, 2180}, {510, 940, 2470}, {780, 1240, 2600}, {480, 1810, 2570}, {290, 2210, 3030}};
        float p = 4 * std::clamp(position, 0.f, 1.f);
        int a = std::min(3, int(p));
        float t = p - a;
        t = t * t * (3 - 2 * t);
        auto bell = [&](int k, float width) {
            float center = centers[a][k] + t * (centers[a + 1][k] - centers[a][k]);
            float d = (hz - center) / width;
            float b = 1 + .25f * d * d;
            return 1 / (b * b);
        };
        return .025f + bell(0, 92) + .62f * bell(1, 124) + .32f * bell(2, 170);
    }
};
} // namespace overchoir
