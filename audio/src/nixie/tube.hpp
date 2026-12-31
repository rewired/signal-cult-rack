#pragma once
#include "geometry.hpp"
#include <array>
#include <cstring>

namespace nixie {
// Coordinates match the 192 x 288 cathode artwork. Index 10 is the left point.
struct Tube {
    std::shared_ptr<rack::window::Svg> artwork;
    float bands[10][zones]{};
    bool invertedFive = false;
    std::array<NSVGpath*, 11> paths{};

    explicit Tube(rack::Plugin* plugin)
        : artwork(rack::window::Svg::load(rack::asset::plugin(plugin, "res/Nixie-cathodes.svg"))) {
        if (!artwork || !artwork->handle)
            return;
        for (auto* s = artwork->handle->shapes; s; s = s->next) {
            if (s->id[0] == 'd' && s->id[1] >= '0' && s->id[1] <= '9')
                paths[s->id[1] - '0'] = s->paths;
            else if (!std::strcmp(s->id, "dot"))
                paths[10] = s->paths;
        }
    }

    static NVGcolor rgb(int c, float alpha = 1.f) {
        auto color = nvgRGB(c >> 16, (c >> 8) & 255, c & 255);
        color.a = rack::math::clamp(alpha, 0.f, 1.f);
        return color;
    }
    static void stroke(NVGcontext* vg, float width, int color, float alpha = 1.f) {
        nvgStrokeWidth(vg, width);
        nvgStrokeColor(vg, rgb(color, alpha));
        nvgStroke(vg);
    }
    void trace(NVGcontext* vg, int d, float dy = 0.f) const {
        nvgBeginPath(vg);
        nvgSave(vg);
        nvgTranslate(vg, 0, dy);
        if (d == 5 && invertedFive) {
            nvgTranslate(vg, 192, 288);
            nvgScale(vg, -1, -1);
            d = 2;
        }
        for (auto* p = paths[d]; p; p = p->next) {
            nvgMoveTo(vg, p->pts[0], p->pts[1]);
            for (int j = 1; j + 2 < p->npts; j += 3) {
                auto* a = p->pts + 2 * j;
                nvgBezierTo(vg, a[0], a[1], a[2], a[3], a[4], a[5]);
            }
            if (p->closed)
                nvgClosePath(vg);
        }
        nvgRestore(vg);
    }
    void luminousTrace(NVGcontext* vg, int d, float threshold) const {
        if (d == 10) {
            trace(vg, d);
            return;
        }
        const auto& wire = geometry[d == 5 && invertedFive ? 10 : d].wire;
        auto& row = bands[d];
        auto edge = [&](int i) {
            float t = (threshold - row[i - 1]) / (row[i] - row[i - 1]);
            return (i - .5f + t) * (intervals / zones);
        };
        auto at = [&](float t) {
            int i = std::clamp(int(t), 0, intervals - 1);
            auto a = wire[i], b = wire[i + 1];
            return Site{a.x + (t - i) * (b.x - a.x), a.y + (t - i) * (b.y - a.y)};
        };
        // Interpolate contour crossings instead of snapping to zone edges.
        nvgBeginPath(vg);
        for (int i = 0; i < zones;) {
            if (row[i] < threshold) {
                ++i;
                continue;
            }
            float lo = i == 0 ? 0 : edge(i);
            while (i < zones && row[i] >= threshold)
                ++i;
            float hi = i == zones ? intervals : edge(i);
            auto a = at(lo), b = at(hi);
            nvgMoveTo(vg, a.x, a.y);
            for (int j = int(lo) + 1; j < hi; ++j)
                nvgLineTo(vg, wire[j].x, wire[j].y);
            nvgLineTo(vg, b.x, b.y);
        }
    }
    // Draw each shared edge just once, with clipped corners on the anode.
    static void mesh(NVGcontext* vg, float opacity, float ambient) {
        if (opacity < .005f)
            return;
        nvgBeginPath(vg);
        constexpr float r = 5.f, h = 4.330127f;
        for (int i = 0; i < 21; ++i) {
            float x = 20 + i * 1.5f * r;
            float inset = std::max(0.f, 40.f - std::min(x, 192.f - x));
            for (float y = 31 + (i % 2) * h; y < 258; y += 2 * h) {
                if (y < 30 + inset || y > 258 - inset)
                    continue;
                nvgMoveTo(vg, x - r * .5f, y - h);
                nvgLineTo(vg, x + r * .5f, y - h);
                nvgLineTo(vg, x + r, y);
                nvgLineTo(vg, x + r * .5f, y + h);
            }
        }
        stroke(vg, 1.05f, 0x100b09, opacity * .75f);
        stroke(vg, .52f, 0xb9a894, ambient * opacity * .56f);
    }
    static void plate(NVGcontext* vg, float inset, float radius, int top, int bottom) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, inset, inset, 192 - 2 * inset, 288 - 2 * inset, radius);
        nvgFillPaint(vg, nvgLinearGradient(vg, 40, 0, 130, 288, rgb(top), rgb(bottom)));
        nvgFill(vg);
    }
    void body(NVGcontext* vg, float ambient) const {
        nvgLineCap(vg, NVG_ROUND);
        nvgLineJoin(vg, NVG_ROUND);
        plate(vg, 2, 61, 0x090909, 0x59544e);
        plate(vg, 4, 60, 0x76736b, 0x191716);
        plate(vg, 6, 59, 0x211d1a, 0x090909);
        plate(vg, 10, 52, 0x504438, 0x1e1b18);
        plate(vg, 13, 49, 0x151312, 0x30251e);
        for (float y : {24.f, 264.f}) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, 46, y - 5, 100, 10, 4);
            nvgFillPaint(vg, nvgLinearGradient(vg, 0, y - 5, 0, y + 5, rgb(0x756b5a), rgb(0x26221f)));
            nvgFill(vg);
            for (float x : {54.f, 138.f}) {
                nvgBeginPath(vg);
                nvgCircle(vg, x, y, 4);
                nvgFillPaint(vg, nvgRadialGradient(vg, x - 1, y - 1, 0, 5, rgb(0xc0ad8e), rgb(0x312c26)));
                nvgFill(vg);
                stroke(vg, 1, 0x0e0c0b);
            }
        }
        for (int d : stack) {
            trace(vg, d, 1);
            stroke(vg, 3.6f, 0x070606, .82f);
            trace(vg, d);
            stroke(vg, 2.35f, 0x564f45);
            trace(vg, d, -.7f);
            stroke(vg, .64f, 0xc4b49e, .82f);
        }
        nvgBeginPath(vg);
        nvgRect(vg, 0, 0, 192, 288);
        nvgFillColor(vg, rgb(0x030304, 1 - ambient));
        nvgFill(vg);
    }
    // Reflections sit in front of the anode. Leave the digit aperture clear.
    static void glass(NVGcontext* vg, float ambient) {
        if (ambient <= 0.f)
            return;
        constexpr int sky = 0xe7f4ff;
        auto fade = [&](float x, float y, float radius, float strength) {
            return nvgRadialGradient(vg, x, y, 0, radius, rgb(sky, strength * ambient), rgb(sky, 0));
        };
        // A broad soft source wraps around the upper left shoulder.
        nvgBeginPath(vg);
        nvgMoveTo(vg, 11, 120);
        nvgBezierTo(vg, 9, 53, 6, 12, 72, 10);
        nvgBezierTo(vg, 104, 9, 129, 10, 146, 16);
        nvgBezierTo(vg, 63, 23, 31, 31, 11, 120);
        nvgFillPaint(vg, fade(33, 32, 92, .17f));
        nvgFill(vg);
        // Narrow, slightly offset return from the second glass surface.
        nvgBeginPath(vg);
        nvgMoveTo(vg, 14, 111);
        nvgBezierTo(vg, 13, 49, 17, 15, 82, 13);
        nvgBezierTo(vg, 24, 20, 18, 50, 14, 111);
        nvgFillPaint(vg, fade(25, 38, 58, .36f));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 12, 145);
        nvgBezierTo(vg, 9, 43, 4, 8, 82, 8);
        nvgStrokeWidth(vg, 1.15f);
        nvgStrokePaint(vg, fade(25, 26, 66, .52f));
        nvgStroke(vg);
        // A weaker bounce on the opposite rim, below the numerals.
        nvgBeginPath(vg);
        nvgMoveTo(vg, 181, 148);
        nvgBezierTo(vg, 182, 232, 187, 278, 114, 278);
        nvgBezierTo(vg, 174, 268, 170, 229, 181, 148);
        nvgFillPaint(vg, fade(173, 235, 77, .16f));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgMoveTo(vg, 184, 187);
        nvgBezierTo(vg, 184, 250, 182, 280, 119, 280);
        nvgStrokeWidth(vg, .9f);
        nvgStrokePaint(vg, fade(168, 264, 52, .34f));
        nvgStroke(vg);
    }
    void light(NVGcontext* vg, const std::array<float, 11>& energy, float grid, float ambient) const {
        nvgLineCap(vg, NVG_ROUND);
        nvgLineJoin(vg, NVG_ROUND);
        bool lit = false;
        for (int d : stack) {
            float e = energy[d];
            if (e < .002f) {
                if (lit) {
                    trace(vg, d);
                    stroke(vg, 1.65f, 0x27140a, .40f);
                    stroke(vg, .56f, 0xe59a57, .33f);
                }
                continue;
            }
            if (d != 10) {
                e = *std::max_element(std::begin(bands[d]), std::end(bands[d]));
                if (e < .002f)
                    continue;
            }
            lit = true;
            float b = std::sqrt(e);
            luminousTrace(vg, d, .24f * e);
            nvgGlobalCompositeOperation(vg, NVG_LIGHTER);
            for (int j = 10; j >= 1; --j)
                stroke(vg, 5.f + j * j * .49f, 0xff3704, .14f * b * (1 - j * .089f));
            nvgGlobalCompositeOperation(vg, NVG_SOURCE_OVER);
            stroke(vg, 5.f + 3 * b, 0xff4104, .61f * b);
            luminousTrace(vg, d, .54f * e);
            stroke(vg, 3.f + 2.6f * b, 0xff740a, b);
            luminousTrace(vg, d, .75f * e);
            stroke(vg, 1.5f + 2.1f * b, 0xffc460, e);
            stroke(vg, 1.15f, 0x963208, .7f * b);
        }
        mesh(vg, grid, ambient);
        glass(vg, ambient);
    }
};
} // namespace nixie
