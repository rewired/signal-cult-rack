#pragma once

#include "module.hpp"
#include "palette.hpp"

#include <rack.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

namespace sc::ui {

inline constexpr float kCvSweepStartFrac = 0.375f; // 7:30 o'clock
inline constexpr float kCvSweepRangeFrac = 0.75f;  // 270 degrees

inline float cvKnobAngle(float normalizedValue) {
    return kFullRotation * (kCvSweepStartFrac + kCvSweepRangeFrac * normalizedValue);
}

// Pure math helper for Signal Cult CV modulation (testable without NanoVG).
struct CvModResult {
    float spanLow = 0.5f;
    float spanHigh = 0.5f;
    float liveNorm = 0.5f;
};

inline CvModResult evaluateCvModulation(float baseNorm, float influence, float voltage,
                                        float lowVolts, float highVolts, bool directMode) {
    const float base = rack::math::clamp(baseNorm, 0.f, 1.f);
    const float depth = rack::math::clamp(influence, -1.f, 1.f);
    const float clampedV = rack::math::clamp(voltage, lowVolts, highVolts);
    if (directMode) {
        const float denom = std::max(1e-6f, highVolts - lowVolts);
        const float u = rack::math::clamp((clampedV - lowVolts) / denom, 0.f, 1.f);
        return {0.f, 1.f, u};
    }
    const float scale = std::max(std::abs(lowVolts), std::abs(highVolts));
    const float normV = scale > 0.f ? (clampedV / scale) : 0.f;
    const float vLow = scale > 0.f ? (lowVolts / scale) : 0.f;
    const float vHigh = scale > 0.f ? (highVolts / scale) : 0.f;
    const float endA = rack::math::clamp(base + depth * vLow, 0.f, 1.f);
    const float endB = rack::math::clamp(base + depth * vHigh, 0.f, 1.f);
    const float live = rack::math::clamp(base + depth * normV, 0.f, 1.f);
    return {std::min(endA, endB), std::max(endA, endB), live};
}

struct CvKnobVisualState {
    float baseNorm = 0.5f;          // 0..1 saved base value (pointer)
    float spanLow = 0.5f;           // 0..1 modulation span start
    float spanHigh = 0.5f;          // 0..1 modulation span end
    float liveNorm = 0.5f;          // 0..1 effective live value (mono dot)
    bool active = true;             // false = unmapped/disabled visual style
    bool modulated = true;          // true = Modulation mode, false = Direct CV
    bool cvConnected = false;       // true = show live dot(s) & accent span
    bool hasAccent = true;          // false = neutral monochrome
    bool locked = false;            // optional lock indicator (Video)
    int polyVoices = 0;             // >0 uses polyLiveNorms instead of liveNorm
    const float* polyLiveNorms = nullptr;
    bool hideLiveDot = false;
};

struct CvKnobGeometry {
    float size = 30.f;
    float ringRadius = 13.f;
    float knobRadius = 9.f;
    float trackWidth = 1.7f;
    float arcWidth = 2.8f;
    float dotRadius = 2.7f;
    float glowRadius = 6.5f;
};

// Shared Signal Cult CV knob NanoVG renderer (styleguide/LEGENDE.md).
inline void drawCvKnob(NVGcontext* vg, const CvKnobGeometry& geom, const CvKnobVisualState& state,
                       bool dark, const AccentSpec& accent) {
    const float center = geom.size * .5f;
    const auto arc = [&](float low, float high, float width, NVGcolor ink) {
        nvgBeginPath(vg);
        nvgArc(vg, center, center, geom.ringRadius, cvKnobAngle(low), cvKnobAngle(high), NVG_CW);
        nvgStrokeWidth(vg, width);
        nvgStrokeColor(vg, ink);
        nvgStroke(vg);
    };

    nvgSave(vg);
    const bool colored = state.active && state.hasAccent && (state.cvConnected || !state.modulated);
    const NVGcolor ringInk = colored ? accentColor(accent, dark) : panelGray(85, 177, dark);

    // Outer track
    NVGcolor track = panelGray(state.active ? 159 : 191, state.active ? 92 : 59, dark);
    if (state.active && state.modulated)
        track = panelGray(119, 48, dark);
    if (state.active && state.hasAccent && (state.cvConnected || !state.modulated))
        track = nvgLerpRGBA(track, ringInk, state.modulated ? .14f : .85f);
    arc(0.f, 1.f, geom.trackWidth, track);

    // Modulation span arc
    if (state.active && state.modulated && state.cvConnected && state.spanLow != state.spanHigh) {
        const NVGcolor rangeInk =
            state.hasAccent ? nvgLerpRGBA(accentColor(accent, dark), gray(0), .18f) : ringInk;
        arc(std::min(state.spanLow, state.spanHigh), std::max(state.spanLow, state.spanHigh),
            geom.arcWidth, rangeInk);
    }

    // Center knob body
    nvgBeginPath(vg);
    nvgCircle(vg, center, center, geom.knobRadius);
    nvgFillColor(vg, panelGray(state.active ? 60 : 115, state.active ? 42 : 34, dark));
    nvgFill(vg);
    nvgStrokeColor(vg, panelGray(state.active ? 34 : 92, state.active ? 101 : 60, dark));
    nvgStrokeWidth(vg, 1.f);
    nvgStroke(vg);

    // Pointer showing base value
    const float phase = cvKnobAngle(rack::math::clamp(state.baseNorm, 0.f, 1.f));
    const float innerR = geom.knobRadius * (3.f / 9.f);
    const float outerR = geom.knobRadius * (7.f / 9.f);
    nvgBeginPath(vg);
    nvgMoveTo(vg, center + innerR * std::cos(phase), center + innerR * std::sin(phase));
    nvgLineTo(vg, center + outerR * std::cos(phase), center + outerR * std::sin(phase));
    nvgStrokeWidth(vg, 1.5f);
    nvgStrokeColor(vg, panelGray(state.active && state.modulated ? 242 : 154,
                                 state.active && state.modulated ? 238 : 135, dark));
    nvgStroke(vg);

    // Live dot(s) with radial glow when CV is connected
    auto drawDot = [&](float valueNorm, float radialOffset) {
        const float live = cvKnobAngle(rack::math::clamp(valueNorm, 0.f, 1.f));
        const float r = geom.ringRadius + radialOffset;
        const float x = center + r * std::cos(live);
        const float y = center + r * std::sin(live);

        NVGcolor glow = state.hasAccent ? accent.bright : gray(242);
        glow.a = dark ? .42f : .24f;
        NVGcolor edge = glow;
        edge.a = 0.f;
        nvgBeginPath(vg);
        nvgCircle(vg, x, y, geom.glowRadius);
        nvgFillPaint(vg, nvgRadialGradient(vg, x, y, 2.f, geom.glowRadius, glow, edge));
        nvgFill(vg);

        nvgBeginPath(vg);
        nvgCircle(vg, x, y, geom.dotRadius);
        nvgStrokeWidth(vg, 1.25f);
        nvgStrokeColor(vg, gray(38));
        nvgStroke(vg);

        const NVGcolor spot = state.hasAccent ? nvgLerpRGBA(accent.bright, gray(255), .32f) : gray(252);
        nvgFillColor(vg, spot);
        nvgFill(vg);
    };

    if (state.active && state.cvConnected && !state.locked && !state.hideLiveDot) {
        if (state.polyVoices > 0 && state.polyLiveNorms) {
            for (int v = 0; v < state.polyVoices; ++v)
                drawDot(state.polyLiveNorms[v], 0.f);
        } else {
            drawDot(state.liveNorm, 0.f);
        }
    }

    // Optional lock badge (e.g., Video LockableCvKnob)
    if (state.locked) {
        const float bx = geom.size - 5.f;
        const float by = 5.f;
        nvgBeginPath(vg);
        nvgCircle(vg, bx, by, 3.6f);
        nvgFillColor(vg, accentColor(accent, dark));
        nvgFill(vg);
        nvgStrokeWidth(vg, 1.f);
        nvgStrokeColor(vg, gray(20));
        nvgStroke(vg);
    }

    nvgRestore(vg);
}

// -----------------------------------------------------------------------------
// 1. Native Dual-Knob Pair (STANDARD for all Rack-parameter modules)
//    Two stacked app::Knob widgets at one center:
//    - InfluenceRingKnob (outer ring, bound to native Influence ParamId [-1..+1])
//    - BaseCenterKnob    (center disc, bound to native Base ParamId)
//    Both get native Rack undo, MIDI/CV mapping, Shift fine drag, tooltips & reset!
// -----------------------------------------------------------------------------

struct InfluenceRingKnob : rack::app::Knob {
    std::function<bool()> visibleFn;

