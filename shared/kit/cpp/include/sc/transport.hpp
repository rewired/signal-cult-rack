#pragma once
#include "pad.hpp"

namespace sc::ui {

struct TransportPad : rack::app::Switch {
    rack::plugin::Plugin *plugin = nullptr;
    PanelIcon offIcon, onIcon;
    std::function<bool()> effective, waiting;
    std::function<NVGcolor()> accent;
    bool record = false;

    TransportPad() { box.size = {63, 56}; }

    void setCompact() { box.size = {31.5f, 28}; }

    bool active() const {
        return effective ? effective() : module && module->params[paramId].getValue() > .5f;
    }

    void face(NVGcontext *vg, bool lit) {
        const auto color = accent ? accent() : displayAccent(productAccent(ProductId::Audio));
        const auto byte = [](float f) { return unsigned(std::round(f * 255)); };
        unsigned rgb = (byte(color.r) << 16) | (byte(color.g) << 8) | byte(color.b);
        nvgSave(vg);
        const bool down = APP->event->getDraggedWidget() == this;
        if (down)
            nvgTranslate(vg, 0, .8f);
        nvgSave(vg);
        nvgScale(vg, box.size.x / 63.f, box.size.y / 56.f);
        auto *art = lit ? PadArt::lit(plugin, rgb) : PadArt::rubber(plugin, rgb, false);
        if (art)
            art->draw(vg);
        nvgRestore(vg);
        auto ink = lit ? gray(0) : surfacePalette().panelInk;
        if (record) {
            nvgBeginPath(vg);
            nvgCircle(vg, box.size.x * .5f, box.size.y * .5f, 6);
            nvgFillColor(vg, lit ? ink : panelAccent(kSignalCultRed));
            nvgFill(vg);
        } else {
            (active() && onIcon.artwork ? onIcon : offIcon).draw(vg, box.size.mult(.5f), 20, ink);
        }
        if (APP->event->getHoveredWidget() == this) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, .5f, .5f, box.size.x - 1, box.size.y - 1, 5 * box.size.y / 56.f);
            nvgStrokeWidth(vg, 1);
            nvgStrokeColor(vg, ink);
            nvgStroke(vg);
        }
        nvgRestore(vg);
    }

    void draw(const DrawArgs &args) override {
        auto *vg = args.vg;
        face(vg, false);
    }
    void drawLayer(const DrawArgs &args, int layer) override {
        if (layer == 1 && active() && !(waiting && waiting()))
            face(args.vg, true);
        rack::app::Switch::drawLayer(args, layer);
    }
};

} // namespace sc::ui
