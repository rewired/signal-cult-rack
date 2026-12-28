#pragma once
#include "palette.hpp"
#include <functional>
#include <vector>

namespace sc::ui {
// Normalized device coordinates, positive Y up. Brightness is linear in [0,1].
struct TracePoint {
    float x, y, brightness;
};
struct TracePath {
    std::vector<TracePoint> points;
    NVGcolor color{};
    const char* label = nullptr;
    float left = -1, right = 1;
};
struct TrajectoryDisplay : rack::widget::TransparentWidget {
    // Runs only when the screen is drawn. May paint a registered background
    // under the grid and update paths with the same projection.
    std::function<void(NVGcontext*, std::vector<TracePath>&)> prepare;
    std::vector<TracePath> paths;
    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1)
            return;
        auto* vg = args.vg;
        float w = box.size.x, h = box.size.y;
        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0, 0, w, h, 4);
        nvgFillColor(vg, sc::rgbHex(0x0b0e11));
        nvgFill(vg);
        nvgIntersectScissor(vg, 2, 2, w - 4, h - 4);
        if (prepare) {
            nvgSave(vg);
            prepare(vg, paths);
            nvgRestore(vg);
        }
        nvgBeginPath(vg);
        for (int i = 1; i < 8; i++) {
            nvgMoveTo(vg, i * w / 8, 4);
            nvgLineTo(vg, i * w / 8, h - 4);
            if (i % 2 == 0) {
                nvgMoveTo(vg, 4, i * h / 8);
                nvgLineTo(vg, w - 4, i * h / 8);
            }
        }
        nvgStrokeWidth(vg, .6f);
        nvgStrokeColor(vg, sc::rgbHex(0x293238));
        nvgStroke(vg);
        for (size_t n = 0; n < paths.size(); ++n) {
            auto& line = paths[n];
            float left = (line.left + 1) * w * .5f, right = (line.right + 1) * w * .5f;
            nvgSave(vg);
            nvgIntersectScissor(vg, left, 0, right - left, h);
            const auto& p = line.points;
            auto x = [&](size_t i) { return (1 + p[i].x) * w * .5f; };
            auto y = [&](size_t i) { return (1 - p[i].y) * h * .5f; };
            // Bound draw work independently of the source sample rate.
            size_t stride = std::max<size_t>(1, (p.size() + 1199) / 1200);
            for (size_t i = 0; i + 1 < p.size();) {
                size_t end = std::min(p.size() - 1, i + stride * 48);
                nvgBeginPath(vg);
                nvgMoveTo(vg, x(i), y(i));
                for (size_t j = i + stride; j < end; j += stride)
                    nvgLineTo(vg, x(j), y(j));
                nvgLineTo(vg, x(end), y(end));
                auto c = line.color;
                c.a = p[end].brightness;
                nvgStrokeColor(vg, c);
                nvgStrokeWidth(vg, 1.05f);
                nvgStroke(vg);
                i = end;
            }
            if (!p.empty()) {
                nvgBeginPath(vg);
                nvgCircle(vg, x(p.size() - 1), y(p.size() - 1), 2.1f);
                nvgFillColor(vg, nvgRGB(255, 255, 255));
                nvgFill(vg);
            }
            if (line.label && APP->window->uiFont) {
                nvgFontFaceId(vg, APP->window->uiFont->handle);
                nvgFontSize(vg, 9);
                nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
                nvgFillColor(vg, line.color);
                nvgText(vg, left + 7 + (right - left == w ? n * 14 : 0), 10, line.label, nullptr);
            }
            nvgRestore(vg);
        }
        nvgRestore(vg);
    }
};
} // namespace sc::ui
