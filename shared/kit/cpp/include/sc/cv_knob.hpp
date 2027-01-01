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

// A display preference per module. Keep this out of the audio path.
struct CvVoiceDisplay {
    static void configure(rack::engine::Module& module, int id) {
        auto* q = module.configSwitch(id, 0.f, 1.f, 0.f, "CV ring display",
                                      {"Channel 1", "All channels"});
        q->randomizeEnabled = false;
    }

    template <typename Module>
    static void appendMenu(rack::ui::Menu* menu, Module* module, int paramId) {
        if (!module)
            return;
        const auto id = module->id;
        menu->addChild(rack::createCheckMenuItem("Show all CV channels on rings", "",
            [id, paramId] {
                auto* m = sc::findModule<Module>(id);
                return m && m->params[paramId].getValue() > .5f;
            },
            [id, paramId] {
                auto* m = sc::findModule<Module>(id);
                if (!m)
                    return;
                auto* action = new rack::history::ParamChange;
                action->name = "change CV ring display";
                action->moduleId = id;
                action->paramId = paramId;
                action->oldValue = m->params[paramId].getValue();
                action->newValue = action->oldValue > .5f ? 0.f : 1.f;
                APP->engine->setParamValue(m, paramId, action->newValue);
                APP->history->push(action);
            }));
    }
};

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
    float signedInfluence = 0.f;    // Saved depth, independent of span clipping and live CV
    bool wrapsSpan = false; // Draw two segments across a cyclic endpoint.
};

struct CvKnobGeometry {
    float size = 30.f;
    float ringRadius = 13.f;
    float knobRadius = 9.f;
    float trackWidth = 1.7f;
    float arcWidth = 2.8f;
    float dotRadius = 2.7f;
    float glowRadius = 6.5f;
    float startAngle = kFullRotation * kCvSweepStartFrac;
    float sweep = kFullRotation * kCvSweepRangeFrac;
    float hitRadius = 0.f;

    float angle(float value) const {
        return startAngle + sweep * rack::math::clamp(value, 0.f, 1.f);
    }
};

// Native dimensions in Rack pixels. The viewport applies zoom once.
inline constexpr CvKnobGeometry encoderGeometry(int size) {
    switch (size) {
    case 36: return {36,15,11,2,2.8f,2,5,kFullRotation*kCvSweepStartFrac,kFullRotation*kCvSweepRangeFrac,11};
    case 42: return {42,18,14,2,3,2,5,kFullRotation*kCvSweepStartFrac,kFullRotation*kCvSweepRangeFrac,14};
    case 54: return {54,24,20,2,3,2,5,kFullRotation*kCvSweepStartFrac,kFullRotation*kCvSweepRangeFrac,20};
    case 78: return {78,36,31,2,3,2,5,kFullRotation*kCvSweepStartFrac,kFullRotation*kCvSweepRangeFrac,31};
    default: return {};
    }
}

// Use the caller's sweep for both marks. The live CV overlay draws last.
inline void drawEncoder(NVGcontext* vg, float center, float radius, float trackRadius, float phase,
                        bool active = true, bool showBase = true) {
    nvgSave(vg);
    nvgTranslate(vg, center, center);
    const auto disc = [&](float r, NVGcolor top, NVGcolor bottom) {
        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, r);
        nvgFillPaint(vg, nvgLinearGradient(vg, -.55f * r, -.83f * r, .55f * r, .83f * r, top, bottom));
        nvgFill(vg);
    };

    // Fixed studio light on the anodized skirt, cut bevel and graphite face.
    disc(radius, rgbHex(0x282a2d), rgbHex(0x070709));
    disc(radius - std::min(.11f * radius, 1.6f), active ? rgbHex(0xc3c5c8) : gray(85), rgbHex(0x252629));
    disc(radius - std::min(.18f * radius, 2.6f), rgbHex(0x484b50), rgbHex(0x1e2024));

    nvgRotate(vg, phase);
    const NVGcolor porcelain = rgbHex(0xfafaf8);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, .34f * radius, -std::min(.08f * radius, 1.f), .48f * radius, std::min(.16f * radius, 2.f), .04f * radius);
    nvgFillColor(vg, active && showBase ? porcelain : gray(145));
    nvgFill(vg);
    if (active && showBase) {
        nvgBeginPath(vg);
        nvgCircle(vg, trackRadius, 0.f, std::min(.115f * radius, 1.75f));
        nvgStrokeWidth(vg, std::min(.14f * radius, 1.4f));
        nvgStrokeColor(vg, gray(18));
        nvgStroke(vg);
        nvgFillColor(vg, porcelain);
        nvgFill(vg);
    }
    nvgRestore(vg);
}

