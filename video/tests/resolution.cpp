#include "../src/resolution.hpp"
#include <cassert>
int main() {
    using namespace video;
    assert(parseDimension("1") == 1 && parseDimension("4096") == dimensionLimit);
    for (auto invalid : {"", "0", "4097", "-1", "12px", " 12", "99999999999999"})
        assert(parseDimension(invalid) == 0);
    for (const auto& preset : presets) {
        assert(preset.size.width > 0 && preset.size.width <= dimensionLimit);
        assert(preset.size.height > 0 && preset.size.height <= dimensionLimit);
    }
}
