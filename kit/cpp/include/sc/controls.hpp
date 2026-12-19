#pragma once

#include "brand.hpp"
#include "palette.hpp"

#include <rack.hpp>

#include <functional>
#include <memory>
#include <string>

namespace sc::ui {

// Reusable safe ui::Tooltip lifecycle helper.
struct TooltipOwner {
    rack::ui::Tooltip* tip = nullptr;

    ~TooltipOwner() { close(); }

    void open(const std::string& text) {
        if (text.empty()) {
            close();
            return;
        }
        if (!tip) {
            tip = new rack::ui::Tooltip;
            APP->scene->addChild(tip);
        }
        tip->text = text;
    }

    void update(const std::string& text) {
        if (tip)
            tip->text = text;
    }

    void close() {
        if (tip) {
            tip->requestDelete();
            tip = nullptr;
        }
    }
};

// Standard Signal Cult round Rack panel action button (top caption + VCVButton + hover/press glow).
struct PanelButton : rack::ui::Button {
    std::function<void()> activate;
    std::function<bool()> isEnabledFn;
    std::shared_ptr<rack::window::Svg> released =
        rack::window::Svg::load(rack::asset::system("res/ComponentLibrary/VCVButton_0.svg"));
    std::shared_ptr<rack::window::Svg> pressed =
        rack::window::Svg::load(rack::asset::system("res/ComponentLibrary/VCVButton_1.svg"));

    bool isEnabled() const { return !isEnabledFn || isEnabledFn(); }

    void onAction(const ActionEvent&) override {
        if (activate && isEnabled())
            activate();
    }

    void draw(const DrawArgs& args) override {
        const auto& font = APP->window->uiFont;
        if (!font)
            return;
        const bool active = isEnabled();
        const bool down = active && APP->event->getDraggedWidget() == this;
        const bool hovered = active && APP->event->getHoveredWidget() == this;
        const auto& face = down ? pressed : released;
        const auto size = face ? face->getSize() : rack::math::Vec(18.f, 18.f);
        const rack::math::Vec center(box.size.x * .5f, 22.f);

        nvgSave(args.vg);
        nvgFontFaceId(args.vg, font->handle);
        nvgFontSize(args.vg, 8.2f);
        nvgTextLetterSpacing(args.vg, .45f);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg, active ? panelGray(38, 239) : panelGray(118, 148));
        nvgText(args.vg, center.x, 6.f, text.c_str(), nullptr);

        if (hovered || down) {
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, center.x, center.y, 13.f);
            nvgFillPaint(args.vg, nvgRadialGradient(args.vg, center.x, center.y, 4.f, 13.f,
                                                    nvgRGBA(255, 255, 255, down ? 126 : 60),
                                                    nvgRGBA(255, 255, 255, 0)));
            nvgFill(args.vg);
        }
        if (face) {
            nvgSave(args.vg);
            nvgTranslate(args.vg, center.x - size.x * .5f, center.y - size.y * .5f);
            face->draw(args.vg);
            nvgRestore(args.vg);
        }
        if (hovered || down) {
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, center.x, center.y, down ? 4.5f : 2.8f);
            nvgFillColor(args.vg, gray(down ? 252 : 206));
            nvgFill(args.vg);
        }
        nvgRestore(args.vg);
    }
};

// Dark display glass (#10100E) with subtle bevel border.
inline void drawDisplayGlass(NVGcontext* vg, float x, float y, float w, float h, float radius = 3.5f) {
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillColor(vg, rgbHex(0x10100E));
    nvgFill(vg);
    nvgStrokeWidth(vg, 0.75f);
    nvgStrokeColor(vg, panelGray(175, 58));
    nvgStroke(vg);
}

// Compact pill toggle switch (e.g., UNI / BI) bound to a 2-state Rack param.
struct PillToggle : rack::app::Switch {
    std::string offLabel = "UNI";
    std::string onLabel = "BI";
    std::function<const AccentSpec&()> accentFn;

    PillToggle() { box.size = rack::math::Vec(29.f, 23.f); }

    void draw(const DrawArgs& args) override {
        const auto& font = APP->window->uiFont;
        if (!font)
            return;
        const bool on = getParamQuantity() && getParamQuantity()->getValue() > 0.5f;
        const bool dark = rack::settings::preferDarkPanels;
        const AccentSpec& accent = accentFn ? accentFn() : kAccentColors[4];
        auto* vg = args.vg;

        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 4.f);
        nvgFillColor(vg, on ? accentColor(accent, dark) : panelGray(212, 42, dark));
        nvgFill(vg);
        nvgStrokeWidth(vg, 0.8f);
        nvgStrokeColor(vg, on ? accentColor(accent, dark) : panelGray(152, 74, dark));
        nvgStroke(vg);

        nvgFontFaceId(vg, font->handle);
        nvgFontSize(vg, 8.f);
        nvgTextLetterSpacing(vg, .35f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, on ? (dark ? gray(22) : gray(245)) : panelGray(45, 224, dark));
        const auto& label = on ? onLabel : offLabel;
        nvgText(vg, box.size.x * .5f, box.size.y * .5f + 0.3f, label.c_str(), nullptr);
        nvgRestore(vg);
    }
};

} // namespace sc::ui
