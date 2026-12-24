#pragma once

#include "brand.hpp"
#include "module.hpp"
#include "palette.hpp"

#include <rack.hpp>

#include <string>

namespace sc::ui {

// Canonical Signal Cult Rack grid constants (styleguide/LEGENDE.md).
inline constexpr float kHp = 15.f;
inline constexpr float kPanelHeight = 380.f;
inline constexpr float kHeaderLineY = 41.5f;
inline constexpr float kFooterLineY = 355.5f;
inline constexpr float kFirstRowY = 66.f;
inline constexpr float kRowPitch = 38.f;
inline constexpr float kCompactRowPitch = 32.f;
inline constexpr float kCardRadius = 5.f;
inline constexpr float kPanelInset = 12.f;
inline constexpr float kCvInputX = 31.f;
inline constexpr float kCvKnobX = 109.f;
inline constexpr float kCvCaptionX = 49.f;
inline constexpr float kPrimaryIoY = 306.f;
inline constexpr float kPanelActionSize = 24.f;
inline constexpr float kPanelActionGap = 4.f;

enum class PanelGrid { Standard, Compact };

constexpr float rowPitch(PanelGrid grid) {
    return grid == PanelGrid::Compact ? kCompactRowPitch : kRowPitch;
}

constexpr float rowY(int row, PanelGrid grid = PanelGrid::Standard) {
    return kFirstRowY + static_cast<float>(row) * rowPitch(grid);
}

// Rack updates the voltage-dependent plug light before stepping its children.
// Apply our connection indicator afterwards, without changing engine voltages,
// Rack's global settings or the plug's native top-of-stack visibility.
struct ConnectionLightSource {
    virtual ~ConnectionLightSource() = default;
    virtual NVGcolor connectionLightColor(rack::app::CableWidget* cable) const {
        return cable->color;
    }
};

struct ConnectionPlugLight : rack::widget::Widget {
    ConnectionPlugLight() { box.size = rack::math::Vec(0.f, 0.f); }

    void step() override {
        auto* plug = static_cast<rack::app::PlugWidget*>(parent);
        if (!plug)
            return;
        auto* cable = plug->getCable();
        if (!cable)
            return;
        auto* source = dynamic_cast<ConnectionLightSource*>(cable->getPort(plug->getType()));
        if (!source)
            return; // A dragged plug can now belong to a different plugin.
        auto* light = plug->getFirstDescendantOfType<rack::app::MultiLightWidget>();
        if (light)
            light->color = cable->isComplete() ? source->connectionLightColor(cable) : nvgRGBA(0, 0, 0, 0);
    }
};

template <typename Port>
struct ConnectionPort : Port, ConnectionLightSource {
    void step() override {
        Port::step();
        if (!this->module || !APP || !APP->scene || !APP->scene->rack)
            return;
        auto* cable = APP->scene->rack->getTopCable(this);
        if (!cable)
            return;
        auto* plug = cable->getPlug(this->type);
        if (plug && !plug->template getFirstDescendantOfType<ConnectionPlugLight>())
            plug->addChild(new ConnectionPlugLight);
    }
};

// Inverted-contrast output port for dark output cards in Light mode and light output cards in Dark mode.
struct OutputPort : ConnectionPort<rack::app::ThemedSvgPort> {
    OutputPort() {
        setSvg(rack::window::Svg::load(rack::asset::system("res/ComponentLibrary/PJ301M-dark.svg")),
               rack::window::Svg::load(rack::asset::system("res/ComponentLibrary/PJ301M.svg")));
    }
};

using InputPort = ConnectionPort<rack::componentlibrary::ThemedPJ301MPort>;

// Procedural panel section card (input/cv/output surface) with optional row dividers.
struct SectionCard : rack::widget::TransparentWidget {
    enum class Kind { Input, Cv, Output, Band };
    Kind kind = Kind::Input;
    float radius = kCardRadius;
    int rows = 0;
    float rowStep = kRowPitch;
    float firstDividerY = 0.f;

