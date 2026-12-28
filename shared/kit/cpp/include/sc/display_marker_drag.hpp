#pragma once
#include <rack.hpp>
#include <functional>

namespace sc::ui {
// Transparent hit area over a moving display marker. Rack owns undo,
// numeric entry, mapping, reset and tooltip behavior.
struct DisplayMarkerDrag : rack::app::Knob {
    std::function<float()> pixelsPerUnit;
    DisplayMarkerDrag() {
        horizontal = forceLinear = true;
        smooth = false;
    }
    void onDragMove(const DragMoveEvent& e) override {
        auto* q = getParamQuantity();
        if (!q || !pixelsPerUnit || e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        float scale = pixelsPerUnit() * getAbsoluteZoom();
        if (!std::isfinite(scale) || std::abs(scale) < .001f)
            return;
        float fine = (APP->window->getMods() & GLFW_MOD_SHIFT) ? .1f : 1.f;
        q->setValue(q->getValue() + fine * e.mouseDelta.x / scale);
    }
};
} // namespace sc::ui
