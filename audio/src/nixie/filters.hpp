#pragma once
#include <rack.hpp>
#include <array>
namespace nixie {
// Same Rack Blackman-Harris kernels and delay, contiguous history for SIMD.
// Keep recording even when no convolution is needed, e.g. fully wet mix.
template <int N> struct FilterBank {
    static constexpr int taps = N * 12;
    struct History {
        float data[2 * taps]{};
        int head = 0;
        void push(const float* block) {
            for (int i = 0; i < N; ++i)
                data[head + i] = data[head + i + taps] = block[i];
            head += N;
            if (head == taps)
                head = 0;
        }
    };
    float kernel[taps];
    FilterBank() {
        rack::dsp::Decimator<N, 12> design;
        for (int i = 0; i < taps; ++i)
            kernel[i] = design.kernel[taps - 1 - i];
    }
    float read(const History& h) const {
        using F = rack::simd::float_4;
        F sum = 0.f;
        for (int i = 0; i < taps; i += 4)
            sum += F::load(kernel + i) * F::load(h.data + h.head + i);
        return (sum[0] + sum[2]) + (sum[1] + sum[3]);
    }
    History current, voltage, dry;
    void reset() {
        current = {};
        voltage = {};
        dry = {};
    }
    template <class Block> void run(const Block& b, bool needDry, float& i, float& u, float& x) {
        current.push(b.current);
        voltage.push(b.voltage);
        dry.push(b.dry);
        i = read(current);
        u = read(voltage);
        x = needDry ? read(dry) : 0.f;
    }
};
} // namespace nixie
