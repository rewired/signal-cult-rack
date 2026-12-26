#pragma once
#include <cstdint>
#include <string>

namespace sc {
// Group starts are bits in denominator units. Zero is reserved for inheritance.
struct Meter {
    int count = 4, denominator = 4;
    unsigned starts = 15;
    int steps() const { return count * (16 / denominator); }
    int units() const { return 2 * steps(); }
    bool group(int step) const {
        int stride = 16 / denominator;
        return step >= 0 && step < steps() && step % stride == 0 && (starts & (1u << (step / stride)));
    }
    bool valid() const {
        return count >= 1 && count <= 16 &&
            (denominator == 2 || denominator == 4 || denominator == 8 || denominator == 16) &&
            steps() <= 64 && (starts & 1) && !(starts >> count);
    }
    static Meter standard(int n, int d) {
        Meter m{n,d,1};
        if (!m.valid()) return {0,4,0};
        int stride = d < 8 ? 1 : n % 3 == 0 ? 3 : 2;
        for (int i = stride; i < n; i += stride)
            if (stride == 1 || n-i > 1) m.starts |= 1u << i;
        return m;
    }
    int pack() const { return int(starts << 10) | (denominator << 5) | count; }
    static Meter unpack(int x) {
        Meter m{x & 31,(x >> 5) & 31,unsigned(x) >> 10};
        return m.valid() ? m : Meter{};
    }
    bool operator==(Meter m) const { return pack() == m.pack(); }
    bool operator!=(Meter m) const { return !(*this == m); }
    std::string name() const { return std::to_string(count)+"/"+std::to_string(denominator); }
    std::string groups(const char* sep = "+") const {
        std::string s;
        for (int i=1, last=0; i<=count; ++i)
            if (i==count || (starts & (1u<<i))) {
                if (last) s += sep;
                s += std::to_string(i-last);
                last=i;
            }
        return s;
    }
};
}
