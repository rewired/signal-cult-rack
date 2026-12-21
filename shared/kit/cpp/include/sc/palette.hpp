#pragma once

#include <rack.hpp>

#include <array>
#include <cstddef>
#include <cstring>

namespace sc {

struct AccentSpec {
    const char* id;
    const char* name;
    NVGcolor bright;
    NVGcolor onLight;
};

enum class ProductId {
    Audio,
    Video,
    Link,
    Patchport,
};

constexpr NVGcolor makeRgba(unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255) {
    return NVGcolor{{{r / 255.f, g / 255.f, b / 255.f, a / 255.f}}};
}

constexpr NVGcolor makeRgb(unsigned char r, unsigned char g, unsigned char b) {
    return makeRgba(r, g, b, 255);
}

// Canonical six-color Signal Cult accent palette (styleguide/LEGENDE.md).
inline constexpr std::array<AccentSpec, 6> kAccentColors{{
    {"red", "Red", makeRgb(255, 91, 83), makeRgb(172, 37, 36)},
    {"yellow", "Yellow", makeRgb(255, 215, 20), makeRgb(124, 92, 0)},
    {"green", "Green", makeRgb(71, 213, 107), makeRgb(17, 114, 55)},
    {"blue", "Blue", makeRgb(100, 145, 255), makeRgb(38, 77, 188)},
    {"turquoise", "Turquoise", makeRgb(32, 230, 193), makeRgb(0, 112, 98)},
    {"purple", "Purple", makeRgb(227, 108, 244), makeRgb(144, 46, 159)},
}};

// Product-specific canonical Signal Cult Red for Video (styleguide/SIGNAL-CULT.md).
inline constexpr AccentSpec kSignalCultRed{
    "signal-cult-red", "Signal Cult Red", makeRgb(229, 51, 75), makeRgb(200, 16, 46)};

constexpr NVGcolor rgbHex(int hex, unsigned char alpha = 255) {
    return makeRgba(static_cast<unsigned char>((hex >> 16) & 0xff),
                    static_cast<unsigned char>((hex >> 8) & 0xff),
                    static_cast<unsigned char>(hex & 0xff), alpha);
}

constexpr NVGcolor gray(unsigned char value, unsigned char alpha = 255) {
    return makeRgba(value, value, value, alpha);
}

inline NVGcolor panelGray(unsigned char light, unsigned char dark, bool isDark) {
    return gray(isDark ? dark : light);
}

inline NVGcolor panelGray(unsigned char light, unsigned char dark) {
    return panelGray(light, dark, rack::settings::preferDarkPanels);
}

inline NVGcolor accentColor(const AccentSpec& spec, bool darkOrGlass) {
    return darkOrGlass ? spec.bright : spec.onLight;
}

inline NVGcolor accentColor(size_t index, bool darkOrGlass) {
    return accentColor(kAccentColors[index % kAccentColors.size()], darkOrGlass);
}

inline NVGcolor panelAccent(size_t index) {
    return accentColor(index, rack::settings::preferDarkPanels);
}

inline NVGcolor panelAccent(const AccentSpec& spec) {
    return accentColor(spec, rack::settings::preferDarkPanels);
}

inline NVGcolor displayAccent(const AccentSpec& spec, float opacity = 1.f) {
    auto c = spec.bright;
    c.a = opacity;
    return c;
}

inline NVGcolor displayAccent(size_t index, float opacity = 1.f) {
    return displayAccent(kAccentColors[index % kAccentColors.size()], opacity);
}

inline const AccentSpec& productAccent(ProductId product) {
    switch (product) {
        case ProductId::Audio: return kAccentColors[4];
        case ProductId::Video: return kSignalCultRed;
        case ProductId::Link: return kAccentColors[3];
        case ProductId::Patchport: return kAccentColors[4];
    }
    return kAccentColors[4];
}

inline size_t defaultAccentIndex(ProductId product) {
    switch (product) {
        case ProductId::Audio: return 4;
        case ProductId::Video: return 0;
        case ProductId::Link: return 3;
        case ProductId::Patchport: return 4;
    }
    return 4;
}

inline const char* productFooterLabel(ProductId product) {
    switch (product) {
        case ProductId::Audio: return "SIGNAL CULT AUDIO";
        case ProductId::Video: return "SIGNAL CULT VIDEO";
        case ProductId::Link: return "SIGNAL CULT LINK";
        case ProductId::Patchport: return "SIGNAL CULT";
    }
    return "SIGNAL CULT";
}

inline int findAccentIndexById(const char* id) {
    if (!id)
        return -1;
    for (size_t i = 0; i < kAccentColors.size(); ++i) {
        if (std::strcmp(kAccentColors[i].id, id) == 0)
            return static_cast<int>(i);
    }
    return -1;
}

inline const AccentSpec* findAccentById(const char* id) {
    if (!id)
        return nullptr;
    if (std::strcmp(kSignalCultRed.id, id) == 0)
        return &kSignalCultRed;
    const int idx = findAccentIndexById(id);
    return idx >= 0 ? &kAccentColors[static_cast<size_t>(idx)] : nullptr;
}

// Canonical surface colors from styleguide/LEGENDE.md.
struct SurfacePalette {
    NVGcolor panelTop;
    NVGcolor panelBottom;
    NVGcolor band;
    NVGcolor cvArea;
    NVGcolor inputArea;
    NVGcolor divider;
    NVGcolor outputSurface;
    NVGcolor outputInk;
    NVGcolor displayGlass;
    NVGcolor panelInk;
    NVGcolor mutedInk;
};

inline SurfacePalette surfacePalette(bool dark) {
    if (dark) {
        return {
            rgbHex(0x242425),
            rgbHex(0x181819),
            rgbHex(0x252527),
            rgbHex(0x19191A),
            rgbHex(0x1D1D1F),
            rgbHex(0x363638),
            rgbHex(0xF3F3F0),
            rgbHex(0x252525),
            rgbHex(0x10100E),
            rgbHex(0xEFEFED),
            gray(165),
        };
    }
    return {
        rgbHex(0xEFEFEE),
        rgbHex(0xE0E0DF),
        rgbHex(0xE9E9E8),
        rgbHex(0xE1E1E0),
        rgbHex(0xE7E7E6),
        rgbHex(0xCCCCCC),
        rgbHex(0x242425),
        rgbHex(0xEFEFED),
        rgbHex(0x10100E),
        rgbHex(0x252525),
        gray(102),
    };
}

inline SurfacePalette surfacePalette() {
    return surfacePalette(rack::settings::preferDarkPanels);
}

} // namespace sc
