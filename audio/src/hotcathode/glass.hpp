#pragma once
#include <rack.hpp>
#include <cstdio>

namespace hot {
// 45 x 16 mm envelope. Two phosphor plates at 17 mm pitch, eleven active leads.
struct Glass {
    NVGcontext* vg;
    static NVGcolor color(unsigned rgb, int a = 255) {
        return nvgRGBA(rgb >> 16, (rgb >> 8) & 255, rgb & 255, a);
    }
    void rect(float x, float y, float w, float h, float r, NVGcolor c) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, r);
        nvgFillColor(vg, c);
        nvgFill(vg);
    }
    void fade(float x, float y, float w, float h, float r, NVGcolor a, NVGcolor b) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, r);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h, a, b));
        nvgFill(vg);
    }
    void line(float x, float y, float u, float v, NVGcolor c, float w = .7f) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, x, y);
        nvgLineTo(vg, u, v);
        nvgStrokeWidth(vg, w);
        nvgStrokeColor(vg, c);
        nvgStroke(vg);
    }
    void text(float x, float y, float size, const char* str, NVGcolor c) {
        nvgFontSize(vg, size);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, c);
        nvgText(vg, x, y, str, nullptr);
    }
    bool font() {
        auto face = APP->window->loadFont(rack::asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if (!face)
            return false;
        nvgFontFaceId(vg, face->handle);
        return true;
    }
    void oval(float x, float y, float w, float h, NVGcolor c) {
        nvgBeginPath(vg);
        nvgEllipse(vg, x, y, w, h);
        nvgFillColor(vg, c);
        nvgFill(vg);
    }
    void metal(float x, float y, float w, float h, float radius, NVGcolor a, NVGcolor b) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, radius);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + w, y, a, b));
        nvgFill(vg);
    }
    void bulb(int type) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, 120, 10);
        nvgBezierTo(vg, 119, 17, 91, 13, 91, 43);
        if (type==6) {
            nvgBezierTo(vg, 93, 79, 76, 62, 82, 123);
            nvgQuadTo(vg, 83, 142, 103, 148);
            nvgLineTo(vg, 143, 148);
            nvgBezierTo(vg, 183, 132, 154, 82, 155, 43);
            nvgBezierTo(vg, 155, 13, 127, 17, 126, 10);
            nvgClosePath(vg);
            return;
        }
        nvgLineTo(vg, 91, 123);
        nvgBezierTo(vg, 91, 154, 104, 141, 103, 158);
        nvgLineTo(vg, 143, 158);
        nvgBezierTo(vg, 142, 141, 155, 154, 155, 123);
        nvgLineTo(vg, 155, 43);
        nvgBezierTo(vg, 155, 13, 127, 17, 126, 10);
        nvgBezierTo(vg, 126, 4, 120, 4, 120, 10);
        nvgClosePath(vg);
    }
    void classic(int type) {
        fade(3, 3, 240, 181, 5, color(0x1b1b1d), color(0x0b0b0c));
        for (int i = 0; i < 80; ++i)
            line(5, 6 + i * 2.2f, 241, 6 + i * 2.2f, color(0xddd4c6, 5 + i * 7 % 6), .4f);
        if (font()) {
            nvgTextLetterSpacing(vg, 1.8f);
            const char* names[] = {"","ECC83","EL84","6V6GT","EL34","KT88","300B"};
            text(43, 91, 11, names[type], color(0xe4e0db));
            const char* family[] = {"","12AX7","6BQ5","BEAM","6CA7","BEAM","DHT"};
            text(203, 91, 11, family[type], color(0xe4e0db));
            nvgTextLetterSpacing(vg, 0);
        }
        nvgSave(vg);
        const float width[]={1,1,.71f,.96f,.91f,1.33f,1.23f};
        nvgTranslate(vg,123,0);
        nvgScale(vg,width[type],1);
        nvgTranslate(vg,-123,0);
        bulb(type);
        nvgFillPaint(vg, nvgLinearGradient(vg, 0, 15, 0, 154, color(0x343233), color(0x100f10)));
        nvgFill(vg);
        nvgStrokeColor(vg, color(0xc0beba));
        nvgStrokeWidth(vg, .9f);
        nvgStroke(vg);
        // Silver getter deposit under the dome.
        nvgBeginPath(vg);
        nvgMoveTo(vg, 92, 45);
        nvgBezierTo(vg, 91, 6, 155, 6, 154, 45);
        nvgBezierTo(vg, 139, 43, 107, 46, 92, 45);
        nvgFillPaint(vg, nvgLinearGradient(vg, 0, 15, 0, 44, color(0x706f70), color(0x09090a)));
        nvgFill(vg);
        nvgSave(vg);
        nvgTranslate(vg, 119, 23);
        nvgScale(vg, 1.65f, .65f);
        nvgBeginPath(vg);
        nvgEllipse(vg, 0, 0, 12, 12);
        nvgFillPaint(vg, nvgRadialGradient(vg, 0, 0, 0, 12, color(0xfffdf4, 225), color(0xeee7d9, 0)));
        nvgFill(vg);
        nvgRestore(vg);
        oval(123, 10, 2.5f, 3.4f, color(0x474541));
        oval(122, 8, 1.3f, .9f, color(0xfffaf2));
        for (int i = -3; i <= 3; ++i) {
            float x = 123 + 7 * i;
            metal(x - 1.1f, 143, 2.2f, 10, .7f, color(0x474038), color(0xe2d5be));
            line(x, 147, x - i*2, 128, color(0xdbbaa0), .9f);
            line(x - i*2, 128, x - i*2, 115, color(0xb69274), .75f);
        }
        if (type>1) {
            float w=type==6?28:22;
            metal(123-w,56,2*w,59,1,color(0x282728),color(0x68676a));
            metal(125-w,56,1.45f*w,59,1,color(0x595856),color(0x272728));
            for (int n=-2;n<=2;n++) {
                float x=123+n*w*.32f;
                line(x,58,x,113,color(0xbab5a8,95),1.2f);
                line(x+1,58,x+1,113,color(0x171719));
                if (type==6 || n%2)
                    for (int y=63;y<110;y+=type==5?8:12)
                        rect(x-2,y,4,3,.6f,color(0x121212));
            }
            for (int side : {-1,1}) {
                float x=123+side*(w+2);
                metal(x-1,39,2,91,0,color(0x63564b),color(0xe0c2a3));
                line(x,128,123+side*12,147,color(0xb69274));
                for (int y : {47,121})
                    line(123+side*12,y,123+side*12,y+9,color(0xe5a25e),1.4f);
            }
        } else for (int side : {-1, 1}) {
            float x = 123 + side*12;
            for (float dx : {-8.f, 0.f, 8.f})
                metal(x + dx - .75f, 45, 1.5f, 80, .3f, color(0x63564b), color(0xe0c2a3));
            metal(x - 9, 62, 18, 45, .6f, color(0x242323), color(0x827d73));
            metal(x - 7, 62, 12, 45, .3f, color(0x6a6863), color(0x383736));
            line(x - 7, 62, x - 7, 107, color(0xbab5a8), .5f);
            line(x + 5, 62, x + 5, 107, color(0x181818), .7f);
            for (int y : {62, 106})
                line(x - 9, y, x + 9, y, color(0xc8b6a1), .6f);
            for (int y : {67, 79, 91}) {
                rect(x - 5, y, 2.2f, 7, .35f, color(0x171719));
                line(x - 2.7f, y, x - 2.7f, y + 7, color(0x999385), .45f);
                rect(x + 6, y, 1.4f, 7, .3f, color(0x282826));
            }
        }
        for (int y : {52, 116}) {
            oval(123, y + 1, 27, 2.1f, color(0xd0c1a8));
            oval(123, y, 27, 2, color(0x988875, 235));
            for (int x : {103, 111, 119, 127, 135, 143})
                oval(x, y, 1.4f, .7f, color(0x31271e));
        }
        // Edge reflections and ceramic socket.
        for (int side : {-1, 1}) {
            float x = 123 + side * 29;
            metal(x - 2, 37, 4, 96, 2, color(0xffffff, 8), color(0xfff5e8, 112));
            line(x - side * 4, 47, x - side * 4, 126, color(0xffedd4, 55), .6f);
            nvgBeginPath(vg);
            nvgMoveTo(vg, x, 130);
            nvgQuadTo(vg, x, 139, x - side * 7, 145);
            nvgStrokeWidth(vg, 1.1f);
            nvgStrokeColor(vg, color(0xfff8ea, 105));
            nvgStroke(vg);
        }
        nvgBeginPath(vg);
        nvgMoveTo(vg, 95, 49);
        nvgBezierTo(vg, 94, 31, 99, 23, 113, 19);
        nvgBezierTo(vg, 102, 26, 98, 36, 98, 49);
        nvgFillPaint(vg, nvgLinearGradient(vg, 0, 24, 0, 49, color(0xffffff, 179), color(0xffffff, 0)));
        nvgFill(vg);
        line(150, 42, 150, 122, color(0xfef5eb, 60), .6f);
        // The Noval pins enter a recessed ceramic socket. The mounting
        // flange hides both the contacts and the underside of the base.
        oval(123, 173, 47, 5, color(0, 170));
        oval(123, 168, 42, 4, color(0x474648));
        fade(81, 168, 84, 5, 2, color(0x484747), color(0x1b1b1c));
        for (int x : {88, 158}) {
            oval(x, 168, 3, 1.5f, color(0x100f10));
            oval(x, 167.6f, 2.3f, 1, color(0x93908a));
            line(x - 1.6f, 167.5f, x + 1.6f, 167.5f, color(0x282728), .55f);
        }
        oval(123, 168, 34, 3, color(0x0b0b0d));
        oval(123, 167, 30, 2.8f, color(0x857867));
        metal(93, 154, 60, 13, 1, color(0x716356), color(0xdacdb6));
        metal(93, 154, 23, 13, 1, color(0x7d7061), color(0xece2d2));
        metal(116, 154, 37, 13, 1, color(0xece2d2), color(0x75695c));
        fade(93, 156, 60, 10, 1, color(0x170e09, 99), color(0x322c27, 0));
        oval(123, 154, 31, 4.2f, color(0xe9dfca));
        oval(123, 153.7f, 27, 3.1f, color(0x6a5a4b));
        oval(123, 153, 25, 2.6f, color(0x231e19));
        oval(123, 152.2f, 22, 2.2f, color(0x67625a));
        oval(123, 151.7f, 21, 1.7f, color(0x212020));
        line(103, 158, 142, 158, color(0xfff8ec, 100), .5f);
        if (type>=3) {
            metal(88,137,70,26,3,color(0x131314),color(0x464044));
            metal(89,137,25,26,2,color(0x151415),color(0x454246));
            line(89,138,157,138,color(0x858280));
            if (type==5 || type==6)
                metal(88,156,70,6,1,color(0x646363),color(0xddd4c6));
        }
        nvgRestore(vg);
    }
    void heater(int type) {
        const float width[]={1,1,.71f,.96f,.91f,1.33f,1.23f};
        nvgSave(vg);
        nvgTranslate(vg,123,0);
        nvgScale(vg,width[type],1);
        nvgTranslate(vg,-123,0);
        for (int x : {111, 135})
            for (int y : {type==1?60:54, type==1?109:118}) {
                nvgBeginPath(vg);
                nvgRect(vg, x - 13, y - 13, 26, 26);
                nvgFillPaint(vg, nvgRadialGradient(vg, x, y, 1, 13, color(0xff7817, 165), color(0xff4b00, 0)));
                nvgFill(vg);
                rect(x - 1, y - 1.6f, 2, 3, .7f, color(0xffac41));
                line(x - 2, y, x + 2, y, color(0xfff6bd), 1.1f);
            }
        nvgRestore(vg);
    }
    void body(int type) {
        if (type)
            classic(type);
        else
            flat();
        for (float y : {190.f, 247.f})
            line(14, y, 232, y, color(0x808886, 75));
        line(123, 200, 123, 238, color(0x808886, 75));
    }
    void flat() {
        for (int n : {0, 1, 3, 6, 7, 8, 9, 10, 13, 15, 16}) {
            float x = 123 + (n - 8) * 9.6f;
            fade(x - 1.45f, 105, 2.9f, 40, .65f, color(0x484c50), color(0xada99c));
            line(x - .8f, 121, x - .8f, 144, color(0xffffff, 155), .55f);
            line(x + .9f, 121, x + .9f, 144, color(0x161716, 160), .6f);
        }
        rect(10, 43, 226, 79, 6, color(0, 170));
        fade(13, 37, 220, 79, 4, color(0x9b9e99), color(0x40484b));
        rect(14, 38, 218, 76, 3, color(0x11151a));
        fade(16, 40, 214, 71, 3, color(0x343b3c), color(0x0b1014));
        rect(19, 43, 208, 65, 2, color(0x0b1014));
        for (int x : {31, 215}) {
            rect(x - 7, 50, 14, 53, 4, color(0x272d2d));
            for (int y : {57, 96}) {
                rect(x - 3, y - 3, 6, 6, 3, color(0x666861));
                rect(x - 2, y - 2, 4, 4, 2, color(0x12171a));
            }
        }
        for (int x : {81, 165}) {
            for (int n = -4; n <= 4; n++) {
                line(x + n * 4, 51, x + n * 4, 102, color(0x68665c), 1);
                line(x + n * 4, 102, x + n * 5, 108, color(0x70695e), 1);
            }
            fade(x - 24, 53, 48, 47, 2, color(0x99978c), color(0x41494b));
            rect(x - 22, 55, 44, 43, 1, color(0x111617));
            rect(x - 19, 58, 38, 37, 0, color(0x455b52));
        }
        for (int y : {61, 87}) {
            rect(108, y, 30, 4, 1, color(0x737572));
            rect(112, y - 1, 22, 6, 1, color(0x222729));
        }
        fade(119, 56, 8, 42, 1, color(0xaaa79c), color(0x474848));
        rect(116, 73, 14, 7, 1, color(0x8c8981));
        rect(120, 74, 6, 5, 1, color(0x393e3d));
        if (font()) {
            text(123, 19, 10, "6P1   /   TWIN TRIODE", color(0xc3cbc2));
            text(123, 173, 8, "DIRECTLY HEATED     /     0.7 V", color(0x9ca99e));
        }
    }

    void light(float left, float right, float supply, float bias, float load, int type) {
        bool ecc=type!=0;
        if (!font())
            return;
        auto ink = sc::surfacePalette(true).panelInk;
        auto accent = sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
        char str[32];
        for (int i = 0; i < 2; ++i) {
            float x = i ? 165 : 81, u = i ? right : left;
            if (!ecc) {
                float power = std::clamp(1 - std::exp(-.066f * u), 0.f, 1.f);
                nvgBeginPath(vg);
                nvgRect(vg, x - 53, 25, 106, 103);
                nvgFillPaint(vg, nvgRadialGradient(vg, x, 76, 8, 52, color(0x14ffd6, int(136 * power)),
                                                   color(0x00cbdc, 0)));
                nvgFill(vg);
                fade(x - 19, 58, 38, 37, 1, color(0x47fce2, int(255 * power)), color(0x05bcb8, int(255 * power)));
                for (int n = -9; n <= 9; n++) {
                    line(x + n * 2, 56, x + n * 2, 97, color(0x041c1c, 125), .48f);
                    line(x - 21, 76 + n * 2, x + 21, 76 + n * 2, color(0x041c1c, 120), .45f);
                }
                for (int n : {-1, 1})
                    line(x + n * 13, 55, x + n * 13, 99, color(0xa6c6ba, 115), .8f);
            }
            float mid = i ? 180 : 66;
            text(mid, 203, 9, i ? "ANODE B" : "ANODE A", ink);
            std::snprintf(str, sizeof(str), ecc ? "%.2f mA" : "%.1f uA", ecc ? u * .001f : u);
            text(mid, 219, 16, str, accent);
            for (int n = 0; n < 21; ++n)
                rect(mid - 41 + n * 4, 232, 2.7f, 5, 0, n < u * (type>1 ? .000105f : ecc ? .0105f : .525f) ? accent : color(0x343b3a));
        }
        if (ecc) {
            heater(type);
        } else {
            for (int y : {72, 79})
                line(29, y, 217, y, color(0xf3edc5, 115), .45f);
            fade(15, 39, 216, 28, 3, color(0xc4e4ff, 41), color(0xffffff, 0));
            line(22, 40, 220, 40, color(0xfafdf9, 125));
            line(21, 109, 225, 109, color(0xffffff, 42));
        }
        const char* names[] = {"SUPPLY", "BIAS", "LOAD"};
        for (int i = 0; i < 3; i++) {
            float x = 46 + 77 * i;
            text(x, 262, 9, names[i], ink);
            if (i == 2)
                std::snprintf(str, sizeof(str), type>1 ? "%.2f k" : "%.0f k", load);
            else
                std::snprintf(str, sizeof(str), i ? "%.2f V" : "%.1f V", i ? bias : supply);
            text(x, 281, 13, str, ink);
        }
    }
};
} // namespace hot