    SectionCard(rack::math::Vec pos, rack::math::Vec size, Kind cardKind = Kind::Input, int rowCount = 0)
        : kind(cardKind), rows(rowCount) {
        box.pos = pos;
        box.size = size;
    }

    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        const auto pal = surfacePalette();
        NVGcolor fill = pal.inputArea;
        if (kind == Kind::Cv)
            fill = pal.cvArea;
        else if (kind == Kind::Output)
            fill = pal.outputSurface;
        else if (kind == Kind::Band)
            fill = pal.band;

        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.f, 0.f, box.size.x, box.size.y, radius);
        nvgFillColor(vg, fill);
        nvgFill(vg);

        if (rows > 1) {
            const float step = firstDividerY > 0.f ? rowStep : (box.size.y / float(rows));
            nvgStrokeColor(vg, pal.divider);
            nvgStrokeWidth(vg, 0.65f);
            for (int i = 1; i < rows; ++i) {
                const float y = firstDividerY > 0.f ? (firstDividerY + float(i - 1) * step) : (step * float(i));
                nvgBeginPath(vg);
                nvgMoveTo(vg, 6.f, y);
                nvgLineTo(vg, box.size.x - 6.f, y);
                nvgStroke(vg);
            }
        }
        nvgRestore(vg);
    }
};

// Crisp static panel caption respecting Light/Dark and optional output-surface contrast inversion.
struct Caption : rack::widget::TransparentWidget {
    std::string text;
    float fontSize = 8.2f;
    float tracking = 0.45f;
    int align = NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE;
    bool onOutputSurface = false;
    bool muted = false;

    Caption(rack::math::Vec pos, rack::math::Vec size, std::string label, float sizePx = 8.2f,
            bool invertedOutput = false)
        : text(std::move(label)), fontSize(sizePx), onOutputSurface(invertedOutput) {
        box.pos = pos;
        box.size = size;
    }

    void draw(const DrawArgs& args) override {
        const auto& font = APP->window->uiFont;
        if (!font || text.empty())
            return;
        auto* vg = args.vg;
        const auto pal = surfacePalette();
        const NVGcolor ink = onOutputSurface ? pal.outputInk : (muted ? pal.mutedInk : pal.panelInk);
        const float tx = (align & NVG_ALIGN_CENTER) ? box.size.x * .5f
                       : (align & NVG_ALIGN_RIGHT)  ? box.size.x
                                                    : 0.f;
        const float ty = (align & NVG_ALIGN_MIDDLE) ? box.size.y * .5f
                       : (align & NVG_ALIGN_BOTTOM) ? box.size.y
                                                    : 0.f;
        nvgSave(vg);
        nvgFontFaceId(vg, font->handle);
        nvgFontSize(vg, fontSize);
        nvgTextLetterSpacing(vg, tracking);
        nvgTextAlign(vg, align);
        nvgFillColor(vg, ink);
        nvgText(vg, tx, ty, text.c_str(), nullptr);
        nvgRestore(vg);
    }
};

// Convenience ModuleWidget base wiring Light/Dark SVGs, screws, cached brand chrome, and accent menu.
struct PanelBase : rack::app::ModuleWidget {
    void initPanel(rack::plugin::Plugin* plugin, const std::string& lightSvgPath,
                   const std::string& darkSvgPath, const ModuleBase* scModule, const char* title = nullptr,
                   float titleX = 12.f, float titleRight = 0.f, bool showFooter = true,
                   const char* footerLabel = "SIGNAL CULT") {
        setPanel(rack::createPanel(rack::asset::plugin(plugin, lightSvgPath),
                                   rack::asset::plugin(plugin, darkSvgPath)));
        addPanelScrews(*this, scModule);
        if (title)
            addPanelBrand(*this, plugin, title, titleX, titleRight, showFooter, footerLabel);
    }

    void appendContextMenu(rack::ui::Menu* menu) override {
        if (auto* scMod = dynamic_cast<ModuleBase*>(module)) {
            if (scMod->hasSelectableAccent) {
                menu->addChild(new rack::ui::MenuSeparator);
                addAccentMenu(menu, scMod);
            }
        }
    }
};

} // namespace sc::ui
