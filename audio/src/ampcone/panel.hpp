#pragma once
template <bool A> struct Display : widget::TransparentWidget {
    Voice<A>* owner = nullptr;
    void draw(const DrawArgs& args) override {
        sc::ui::drawDisplayGlass(args.vg, 0, 0, box.size.x, box.size.y, 5);
    }
    void drawLayer(const DrawArgs& args, int layer) override {
        if (layer != 1 || !APP->window->uiFont)
            return;
        auto vg = args.vg;
        auto accent =
            sc::displayAccent(owner ? owner->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
        auto ink = nvgRGB(240, 240, 236), dim = nvgRGB(165, 180, 178), grid = nvgRGB(48, 64, 61),
             warm = nvgRGB(244, 175, 103);
        nvgSave(vg);
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        auto text = [&](float x, float y, std::string s, float size, NVGcolor color,
                        int align = NVG_ALIGN_CENTER) {
            nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
            nvgFontSize(vg, size);
            nvgFillColor(vg, color);
            nvgText(vg, x, y, s.c_str(), nullptr);
        };
        auto stroke = [&](NVGcolor color, float width) {
            nvgStrokeColor(vg, color);
            nvgStrokeWidth(vg, width);
            nvgStroke(vg);
        };
        auto line = [&](float x, float y, float a, float b, NVGcolor color, float width = .7f) {
            nvgBeginPath(vg);
            nvgMoveTo(vg, x, y);
            nvgLineTo(vg, a, b);
            stroke(color, width);
        };
        auto* s = owner ? &owner->scope : nullptr;
        const int head = s ? s->head.load() : 0;
        auto sample = [&](int i, bool second) {
            if (!s)
                return 0.f;
            int j = (head + i) % Scope::size;
            return (second ? s->b[j] : s->a[j]).load(std::memory_order_relaxed);
        };
        auto trace = [&](float w, float center, float scale, bool second, NVGcolor color) {
            nvgBeginPath(vg);
            for (int i = 0; i < Scope::size; i++) {
                float x = 10 + w * i / (Scope::size - 1),
                      y = center - std::clamp(sample(i, second) * scale, -1.f, 1.f) * (A ? 31 : 20);
                if (i)
                    nvgLineTo(vg, x, y);
                else
                    nvgMoveTo(vg, x, y);
            }
            stroke(color, second ? 1.6f : 1.2f);
        };
        float first = s ? s->first.load() : (A ? 0 : 82.2f), second = s ? s->second.load() : (A ? 24 : 0),
              third = s ? s->third.load() : 0;
        auto meter = [&](float x, float y, float step, float ratio) {
            for (int i = 0; i < 21; i++)
                line(x + i * step, y, x + i * step, y + 10, i < roundf(21 * ratio) ? accent : grid, 3.2);
        };
        for (float y : {57.f, 157.f})
            line(9, y, box.size.x - 9, y, grid);
        if constexpr (A) {
            line(95, 11, 95, 47, grid);
            text(47, 16, "SOURCE RMS", 9, dim);
            text(142, 16, "SUPPLY", 9, dim);
            text(47, 39, string::f("%.1f V", first), 20, accent);
            text(142, 39, string::f("%.1f V", second), 20, ink);
            for (int j = 0; j <= 8; j++)
                line(10 + 21.4f * j, 67, 10 + 21.4f * j, 133, grid);
            for (int j = 0; j <= 4; j++)
                line(10, 67 + 16.5f * j, 181, 67 + 16.5f * j, grid);
            trace(171, 100, 1, false, warm);
            trace(171, 100, 1, true, accent);
            line(42, 145, 56, 145, warm, 1.5);
            text(67, 145, "IN", 9, ink);
            line(98, 145, 112, 145, accent, 1.5);
            text(129, 145, "OUT", 9, ink);
            text(9, 170, "SAG", 9, dim, NVG_ALIGN_LEFT);
            meter(36, 165, 5.1, third * .01f);
            text(182, 170, string::f("%.1f %%", third), 10, ink, NVG_ALIGN_RIGHT);
        } else {
            float mass = sample(Scope::size - 1, true);
            text(59, 16, string::f("PAPER  ·  %.1f g", mass > 0 ? mass : 18), 10, ink);
            text(59, 39, string::f("%.1f Hz", first), 20, accent);
            line(13, 80, 106, 80, grid);
            line(59, 65, 59, 148, grid);
            float pos = 104 - std::clamp(sample(Scope::size - 1, false) * 2, -9.f, 9.f);
            for (float side : {-1.f, 1.f}) {
                auto x = [&](float d) { return 59.5f + side * d; };
                line(x(46), 85, x(25), 122, dim, 1.4);
                line(x(25), 122, x(11), 122, dim, 1.4);
                line(x(18), 122, x(18), 139, dim, 5);
                nvgBeginPath(vg);
                nvgMoveTo(vg, x(48), 80);
                nvgLineTo(vg, x(44), 80);
                nvgQuadTo(vg, x(40), 69, x(35), 80);
                nvgLineTo(vg, x(10), pos);
                nvgLineTo(vg, x(10), pos + 27);
                stroke(accent, 1.7);
                for (int i = 0; i < 6; i++)
                    line(x(8), pos + 9 + i * 3, x(12), pos + 9 + i * 3, warm, 1.5);
            }
            line(33, 139, 86, 139, dim, 2);
            nvgBeginPath(vg);
            nvgMoveTo(vg, 49.5, pos);
            nvgQuadTo(vg, 59.5, pos - 16, 69.5, pos);
            stroke(accent, 1.6);
            text(9, 170, "TRAVEL", 9, dim, NVG_ALIGN_LEFT);
            text(110, 170, string::f("%.2f mm", second), 10, ink, NVG_ALIGN_RIGHT);
            for (int j = 0; j <= 4; j++)
                line(10 + 25 * j, 183, 10 + 25 * j, 223, grid);
            line(10, 203, 110, 203, grid);
            trace(100, 203, .25, false, accent);
            line(9, 234, 110, 234, grid);
            text(9, 250, "COIL ΔT", 9, dim, NVG_ALIGN_LEFT);
            text(110, 250, string::f("+%.1f °C", third), 10, ink, NVG_ALIGN_RIGHT);
            meter(11, 261, 4.85, third / 40);
        }
        nvgRestore(vg);
    }
};

template <bool A> struct Panel : sc::ui::CvBankPanel {
    using V = Voice<A>;
    Panel(V* m) {
        using namespace sc::ui;
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/AmpCone.svg"),
                             asset::plugin(pluginInstance, "res/AmpCone-dark.svg")));
        addPanelScrews(*this, m);
        auto* chrome =
            addPanelBrand(*this, pluginInstance, A ? "AMP" : "CONE", 20, 0, true, "SIGNAL CULT AUDIO");
        using K = SectionCard::Kind;
        auto card = [&](float x, float y, float w, float h, K kind, int rows = 0) {
            chrome->addChild(new SectionCard({x, y}, {w, h}, kind, rows));
        };
        auto label = [&](float x, float y, const char* text, bool inverted = false, float size = 9) {
            chrome->addChild(new Caption({x - 25, y - 6}, {50, 12}, text, size, inverted));
        };
        card(12, 50, 109, 32, K::Input);
        card(12, 83, 109, 256, K::Cv, 8);
        card(252, 274, 66, 65, K::Output);
        label(285, 258, "AUDIO", false, 8);
        addInput(createInputCentered<InputPort>({28, 66}, m, 0));
        label(62, 66, "IN");
        if constexpr (A) {
            card(127, 274, 119, 65, K::Cv, 2);
            label(186, 258, "POWER STAGE", false, 8);
        } else {
            card(252, 50, 66, 128, K::Output);
            card(252, 179, 66, 63, K::Output);
        }
        for (int i = 0; i < V::count; i++) {
            float x = i < 8 ? 28 : 143, y = rowY(i < 8 ? i + 1 : i - 1, PanelGrid::Compact);
            auto* port = createInputCentered<InputPort>({x, y}, m, i + 1);
            addInput(port);
            const float knobX = i < 8 ? 105.f : 230.f;
            auto pair = addCvKnobPair(
                *this, {knobX, y}, m, i, V::count + i,
                [m, i] {
                    CvKnobVisualState state;
                    if (m) {
                        auto mod = m->mod(i);
                        state.baseNorm = m->base(i);
                        state.spanLow = mod.spanLow;
                        state.spanHigh = mod.spanHigh;
                        state.liveNorm = mod.liveNorm;
                        state.cvConnected = m->inputs[i + 1].isConnected();
                    }
                    return state;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
            registerCvRow(port, knobX, pair);
            label((x + knobX) / 2, y, V::controls[i].label);
        }
        for (int i = 0; i <= V::mainOut; i++) {
            float y = rowY(A ? 7 + i : i + (i >= 6), PanelGrid::Compact);
            addOutput(createOutputCentered<OutputPort>({303, y}, m, i));
            label(271, y, A ? (i ? "OUT" : "PRE") : labels[i], true, 8.5);
        }
        auto* display = new Display<A>;
        display->owner = m;
        display->box = {{127, 50}, {A ? 191.f : 119.f, A ? 192.f : 289.f}};
        addChild(display);
        addDockLight(*this, m ? &m->linked : nullptr, !A);
    }
    void appendContextMenu(ui::Menu* menu) override {
        sc::ui::CvBankPanel::appendContextMenu(menu);
        sc::addAccentMenu(menu, static_cast<V*>(module));
    }
};