    void step() override {
        if (visibleFn)
            setVisible(visibleFn());
        rack::app::Knob::step();
    }

    CvKnobGeometry geom;
    std::function<CvKnobVisualState()> stateFn;
    std::function<const AccentSpec&()> accentFn;
    std::function<void(rack::ui::Menu*)> contextMenuFn;

    InfluenceRingKnob() {
        forceLinear = true;
        box.size = rack::math::Vec(geom.size, geom.size);
    }

    void draw(const DrawArgs& args) override {
        const CvKnobVisualState state = stateFn ? stateFn() : CvKnobVisualState{};
        const AccentSpec& accent = accentFn ? accentFn() : kAccentColors[4];
        drawCvKnob(args.vg, geom, state, rack::settings::preferDarkPanels, accent);
    }

    void appendContextMenu(rack::ui::Menu* menu) override {
        rack::app::Knob::appendContextMenu(menu);
        if (contextMenuFn)
            contextMenuFn(menu);
    }
};

struct BaseCenterKnob : rack::app::Knob {
    std::function<void(rack::ui::Menu*)> contextMenuFn;

    explicit BaseCenterKnob(float diameter = 20.f) {
        forceLinear = true;
        box.size = rack::math::Vec(diameter, diameter);
    }

    // Visuals are drawn cohesively by the underlying InfluenceRingKnob.
    void draw(const DrawArgs&) override {}

