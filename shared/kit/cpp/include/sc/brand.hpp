#pragma once

#include "module.hpp"
#include "palette.hpp"

#include <rack.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <string>

namespace sc::ui {

inline std::string brandTitleFontPath(rack::plugin::Plugin* plugin) {
    return rack::asset::plugin(plugin, "res/brand/Oxanium-SemiBold.ttf");
}

inline std::string brandFooterFontPath() {
    return rack::asset::system("res/fonts/Nunito-Bold.ttf");
}

inline std::string monoFontPath() {
    return rack::asset::system("res/fonts/ShareTechMono-Regular.ttf");
}

inline std::string dsegFontPath() {
    return rack::asset::system("res/fonts/DSEG7ClassicMini-Regular.ttf");
}

inline float drawSignet(NVGcontext* vg, rack::window::Svg& svg, rack::math::Vec position, float height) {
    const auto svgSize = svg.getSize();
    if (svgSize.y <= 0.f)
        return 0.f;
    const float scale = height / svgSize.y;
    nvgSave(vg);
    nvgTranslate(vg, position.x, position.y - height * .5f);
    nvgScale(vg, scale, scale);
    svg.draw(vg);
    nvgRestore(vg);
    return svgSize.x * scale;
}

// FramebufferWidget that invalidates automatically on theme changes or external revision bumps.
struct ThemeFramebuffer : rack::widget::FramebufferWidget {
    const std::atomic<uint32_t>* revisionSource = nullptr;
    bool lastDark = false;
    uint32_t lastRevision = 0;
    bool initialized = false;

    void step() override {
        const bool dark = rack::settings::preferDarkPanels;
        const uint32_t rev = revisionSource ? revisionSource->load(std::memory_order_acquire) : 0;
        if (!initialized || dark != lastDark || rev != lastRevision) {
            lastDark = dark;
            lastRevision = rev;
            initialized = true;
            setDirty();
        }
        rack::widget::FramebufferWidget::step();
    }
};

// Unified Signal Cult panel header (full 70x108 Sigil + Oxanium-SemiBold 12.2px title)
// and optional footer (simplified 13px Favicon + Nunito-Bold 7.5px product brand).
struct PanelBrand : rack::widget::TransparentWidget {
    rack::plugin::Plugin* plugin = nullptr;
    std::string title;
    std::string footerText;
    float titleX = 12.f;
    float titleRight = 0.f;
    bool showFooter = true;
    std::shared_ptr<rack::window::Svg> light;
    std::shared_ptr<rack::window::Svg> dark;
    std::shared_ptr<rack::window::Svg> faviconLight;
    std::shared_ptr<rack::window::Svg> faviconDark;

    PanelBrand(rack::plugin::Plugin* pluginInstance, std::string panelTitle, float x, float rightX,
               bool footer = true, std::string footerLabel = "SIGNAL CULT")
        : plugin(pluginInstance),
          title(std::move(panelTitle)),
          footerText(std::move(footerLabel)),
          titleX(x),
          titleRight(rightX),
          showFooter(footer) {
        if (plugin) {
            light = rack::window::Svg::load(rack::asset::plugin(plugin, "res/brand/signal-cult-light.svg"));
            dark = rack::window::Svg::load(rack::asset::plugin(plugin, "res/brand/signal-cult-dark.svg"));
            faviconLight =
                rack::window::Svg::load(rack::asset::plugin(plugin, "res/brand/signal-cult-favicon-light.svg"));
            faviconDark =
                rack::window::Svg::load(rack::asset::plugin(plugin, "res/brand/signal-cult-favicon-dark.svg"));
        }
    }

    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        const bool isDark = rack::settings::preferDarkPanels;
        const auto& signet = isDark ? dark : light;
        const auto& miniMark = isDark ? (faviconDark ? faviconDark : dark) : (faviconLight ? faviconLight : light);
        const auto titleFont = plugin ? APP->window->loadFont(brandTitleFontPath(plugin)) : nullptr;

        nvgSave(vg);
        float signetWidth = 0.f;
        if (signet && !title.empty())
            signetWidth = drawSignet(vg, *signet, rack::math::Vec(titleX, 21.f), 30.f);

        const float textX = titleX + (signetWidth > 0.f ? signetWidth + 7.f : 0.f);
        const float maxRight = titleRight > 0.f ? titleRight : (box.size.x - 10.f);
        if (!title.empty()) {
            const auto& activeFont = titleFont ? titleFont : APP->window->uiFont;
            if (activeFont) {
                nvgFontFaceId(vg, activeFont->handle);
                nvgFontSize(vg, 12.2f);
                nvgTextLetterSpacing(vg, 0.f);
                nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
                const float width = nvgTextBounds(vg, 0.f, 0.f, title.c_str(), nullptr, nullptr);
                nvgTextLetterSpacing(vg, std::min(.8f, (maxRight - textX - width) / float(title.size())));
                nvgFillColor(vg, panelGray(20, 244));
                nvgText(vg, textX, 25.3f, title.c_str(), nullptr);
            }
        }

