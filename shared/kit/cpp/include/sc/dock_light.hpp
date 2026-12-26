#pragma once
#include "palette.hpp"
#include <atomic>
namespace sc::ui {
struct DockLight : rack::widget::TransparentWidget {
    const std::atomic<bool>* link = nullptr;
    bool left = false;
    void draw(const DrawArgs& args) override {
        auto vg = args.vg;
        const bool active = link && link->load(std::memory_order_relaxed);
        auto c = active ? sc::displayAccent(sc::productAccent(sc::ProductId::Audio)) : nvgRGB(42, 43, 44);
        if (active) {
            nvgBeginPath(vg);
            nvgRect(vg, left ? 0 : 10, 5, 10, 2);
            nvgFillColor(vg, c);
            nvgFill(vg);
        }
        nvgBeginPath(vg);
        nvgCircle(vg, 10, 6, 5);
        nvgFillColor(vg, nvgRGB(14, 15, 16));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, 10, 6, 3.3f);
        nvgFillColor(vg, c);
        nvgFill(vg);
    }
};

inline void addDockLight(rack::app::ModuleWidget& panel, const std::atomic<bool>* flag, bool left) {
    auto led = new DockLight;
    led->link = flag;
    led->left = left;
    led->box = {{left ? 0.f : panel.box.size.x - 20.f, 353}, {20, 12}};
    panel.addChild(led);
}
} // namespace sc::ui
