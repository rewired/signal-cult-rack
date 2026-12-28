#pragma once
#include "palette.hpp"
#include <rack.hpp>
#include <filesystem>
#include <fstream>
#include <map>
namespace sc::ui {
struct PadArt {
    rack::plugin::Plugin* pluginInstance = nullptr;
    using Swap = std::pair<const char*, unsigned>;

    static unsigned mix(unsigned a, unsigned b, float amount) {
        unsigned result = 0;
        for (int shift : {16, 8, 0}) {
            const float from = (a >> shift) & 255, to = (b >> shift) & 255;
            result |= unsigned(std::round(from + (to - from) * amount)) << shift;
        }
        return result;
    }

    rack::window::Svg* paint(const std::string& name, unsigned key, const std::vector<Swap>& swaps) {
        static std::map<std::string, std::string> sources;
        static std::map<std::pair<std::string, unsigned>, std::unique_ptr<rack::window::Svg>> drawings;
        // Dragging a color slider visits many tones.
        if (drawings.size() > 256)
            drawings.clear();
        auto& drawing = drawings[{name, key}];
        if (drawing)
            return drawing.get();
        drawing = std::make_unique<rack::window::Svg>();
        auto& source = sources[name];
        if (source.empty()) {
            std::ifstream file(std::filesystem::u8path(rack::asset::plugin(pluginInstance, "res/scenes/" + name + ".svg")));
            source.assign(std::istreambuf_iterator<char>(file), {});
        }
        auto text = source;
        for (const auto& swap : swaps) {
            const auto tone = rack::string::f("#%06x", swap.second);
            for (size_t at = 0; (at = text.find(swap.first, at)) != std::string::npos; at += tone.size())
                text.replace(at, tone.size(), tone);
        }
        try {
            drawing->loadString(text);
        }
        catch (const std::exception& error) {
            WARN("Scenes pad %s: %s", name.c_str(), error.what());
        }
        return drawing.get();
    }

    rack::window::Svg* lit(unsigned color) {
        return paint("PadLit", color, {{"#ffc21a", color}, {"#ffd35c", mix(color, 0xffffff, .45f)},
            {"#fff2c6", mix(color, 0xffffff, .85f)}, {"#a87b05", mix(color, 0x000000, .5f)}});
    }
    // Stored pads carry a hint of their color. Empty ones are plain rubber.
    rack::window::Svg* rubber(unsigned color, bool used) {
        const bool dark = rack::settings::preferDarkPanels;
        const std::array<unsigned, 3> tones = dark ? std::array<unsigned, 3>{0x5c5c5e, 0x434345, 0x707072}
            : std::array<unsigned, 3>{0xa9a9a8, 0x8e8e8d, 0xbcbcbb};
        static constexpr const char* bright[] = {"#a9a9a8", "#8e8e8d", "#bcbcbb"};
        static constexpr const char* dim[] = {"#5c5c5e", "#434345", "#707072"};
        std::vector<Swap> swaps;
        for (int i = 0; i < 3; ++i)
            swaps.push_back({(dark ? dim : bright)[i], used ? mix(tones[i], color, .3f)
                : mix(tones[i], dark ? 0x1c1c1d : 0xc4c4c3, .55f)});
        return paint(dark ? "Pad-dark" : "Pad", used ? color : ~0u, swaps);
    }
};

struct PerformancePad : rack::app::Switch {
    PadArt art;
    std::function<bool()> selected;
    std::function<NVGcolor()> color;
    std::string label;

    PerformancePad() {
        momentary = true;
        box.size = {32.f, 28.f};
    }
    void draw(const DrawArgs& args) override {
        const bool current = selected && selected();
        const bool on = current || (getParamQuantity() && getParamQuantity()->getValue() > .5f);
        auto c = color();
        auto byte = [](float v) { return unsigned(std::round(255.f * v)); };
        unsigned rgb = byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
        auto svg = on ? art.lit(rgb) : art.rubber(rgb, false);
        auto vg = args.vg;
        nvgSave(vg);
        nvgScale(vg, .5f, .5f);
        if (svg) svg->draw(vg);
        nvgRestore(vg);
        nvgSave(vg);
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        nvgFontSize(vg, 10.5f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, on ? nvgRGB(18,19,19) : surfacePalette().panelInk);
        nvgText(vg, 16, 14, label.c_str(), nullptr);
        if (current) {
            nvgBeginPath(vg);
            nvgRect(vg, 10, 21, 12, 1);
            nvgFill(vg);
        }
        nvgRestore(vg);
    }
};
} // namespace sc::ui
