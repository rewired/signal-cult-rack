#pragma once
// The kit owns the glass, clipping and light pass. Only the signal plot is specific to these voices.
template <class T> void plotSignals(Voice<T>* owner, NVGcontext* vg, math::Vec size) {
    if (!APP->window->uiFont)
        return;
    const auto ink = sc::surfacePalette(true);
    const float right = size.x - 10.f;
    const float mid = (right + 38.f) * .5f;
    const float span = (right - 38.f) * .5f;
    auto accent =
        sc::displayAccent(owner ? owner->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
    nvgFontFaceId(vg, APP->window->uiFont->handle);
    nvgFontSize(vg, 10);
    nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
    nvgFillColor(vg, accent);
    std::string title = Layout<T>::outputs[0];
    if constexpr (std::is_same_v<T, PoleMix15>) {
        const char* forms[] = {"LP4", "LP3", "LP2", "LP1", "BP2", "BP4",    "NOTCH", "AP1",
                               "AP2", "HP1", "HP2", "HP3", "HP4", "LP1 AP", "LP2 AP"};
        title = std::string(forms[owner ? owner->selection[0].load() : 0]) + "   /   " +
                forms[owner ? owner->selection[1].load() : 12];
    } else if constexpr (std::is_same_v<T, HPLPMatrix>) {
        const char* routes[] = {"HP  >  LP", "LP  >  HP", "PARALLEL", "CROSS", "SPLIT", "DUAL"};
        title = routes[owner ? owner->selection[1].load() : 0];
    } else if constexpr (std::is_same_v<T, SlewClip>) {
        const char* names[] = {"SILICON", "GERMANIUM", "LED", "ASYMMETRIC", "SOFT", "OPEN"};
        title = names[owner ? owner->selection[1].load() : 0];
    } else if constexpr (std::is_same_v<T, TieglideBass>)
        title = "BASS VOICE";
    else if constexpr (std::is_same_v<T, PitchTrace>)
        title = "ANALYSIS";
    else if constexpr (std::is_same_v<T, TieglideCV>)
        title = "EXPRESSION";
    else
        title = "EXPOSURE";
    nvgText(vg, size.x / 2, 14, title.c_str(), nullptr);
    if (size.y > 48) {
        float scope = size.y > 145 ? 54.f : 0.f;
        if (scope) {
            float baseline = size.y - 31;
            nvgBeginPath(vg);
            nvgMoveTo(vg, 9, baseline);
            nvgLineTo(vg, right, baseline);
            nvgStrokeWidth(vg, 1);
            nvgStrokeColor(vg, ink.divider);
            nvgStroke(vg);
            int start = owner ? owner->head.load(std::memory_order_acquire) : 0;
            nvgBeginPath(vg);
            for (int j = 0; j < 100; j++) {
                float v = owner ? owner->trace[(start + j) % 100].load(std::memory_order_relaxed) : 0;
                float y = baseline - std::clamp(v * 2.f, -22.f, 22.f);
                if (j)
                    nvgLineTo(vg, 10 + j * (right - 10) / 99.f, y);
                else
                    nvgMoveTo(vg, 10, y);
            }
            nvgStrokeColor(vg, accent);
            nvgStrokeWidth(vg, 1.3);
            nvgStroke(vg);
        }
        int n = std::min(Voice<T>::no, int((size.y - scope - 24) / 13));
        for (int i = 0; i < n; i++) {
            float y = 24 + (i + .5) * (size.y - scope - 26) / n;
            float v = owner ? owner->levels[i].load(std::memory_order_relaxed) : 0;
            nvgFillColor(vg, ink.panelInk);
            nvgFontSize(vg, 9);
            nvgText(vg, 19, y, Layout<T>::outputs[i], nullptr);
            nvgBeginPath(vg);
            nvgRect(vg, 38, y - 2, 2 * span, 4);
            nvgFillColor(vg, ink.divider);
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgRect(vg, mid, y - 2, span * std::clamp(v * .1f, -1.f, 1.f), 4);
            nvgFillColor(vg, accent);
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgRect(vg, mid, y - 4, 1, 8);
            nvgFill(vg);
        }
    }
}

template <class T> struct Panel : sc::ui::CvBankPanel {
    using V = Voice<T>;
    using L = Layout<T>;
    Panel(V* m) {
        using namespace sc::ui;
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/AmpCone.svg"),
                             asset::plugin(pluginInstance, "res/AmpCone-dark.svg")));
        addPanelScrews(*this, m);
        auto* chrome = addPanelBrand(*this, pluginInstance, L::title, 20, 0, true, "SIGNAL CULT AUDIO");
        using K = SectionCard::Kind;
        auto card = [&](float x, float y, float w, int rows, K kind) {
            chrome->addChild(new SectionCard({x, y}, {w, 32.f * rows}, kind, rows));
        };
        auto label = [&](float x, float y, const char* s, bool invert = false) {
            chrome->addChild(new Caption({x - 25, y - 6}, {50, 12}, s, 8.5, invert));
        };
        auto row = [](int r) { return rowY(r, PanelGrid::Compact); };

        // Keep the first bank full to preserve a dedicated display area.
        constexpr int first = 9, rest = V::ni + V::n - first;
        static_assert(rest > 0 && rest <= 8);
        card(12, 50, 109, first - V::ni, K::Cv);
        card(12, 50 + 32 * (first - V::ni), 109, V::ni, K::Input);
        card(127, 50 + 32 * (9 - rest), 119, rest, K::Cv);
        card(252, 50 + 32 * (9 - V::no), 66, V::no, K::Output);
        for (int i = 0; i < V::ni; i++) {
            addInput(createInputCentered<InputPort>({28, row(8 - i)}, m, i));
            label(76, row(8 - i), L::inputs[i]);
        }
        for (int i = 0; i < V::n; i++) {
            int j = i < first - V::ni ? i : V::ni + i;
            float y = row(j < first ? j : j - first + 9 - rest), x = j < first ? 28 : 143,
                  k = j < first ? 105 : 230;
            auto* port = createInputCentered<InputPort>({x, y}, m, V::ni + i);
            addInput(port);
            const std::string unit = L::controls[i].unit;
            const bool tapered = unit == " Hz" || unit == " ms";
            auto addPair = (m && m->paramQuantities[i]->snapEnabled)
                ? &addCvKnobPair<InfluenceRingKnob, SteppedBaseCenterKnob>
                : tapered ? &addCvKnobPair<InfluenceRingKnob, LogBaseCenterKnob> : &addCvKnobPair<>;
            auto pair = addPair(
                *this, {k, y}, m, i, V::n + i,
                [m, i, tapered] {
                    CvKnobVisualState s;
                    auto c = L::controls[i];
                    auto display = [=](float v) {
                        return tapered ? LogBaseCenterKnob::travel(v,c.low,c.high) : v;
                    };
                    s.baseNorm = (c.initial - c.low) / (c.high - c.low);
                    if (m) {
                        auto mod = m->mod(i, 0);
                        s.baseNorm = m->base(i);
                        s.spanLow = mod.spanLow;
                        s.spanHigh = mod.spanHigh;
                        s.liveNorm = mod.liveNorm;
                        auto& cv = m->inputs[V::ni + i];
                        s.cvConnected = cv.isConnected();
                        if constexpr (!V::mono) {
                            if (cv.getChannels() > 1 && m->params[2 * V::n].getValue() > .5f) {
                                static thread_local float dots[16];
                                s.polyVoices = cv.getChannels();
                                for (int v = 0; v < s.polyVoices; v++)
                                    dots[v] = display(m->mod(i, v).liveNorm);
                                s.polyLiveNorms = dots;
                            }
                        }
                    }
                    s.baseNorm = display(s.baseNorm);
                    s.spanLow = display(s.spanLow);
                    s.spanHigh = display(s.spanHigh);
                    s.liveNorm = display(s.liveNorm);
                    return s;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                }, {}, nullptr);
            registerCvRow(port, k, pair);
            label((x + k) / 2, y, L::controls[i].label);
        }
        for (int i = 0; i < V::no; i++) {
            // Main L/R line up with IN L/R. Keep auxiliary taps in their original order.
            constexpr int mainCount = V::mono ? 1 : 2;
            float y = row(i < mainCount ? 8 - i : 9 - V::no + i - mainCount);
            addOutput(createOutputCentered<OutputPort>({303, y}, m, i));
            label(271, y, L::outputs[i], true);
        }
        auto* meter = new PassiveDisplay;
        constexpr float width = V::no <= rest ? 191.f : 119.f;
        meter->box = {{127, 50}, {width, 32.f * (9 - rest) - 4}};
        meter->emission = [m](NVGcontext* vg, math::Vec size) { plotSignals(m, vg, size); };
        addChild(meter);
    }
    void appendContextMenu(ui::Menu* menu) override {
        sc::ui::CvBankPanel::appendContextMenu(menu);
        auto* m = static_cast<V*>(module);
        if constexpr (!V::mono)
            sc::ui::CvVoiceDisplay::appendMenu(menu, m, 2 * V::n);
        sc::addAccentMenu(menu, m);
    }
};