    void appendContextMenu(rack::ui::Menu* menu) override {
        rack::app::Knob::appendContextMenu(menu);
        if (contextMenuFn)
            contextMenuFn(menu);
    }
};

struct CvKnobPairHandle {
    InfluenceRingKnob* ring = nullptr;
    BaseCenterKnob* center = nullptr;
};

inline CvKnobPairHandle addCvKnobPair(rack::app::ModuleWidget& panel, rack::math::Vec centerPos,
                                      rack::engine::Module* module, int baseParamId, int influenceParamId,
                                      std::function<CvKnobVisualState()> stateFn,
                                      std::function<const AccentSpec&()> accentFn,
                                      const CvKnobGeometry& geom = {},
                                      std::function<void(rack::ui::Menu*)> extraMenuFn = nullptr) {
    auto* ring = rack::createParamCentered<InfluenceRingKnob>(centerPos, module, influenceParamId);
    ring->geom = geom;
    ring->box.size = rack::math::Vec(geom.size, geom.size);
    ring->box.pos = centerPos.minus(ring->box.size.div(2.f));
    ring->stateFn = std::move(stateFn);
    ring->accentFn = std::move(accentFn);
    ring->contextMenuFn = extraMenuFn;
    panel.addParam(ring);

    const float innerDiameter = (geom.knobRadius + 1.f) * 2.f;
    auto* center = rack::createParamCentered<BaseCenterKnob>(centerPos, module, baseParamId);
    center->box.size = rack::math::Vec(innerDiameter, innerDiameter);
    center->box.pos = centerPos.minus(center->box.size.div(2.f));
    center->contextMenuFn = std::move(extraMenuFn);
    panel.addParam(center);

    return {ring, center};
}

// -----------------------------------------------------------------------------
// 2. Dynamic-Target CV Knob (for dynamic VST3 host slots like Patchport)
//    Uses the exact same drawCvKnob() renderer, hit split, drag sensitivity,
//    Shift fine control, double-click reset, and tooltip lifecycle.
// -----------------------------------------------------------------------------

struct DynamicCvKnob : rack::widget::OpaqueWidget {
    CvKnobGeometry geom;
    rack::ui::Tooltip* tooltip = nullptr;
    bool adjustInfluence = false;
    bool dragging = false;