// Shared Signal Cult CV knob NanoVG renderer (styleguide/LEGENDE.md).
inline void drawCvKnob(NVGcontext* vg, const CvKnobGeometry& geom, const CvKnobVisualState& state,
                       bool dark, const AccentSpec& accent) {
    const float center = geom.size * .5f;
    const auto arc = [&](float low, float high, float width, NVGcolor ink) {
        nvgBeginPath(vg);
        nvgArc(vg, center, center, geom.ringRadius, geom.angle(low), geom.angle(high), NVG_CW);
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
    if (state.active && state.modulated && state.cvConnected && (state.wrapsSpan || state.spanLow != state.spanHigh)) {
        const NVGcolor rangeInk =
            state.hasAccent ? nvgLerpRGBA(accentColor(accent, dark), gray(0), .18f) : ringInk;
        if (state.wrapsSpan) {
            if (state.spanHigh > 0.f) arc(0.f, state.spanHigh, geom.arcWidth, rangeInk);
            if (state.spanLow < 1.f) arc(state.spanLow, 1.f, geom.arcWidth, rangeInk);
        }
        else {
            arc(std::min(state.spanLow, state.spanHigh), std::max(state.spanLow, state.spanHigh),
                geom.arcWidth, rangeInk);
        }
    }

    const float phase = geom.angle(state.baseNorm);
    drawEncoder(vg, center, geom.knobRadius, geom.ringRadius, phase, state.active, state.modulated);

    // Live dot(s) with radial glow when CV is connected
    auto drawDot = [&](float valueNorm, float radialOffset) {
        const float live = geom.angle(valueNorm);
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
            // One shared outline and fill for the secondary channels. Draw
            // the main marker last so it stays visible at shared values.
            if (state.polyVoices > 1) {
                nvgBeginPath(vg);
                for (int v = 1; v < state.polyVoices; ++v) {
                    const float angle = geom.angle(state.polyLiveNorms[v]);
                    nvgCircle(vg, center + geom.ringRadius * std::cos(angle),
                              center + geom.ringRadius * std::sin(angle), 1.15f);
                }
                nvgStrokeWidth(vg, 1.4f);
                nvgStrokeColor(vg, gray(38));
                nvgStroke(vg);
                nvgFillColor(vg, gray(255));
                nvgFill(vg);
            }
            drawDot(state.polyLiveNorms[0], 0.f);
        } else {
            drawDot(state.liveNorm, 0.f);
        }
    }

    // Put the sign in the open part of the sweep, clear of the cap and
    // both endpoints. A sorted or clipped range cannot tell us its sign.
    if (state.active && state.modulated && !state.locked && state.signedInfluence != 0.f) {
        const float y = center + .5f * (geom.knobRadius + center);
        const float half = std::min(3.f, (center - geom.knobRadius) * .36f);
        nvgBeginPath(vg);
        nvgMoveTo(vg, center - half, y);
        nvgLineTo(vg, center + half, y);
        if (state.signedInfluence > 0.f) {
            nvgMoveTo(vg, center, y - half);
            nvgLineTo(vg, center, y + half);
        }
        nvgLineCap(vg, NVG_BUTT);
        nvgStrokeWidth(vg, 1.35f);
        nvgStrokeColor(vg, panelGray(45, 224, dark));
        nvgStroke(vg);
    }

    // Locked controls show an accent ring and padlock.
    if (state.locked) {
        const auto ink = accentColor(accent, dark);
        // Keep the shackle legible independently of the theme and accent.
        const auto icon = gray(16);
        nvgSave(vg);
        nvgScale(vg, geom.size / 30.f, geom.size / 30.f);
        nvgBeginPath(vg);
        nvgCircle(vg, 15.f, 15.f, 12.5f);
        nvgStrokeColor(vg, ink);
        nvgStrokeWidth(vg, 3.2f);
        nvgStroke(vg);

        nvgSave(vg);
        nvgTranslate(vg, 22.f, 8.f);
        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, 7.4f);
        nvgFillColor(vg, gray(255));
        nvgFill(vg);
        nvgStrokeColor(vg, icon);
        nvgStrokeWidth(vg, 1.f);
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, -2.5f, -5.f, 5.f, 7.f, 2.5f);
        nvgStrokeColor(vg, icon);
        nvgStrokeWidth(vg, 2.f);
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, -4.f, -1.f, 8.f, 6.f, 1.f);
        nvgFillColor(vg, icon);
        nvgFill(vg);
        nvgRestore(vg);
        nvgRestore(vg);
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

    // A gesture clears modulation without changing the module's startup defaults.
    void onDoubleClick(const DoubleClickEvent& e) override {
        auto* q = getParamQuantity();
        if (!q || !q->resetEnabled)
            return;
        e.consume(this);
        const float before = q->getValue();
        if (before == 0.f)
            return;
        q->setImmediateValue(0.f);
        auto* change = new rack::history::ParamChange;
        change->name = "clear CV Influence";
        change->moduleId = module->id;
        change->paramId = paramId;
        change->oldValue = before;
        change->newValue = q->getValue();
        APP->history->push(change);
    }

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
        auto state = stateFn ? stateFn() : CvKnobVisualState{};
        if (auto* depth = getParamQuantity())
            state.signedInfluence = depth->getValue();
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

