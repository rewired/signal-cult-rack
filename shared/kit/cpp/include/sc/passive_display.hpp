#pragma once
#include "controls.hpp"
#include <functional>

namespace sc::ui {

// Non-interactive instrument display. The owner supplies data and plotting only.
struct PassiveDisplay : rack::widget::TransparentWidget {
    std::function<void(NVGcontext*, rack::math::Vec)> plot;
    // Optional self-lit pass. Keep the opaque instrument body in plot.
    std::function<void(NVGcontext*, rack::math::Vec)> emission;
    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer == 1 && emission) {
            nvgSave(args.vg);
            nvgIntersectScissor(args.vg, 1, 1, box.size.x - 2, box.size.y - 2);
            emission(args.vg, box.size);
            nvgRestore(args.vg);
        }
        TransparentWidget::drawLayer(args, layer);
    }
    void draw(const DrawArgs& args) override {
        auto vg = args.vg;
        drawDisplayGlass(vg, 0, 0, box.size.x, box.size.y);
        if (!plot)
            return;
        nvgSave(vg);
        nvgIntersectScissor(vg, 1, 1, box.size.x - 2, box.size.y - 2);
        plot(vg, box.size);
        nvgRestore(vg);
    }
};
} // namespace sc::ui
