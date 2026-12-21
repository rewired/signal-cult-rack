#include "../vendor/spout/gl/SpoutCopy.h"
#include <cassert>
#include <array>

int main() {
    spoutCopy copy;
    alignas(16) std::array<unsigned char, 3 * 64> src{}, dst{};
    for (size_t i = 0; i < src.size(); ++i) src[i] = static_cast<unsigned char>(i);
    for (size_t n = 0; n <= 80; ++n) {
        dst.fill(255);
        copy.memcpy_sse2(dst.data()+3, src.data()+1, n);
        assert(!memcmp(dst.data()+3, src.data()+1, n) && dst[n+3] == 255);
    }
    for (bool flip : {false,true}) {
        copy.rgba2bgra(src.data(), dst.data(), 16, 3, flip);
        for (int i = 0; i < 192; ++i) {
            int at = (flip ? 2-i/64 : i/64)*64 + i%64;
            assert(dst[i] == src[at ^ (i%2 ? 0 : 2)]);
        }
        copy.rgba2rgbaResample(src.data(), dst.data(), 10, 3, 64, 7, 5, flip);
        for (int y = 0; y < 5; ++y)
            for (int x = 0; x < 7; ++x)
                assert(!memcmp(dst.data()+4*(y*7+x),
                    src.data()+64*((flip ? 4-y : y)*3/5)+4*(x*10/7),4));
    }
}