    std::function<bool()> isMappedFn;
    std::function<CvKnobVisualState()> stateFn;
    std::function<const AccentSpec&()> accentFn;
    std::function<std::string()> tooltipTextFn;
    std::function<void(bool isRing)> onDragBeginFn;
    std::function<void(bool isRing, float delta)> onDragDeltaFn;
    std::function<void(bool isRing)> onDragFinishFn;
    std::function<void(bool isRing)> onDoubleClickResetFn;

    DynamicCvKnob() { box.size = rack::math::Vec(geom.size, geom.size); }

    ~DynamicCvKnob() override { closeTooltip(); }

    void closeTooltip() {
        if (tooltip) {
            tooltip->requestDelete();
            tooltip = nullptr;
        }
    }

    void updateTooltip() {
        if (tooltip && tooltipTextFn)
            tooltip->text = tooltipTextFn();
    }

    void onEnter(const EnterEvent&) override {
        if (!tooltipTextFn || tooltip)
            return;
        tooltip = new rack::ui::Tooltip;
        APP->scene->addChild(tooltip);
        updateTooltip();
    }

    void onLeave(const LeaveEvent&) override { closeTooltip(); }

    void step() override {
        updateTooltip();
        rack::widget::OpaqueWidget::step();
    }

    void onButton(const ButtonEvent& e) override {
        if ((isMappedFn && !isMappedFn()) || e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        if (e.action == GLFW_PRESS) {
            const float c = geom.size * .5f;
            adjustInfluence = e.pos.minus(rack::math::Vec(c, c)).norm() > geom.knobRadius + 1.f;
        }
        e.consume(this);
    }

    void onDoubleClick(const DoubleClickEvent& e) override {
        if ((isMappedFn && !isMappedFn()) || !onDoubleClickResetFn)
            return;
        onDoubleClickResetFn(adjustInfluence);
        e.consume(this);
    }

    void onDragStart(const DragStartEvent& e) override {
        if (e.button != GLFW_MOUSE_BUTTON_LEFT || (isMappedFn && !isMappedFn()))
            return;
        dragging = true;
        if (onDragBeginFn)
            onDragBeginFn(adjustInfluence);
    }

    void onDragMove(const DragMoveEvent& e) override {
        if (!dragging || e.button != GLFW_MOUSE_BUTTON_LEFT || e.mouseDelta.y == 0.f || !onDragDeltaFn)
            return;
        const float fine = (APP->window->getMods() & GLFW_MOD_SHIFT) ? 0.1f : 1.f;
        const float delta = (-e.mouseDelta.y / 150.f) * fine;
        onDragDeltaFn(adjustInfluence, delta);
    }

    void onDragEnd(const DragEndEvent& e) override {
        if (!dragging || e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        dragging = false;
        if (onDragFinishFn)
            onDragFinishFn(adjustInfluence);
    }

    void draw(const DrawArgs& args) override {
        const CvKnobVisualState state = stateFn ? stateFn() : CvKnobVisualState{};
        const AccentSpec& accent = accentFn ? accentFn() : kAccentColors[4];
        drawCvKnob(args.vg, geom, state, rack::settings::preferDarkPanels, accent);
    }
};

} // namespace sc::ui
