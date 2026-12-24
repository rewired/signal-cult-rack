#pragma once

#include "brand.hpp"
#include "layout.hpp"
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

// Monochrome Material Symbols are shared with the manuals. Tint a local
// copy of each shape so Rack's cached artwork can serve both themes.
struct PanelIcon {
    std::shared_ptr<rack::window::Svg> artwork;

    PanelIcon() = default;
    PanelIcon(rack::plugin::Plugin* plugin, const std::string& name)
        : artwork(rack::window::Svg::load(rack::asset::plugin(plugin, "res/panel-icons/" + name + ".svg"))) {}

    void draw(NVGcontext* vg, rack::math::Vec center, float size, NVGcolor ink) const {
        if (!artwork || !artwork->handle)
            return;
        auto image = *artwork->handle;
        const auto color = [](float channel) { return static_cast<unsigned>(std::lround(channel * 255.f)); };
        const unsigned rgba = color(ink.r) | (color(ink.g) << 8) | (color(ink.b) << 16) | (color(ink.a) << 24);
        nvgSave(vg);
        nvgTranslate(vg, center.x - size / 2.f, center.y - size / 2.f);
        nvgScale(vg, size / image.width, size / image.height);
        for (auto* shape = image.shapes; shape; shape = shape->next) {
            auto tinted = *shape;
            tinted.next = nullptr;
            tinted.fill.color = rgba;
            auto glyph = image;
            glyph.shapes = &tinted;
            rack::window::svgDraw(vg, &glyph);
        }
        nvgRestore(vg);
    }
};

// Flat panel action or selector. Selectors display the current value and a
// trailing chevron. Both use the same surface, hit area and feedback.
struct PanelActionButton : rack::ui::Button {
    PanelIcon icon;
    PanelIcon chevron;
    TooltipOwner tooltip;
    std::function<void()> activate;
    std::function<bool()> enabled;
    std::function<std::string()> value;
    std::function<std::string()> hint;

    PanelActionButton() { box.size = {kPanelActionSize, kPanelActionSize}; }

    bool isEnabled() const { return !enabled || enabled(); }

    void onAction(const ActionEvent&) override {
        if (activate && isEnabled())
            activate();
    }

    void onEnter(const EnterEvent& e) override {
        Button::onEnter(e);
        if (rack::settings::tooltips)
            tooltip.open(hint ? hint() : text);
    }

    void onLeave(const LeaveEvent& e) override {
        tooltip.close();
        Button::onLeave(e);
    }

    void step() override {
        if (tooltip.tip && hint)
            tooltip.update(hint());
        Button::step();
    }

    void draw(const DrawArgs& args) override {
        const bool active = isEnabled();
        const bool pressed = active && APP->event->getDraggedWidget() == this;
        const bool hovered = active && APP->event->getHoveredWidget() == this;
        const auto p = surfacePalette();
        const auto ink = active ? p.panelInk : p.mutedInk;
        const auto face = pressed ? panelGray(208, 52) : hovered ? panelGray(232, 48)
            : active ? panelGray(242, 39) : p.band;
        const auto border = pressed || hovered ? panelGray(118, 116)
            : active ? panelGray(184, 73) : p.divider;
        const float y = box.size.y / 2.f;
        auto* vg = args.vg;
        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, .375f, .375f, box.size.x - .75f, box.size.y - .75f, 3.f);
        nvgFillColor(vg, face);
        nvgFill(vg);
        nvgStrokeWidth(vg, .75f);
        nvgStrokeColor(vg, border);
        nvgStroke(vg);
        if (!value) {
            icon.draw(vg, {box.size.x / 2.f, y}, 17.f, ink);
        } else {
            const float x = icon.artwork ? 24.f : 8.f;
            icon.draw(vg, {13.f, y}, 16.f, ink);
            chevron.draw(vg, {box.size.x - 13.f, y}, 14.f, ink);
            if (const auto& font = APP->window->uiFont) {
                nvgFontFaceId(vg, font->handle);
                nvgFontSize(vg, 9.5f);
                nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
                nvgFillColor(vg, ink);
                nvgIntersectScissor(vg, x, 0.f, std::max(0.f, box.size.x - x - 24.f), box.size.y);
                const std::string label = value();
                nvgText(vg, x, y, label.c_str(), nullptr);
            }
        }
        nvgRestore(vg);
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