// A snapped quantity rounds each write. Accumulate sub-step motion locally
// so ordinary mouse events still advance a short list of choices. Rack's
// Knob base owns drag start/end, cursor locking, mapping and undo history.
struct SteppedBaseCenterKnob : BaseCenterKnob {
    float position = 0.f;

    SteppedBaseCenterKnob() {
        smooth = false;
        snap = true;
    }

    void onDragStart(const DragStartEvent& e) override {
        BaseCenterKnob::onDragStart(e);
        if (auto* q = getParamQuantity())
            position = q->getValue();
    }

    void onDragMove(const DragMoveEvent& e) override {
        auto* q = getParamQuantity();
        if (!q || e.button != GLFW_MOUSE_BUTTON_LEFT || !e.mouseDelta.y)
            return;
        const float fine = (APP->window->getMods() & GLFW_MOD_SHIFT) ? .1f : 1.f;
        const float range = q->getMaxValue() - q->getMinValue();
        const float delta = -e.mouseDelta.y * rack::settings::knobLinearSensitivity * range * speed * fine;
        position = rack::math::clamp(position + delta, q->getMinValue(), q->getMaxValue());
        q->setValue(std::round(position));
    }
};

// Logarithmic travel for physical parameters. Preserve host values, automation
// and CV amounts in their original units. A 1-unit offset keeps zero reachable.
struct LogBaseCenterKnob : BaseCenterKnob {
    float position = 0;
    static float travel(float linear, float lo, float hi) {
        const float a = lo > 0 ? lo : 1.f;
        return std::log1p(linear * (hi-lo) / a) / std::log1p((hi-lo) / a);
    }
    void onDragStart(const DragStartEvent& e) override {
        BaseCenterKnob::onDragStart(e);
        if (auto* q = getParamQuantity())
            position = travel(q->getScaledValue(), q->getMinValue(), q->getMaxValue());
    }
    void onDragMove(const DragMoveEvent& e) override {
        auto* q = getParamQuantity();
        if (!q || e.button != GLFW_MOUSE_BUTTON_LEFT || !e.mouseDelta.y) return;
        const float fine = (APP->window->getMods() & GLFW_MOD_SHIFT) ? .1f : 1.f;
        position = rack::math::clamp(position - e.mouseDelta.y *
            rack::settings::knobLinearSensitivity * speed * fine, 0.f, 1.f);
        const float lo = q->getMinValue(), a = lo > 0 ? lo : 1.f;
        q->setValue(lo + a * std::expm1(position * std::log1p((q->getMaxValue()-lo)/a)));
    }
};

struct CvKnobPairHandle {
    InfluenceRingKnob* ring = nullptr;
    BaseCenterKnob* center = nullptr;
    InfluenceRingKnob* attribute = nullptr;
};

template <class Ring = InfluenceRingKnob, class Center = BaseCenterKnob>
inline CvKnobPairHandle addCvKnobPair(rack::app::ModuleWidget& panel, rack::math::Vec centerPos,
                                      rack::engine::Module* module, int baseParamId, int influenceParamId,
                                      std::function<CvKnobVisualState()> stateFn,
                                      std::function<const AccentSpec&()> accentFn,
                                      const CvKnobGeometry& geom = {},
                                      std::function<void(rack::ui::Menu*)> extraMenuFn = nullptr) {
    auto* ring = rack::createParamCentered<Ring>(centerPos, module, influenceParamId);
    ring->geom = geom;
    ring->box.size = rack::math::Vec(geom.size, geom.size);
    ring->box.pos = centerPos.minus(ring->box.size.div(2.f));
    ring->stateFn = std::move(stateFn);
    ring->accentFn = std::move(accentFn);
    ring->contextMenuFn = extraMenuFn;
    panel.addParam(ring);

    const float innerDiameter = (geom.hitRadius > 0.f ? geom.hitRadius : geom.knobRadius + 1.f) * 2.f;
    auto* center = rack::createParamCentered<Center>(centerPos, module, baseParamId);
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
        if (!rack::settings::tooltips || !tooltipTextFn || tooltip)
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
            const float split = geom.hitRadius > 0.f ? geom.hitRadius : geom.knobRadius + 1.f;
            adjustInfluence = e.pos.minus(rack::math::Vec(c, c)).norm() > split;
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