        if (showFooter && !footerText.empty()) {
            const auto footerFont = APP->window->loadFont(brandFooterFontPath());
            const auto& activeFooter = footerFont ? footerFont : APP->window->uiFont;
            if (activeFooter) {
                nvgFontFaceId(vg, activeFooter->handle);
                nvgFontSize(vg, 7.5f);
                nvgTextLetterSpacing(vg, 0.f);
                nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
                const float markHeight = 13.f;
                const float markWidth =
                    (miniMark && miniMark->getSize().y > 0.f)
                        ? markHeight * (miniMark->getSize().x / miniMark->getSize().y)
                        : 0.f;
                const float markSpace = markWidth > 0.f ? markWidth + 4.f : 0.f;
                // Allow a 15 px screw and 2 px clearance at either end of the rail.
                const float available = box.size.x - 34.f - markSpace;
                auto measure = [&](const char* s) {
                    return nvgTextBounds(vg, 0.f, 0.f, s, nullptr, nullptr);
                };
                const char* label = footerText.c_str();
                // FontStash rounds individual glyph positions at Rack's render scale.
                // Measure each candidate with its final tracking before centering it.
                float brandWidth = 0.f;
                for (float tracking : {1.1f, .4f, 0.f}) {
                    nvgTextLetterSpacing(vg, tracking);
                    brandWidth = measure(label);
                    if (brandWidth <= available)
                        break;
                }
                if (brandWidth > available) {
                    label = "SIGNAL CULT";
                    brandWidth = measure(label);
                }
                if (brandWidth > available) {
                    label = "";
                    brandWidth = 0.f;
                }
                const float start = (box.size.x - brandWidth - (*label ? markSpace : markWidth)) * .5f;
                if (miniMark)
                    drawSignet(vg, *miniMark, rack::math::Vec(start, 368.f), markHeight);
                nvgFillColor(vg, panelGray(20, 244));
                nvgText(vg, start + markSpace, 368.f, label, nullptr);
            }
        }
        nvgRestore(vg);
    }
};

inline ThemeFramebuffer* addPanelBrand(rack::app::ModuleWidget& panel, rack::plugin::Plugin* plugin,
                                       const char* title, float titleX, float titleRight = 0.f,
                                       bool showFooter = true,
                                       const char* footerLabel = "SIGNAL CULT") {
    auto* fb = new ThemeFramebuffer;
    fb->box.size = panel.box.size;
    auto* brand = new PanelBrand(plugin, title ? title : "", titleX, titleRight, showFooter,
                                 footerLabel ? footerLabel : "");
    brand->box.size = panel.box.size;
    fb->addChild(brand);
    panel.addChild(fb);
    return fb;
}

// High-detail procedural Phillips screw (fixed lighting, per-instance slotAngle).
struct PanelScrew : rack::widget::TransparentWidget {
    float slotAngle = 0.f;

    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        const auto center = box.size.div(2.f);
        nvgSave(vg);
        nvgTranslate(vg, center.x, center.y);

        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, .45f, 6.2f);
        nvgFillColor(vg, panelGray(136, 18));
        nvgFill(vg);

        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, 5.85f);
        nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, -5.85f, 0.f, 5.85f, panelGray(249, 104),
                                           panelGray(151, 38)));
        nvgFill(vg);

        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, 5.15f);
        nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, -5.15f, 0.f, 5.15f, panelGray(227, 70),
                                           panelGray(191, 55)));
        nvgFill(vg);

        nvgRotate(vg, slotAngle);
        nvgBeginPath(vg);
        nvgMoveTo(vg, -.62f, -3.55f);
        nvgLineTo(vg, .62f, -3.55f);
        nvgLineTo(vg, 1.03f, -1.03f);
        nvgLineTo(vg, 3.55f, -.62f);
        nvgLineTo(vg, 3.55f, .62f);
        nvgLineTo(vg, 1.03f, 1.03f);
        nvgLineTo(vg, .62f, 3.55f);
        nvgLineTo(vg, -.62f, 3.55f);
        nvgLineTo(vg, -1.03f, 1.03f);
        nvgLineTo(vg, -3.55f, .62f);
        nvgLineTo(vg, -3.55f, -.62f);
        nvgLineTo(vg, -1.03f, -1.03f);
        nvgClosePath(vg);
        nvgFillColor(vg, panelGray(122, 18));
        nvgFill(vg);
        nvgRestore(vg);
    }
};

inline void addPanelScrews(rack::app::ModuleWidget& widget, const ScrewAngles& angles,
                           bool twoScrewsOnly = false) {
    const float pitch = rack::app::RACK_GRID_WIDTH;
    const float right = widget.box.size.x - pitch;
    const float bottom = rack::app::RACK_GRID_HEIGHT - pitch;
    if (twoScrewsOnly || widget.box.size.x <= pitch * 3.f) {
        const std::array<rack::math::Vec, 2> positions{{
            rack::math::Vec(0.f, 0.f),
            rack::math::Vec(right, bottom),
        }};
        for (size_t i = 0; i < positions.size(); ++i) {
            auto* screw = rack::createWidget<PanelScrew>(positions[i]);
            screw->box.size = rack::math::Vec(pitch, pitch);
            screw->slotAngle = angles[i];
            widget.addChild(screw);
        }
        return;
    }
    const std::array<rack::math::Vec, 4> positions{{
        rack::math::Vec(0.f, 0.f),
        rack::math::Vec(right, 0.f),
        rack::math::Vec(0.f, bottom),
        rack::math::Vec(right, bottom),
    }};
    for (size_t i = 0; i < angles.size(); ++i) {
        auto* screw = rack::createWidget<PanelScrew>(positions[i]);
        screw->box.size = rack::math::Vec(pitch, pitch);
        screw->slotAngle = angles[i];
        widget.addChild(screw);
    }
}

inline void addPanelScrews(rack::app::ModuleWidget& widget, const ModuleBase* module,
                           bool twoScrewsOnly = false) {
    addPanelScrews(widget, module ? module->screwAngles : randomScrewAngles(), twoScrewsOnly);
}

} // namespace sc::ui
