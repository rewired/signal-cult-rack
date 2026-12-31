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
        if (image.width <= 0.f || image.height <= 0.f)
            return;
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

// Use the same geometry for button widgets and controls with native Rack drag behaviour.
// An empty arrow denotes a direct action. All icons share the text cap-height axis.
inline void drawPanelControl(NVGcontext* vg, rack::math::Vec size, const std::string& label,
                             const PanelIcon& icon, const PanelIcon& arrow, NVGcolor accent,
                             bool active = true, bool hovered = false, bool pressed = false,
                             bool selected = false) {
    const auto p = surfacePalette();
    const bool menu = bool(arrow.artwork);
    const bool symbol = bool(icon.artwork);
    const bool compact = size.x < 76.f || size.y <= 20.f;
    const bool tiny = size.x <= 40.f || size.y <= 15.f;
    const auto ink = !active ? p.mutedInk : selected ? p.outputInk : p.panelInk;
    const auto face = !active ? p.band : pressed ? panelGray(208, 52) : selected ? p.outputSurface
        : hovered ? panelGray(232, 48) : menu ? p.cvArea : panelGray(242, 39);
    const auto border = (pressed || hovered) && active ? panelGray(118, 116)
        : !active || menu ? p.divider : panelGray(184, 73);
    const float mid = size.y * .5f;
    nvgSave(vg);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, .375f, .375f, size.x - .75f, size.y - .75f, 3.f);
    nvgFillColor(vg, face);
    nvgFill(vg);
    nvgStrokeWidth(vg, .75f);
    nvgStrokeColor(vg, border);
    nvgStroke(vg);
    const float edge = tiny ? 2.f : compact ? 4.f : 7.f;
    constexpr float iconSize = 16.f, iconGap = 7.f;
    const float end = menu ? size.x - (tiny ? 11.f : compact ? 16.f : symbol ? 23.f : 21.f)
                           : size.x - edge;
    if (menu)
        arrow.draw(vg, {size.x - (tiny ? 6.f : compact ? 8.f : 11.f), mid},
                   tiny ? 10.f : compact ? 12.f : 14.f, active ? accent : ink);
    if (label.empty()) {
        icon.draw(vg, {size.x * .5f, mid}, 17.f, ink);
    } else if (const auto& font = APP->window->uiFont) {
        float x = symbol ? 4.f + iconSize + iconGap : edge;
        float px = tiny ? 8.f : compact ? 9.f : 9.5f;
        nvgFontFaceId(vg, font->handle);
        nvgTextLetterSpacing(vg, 0.f);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
        nvgFontSize(vg, px);
        float width = nvgTextBounds(vg, 0, 0, label.c_str(), nullptr, nullptr);
        if (!menu && width < end - x)
            x += (end - x - width) * .5f;
        if (symbol)
            icon.draw(vg, {x - iconGap - iconSize * .5f, mid}, iconSize, ink);
        if (end > x) {
            nvgIntersectScissor(vg, x, 0.f, end - x, size.y);
            nvgFillColor(vg, ink);
            // Nunito Bold cap height is about 0.70 em. Keep the baseline fixed
            // across values with and without descenders, even at fractional zoom.
            const float baseline = mid + px * .35f;
            if (width <= end - x)
                nvgText(vg, x, baseline, label.c_str(), nullptr);
            else {
                const float ellipsis = nvgTextBounds(vg, 0, 0, "…", nullptr, nullptr);
                NVGglyphPosition glyphs[128];
                int n = nvgTextGlyphPositions(vg, x, baseline, label.c_str(), nullptr, glyphs, 128);
                int i = 0;
                while (i < n && glyphs[i].maxx + ellipsis <= end) ++i;
                if (i < n) {
                    nvgText(vg, x, baseline, label.c_str(), glyphs[i].str);
                    nvgText(vg, glyphs[i].x, baseline, "…", nullptr);
                } else {
                    nvgText(vg, x, baseline, label.c_str(), nullptr);
                }
            }
        }
    }
    nvgRestore(vg);
}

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

    std::function<bool()> selected;
    std::function<NVGcolor()> accent;
    virtual std::string caption() const { return value ? value() : std::string(); }
    virtual bool hasMenu() const { return bool(chevron.artwork); }
    std::string description() const {
        if (hint) return hint();
        return text.empty() ? caption() : text;
    }

    bool isEnabled() const { return !enabled || enabled(); }

    void onAction(const ActionEvent&) override {
        if (activate && isEnabled())
            activate();
    }

    void onEnter(const EnterEvent& e) override {
        Button::onEnter(e);
        if (rack::settings::tooltips)
            tooltip.open(description());
    }

    void onLeave(const LeaveEvent& e) override {
        tooltip.close();
        Button::onLeave(e);
    }

    void step() override {
        if (tooltip.tip)
            tooltip.update(description());
        Button::step();
    }

    void draw(const DrawArgs& args) override {
        const bool active = isEnabled();
        const bool pressed = active && APP->event->getDraggedWidget() == this;
        const bool hovered = active && APP->event->getHoveredWidget() == this;
        drawPanelControl(args.vg, box.size, caption(), icon, hasMenu() ? chevron : PanelIcon{},
                         accent ? accent() : panelAccent(kSignalCultRed), active, hovered, pressed,
                         selected && selected());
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
