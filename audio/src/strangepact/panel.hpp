#pragma once
#include "strangepact.hpp"

namespace strangepact {
inline void selectValue(int64_t moduleId, int id, int value) {
    auto* target = sc::findModule<StrangePact>(moduleId);
    if (!target || target->choice(id) == value)
        return;
    auto* change = new history::ParamChange;
    change->moduleId = moduleId;
    change->paramId = id;
    change->oldValue = target->params[id].getValue();
    change->newValue = value;
    target->params[id].setValue(value);
    APP->history->push(change);
}

struct Layout {
#ifdef SC_COMBINED
    sc::ui::CvBankPanel& panel;
#else
    app::ModuleWidget& panel;
#endif
    static constexpr float left = sc::ui::kPanelInset;
    static constexpr float systemWidth = 106;
    static constexpr float screenX = 202, screenWidth = 272, screenHeight = 150;
    static constexpr float aspect = screenWidth / screenHeight;
    static constexpr float outputX(int column) { return 650 + (column - 1) * 38; }
    StrangePact* m;
    Plugin* plugin;
    std::function<bool(NVGcontext*, const ViewSettings&)> drawMap{};
    sc::ui::ThemeFramebuffer* chrome = nullptr;
    void caption(float x, float y, std::string text, bool out = false) {
        chrome->addChild(new sc::ui::Caption({x - 27, y - 5}, {54, 10}, text, 7.8f, out));
    }
    void control(int id, float x, float y, float distance) {
        auto* source = m;
        int cv = StrangePact::cvId(id);
        auto* jack = createInputCentered<sc::ui::InputPort>({x, y}, m, cv);
        panel.addInput(jack);
        [[maybe_unused]] auto pair = sc::ui::addCvKnobPair(
            panel, {x + distance, y}, m, id, StrangePact::depthId(id),
            [source, cv, id] {
                sc::ui::CvKnobVisualState v;
                if (source) {
                    auto r = source->mod(id);
                    v.baseNorm = source->params[id].getValue();
                    v.spanLow = r.spanLow;
                    v.spanHigh = r.spanHigh;
                    v.liveNorm = r.liveNorm;
                    v.cvConnected = source->inputs[cv].isConnected();
                }
                return v;
            },
            [source]() -> const sc::AccentSpec& {
                return source ? source->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
            });
#ifdef SC_COMBINED
        panel.registerCvRow(jack, x + distance, pair);
#endif
    }
    void selector(float x, float y, float width, int id, const std::vector<std::string>& choices, int initial,
                  const char* hint) {
        auto* source = m;
        auto* button = new sc::ui::PanelActionButton;
        button->box = {{x, y - 12}, {width, 24}};
        button->accent = [source] {
            return sc::panelAccent(source ? source->getAccentSpec()
                                          : sc::productAccent(sc::ProductId::Audio));
        };
        button->hint = [hint] { return std::string(hint); };
        if (id == StrangePact::Freeze || id == StrangePact::Map || id == StrangePact::Scars) {
            button->value = [id]() {
                return std::string(id == StrangePact::Map ? "Map" : id == StrangePact::Scars ? "Scars" : "Freeze");
            };
            button->selected = [source, id] { return source && source->choice(id); };
            button->activate = [source, id] {
                if (source)
                    selectValue(source->id, id, !source->choice(id));
            };
        } else {
            button->chevron = {plugin, "expand_more"};
            button->value = [source, id, initial, &choices] {
                int i = source ? source->choice(id) : initial;
                return (id == StrangePact::ModelA ? "A   " : id == StrangePact::ModelB ? "B   " : "") + choices[i];
            };
            button->activate = [source, id, &choices] {
                if (!source)
                    return;
                auto* menu = createMenu();
                auto moduleId = source->id;
                for (int i = 0; i < int(choices.size()); ++i)
                    menu->addChild(createMenuItem(choices[i], source->choice(id) == i ? "✔" : "",
                                                  [moduleId, id, i] { selectValue(moduleId, id, i); }));
            };
        }
        panel.addChild(button);
    }

    void build() {
        chrome = new sc::ui::ThemeFramebuffer;
        chrome->box.size = panel.box.size;
        panel.addChild(chrome);
        using Card = sc::ui::SectionCard;
        using sc::ui::rowY;
        constexpr float in = sc::ui::kCvInputX, gap = 34;
        chrome->addChild(new Card({left, 46}, {72, 304}, Card::Kind::Input));
        for (int i = 0; i < 8; ++i) {
            float x = in + gap * (i % 2), y = rowY(i / 2);
            caption(x, y - 16, ins[i]);
            panel.addInput(createInputCentered<sc::ui::InputPort>({x, y}, m, StrangePact::InA + i));
        }
        float y = rowY(4);
        caption(in, y - 16, "IMAGE");
        caption(in + gap, y - 16, "RUN");
#ifdef SC_COMBINED
        panel.addInput(createInputCentered<video::VideoPort>({in, y}, m, StrangePact::VideoIn));
#else
        panel.addInput(createInputCentered<sc::ui::InputPort>({in, y}, m, StrangePact::VideoIn));
#endif
        panel.addInput(createInputCentered<sc::ui::InputPort>({in + gap, y}, m, StrangePact::Run));
        for (int i = 0; i < 2; ++i) {
            float row = rowY(5 + i);
            caption(in + gap / 2, row + (i ? 19 : -19), i ? "LIGHT B" : "LIGHT A");
            control(StrangePact::LightA + i, in, row, gap);
        }
        for (int col = 0; col < 2; ++col) {
            float x = col ? screenX + screenWidth + 6 : screenX - systemWidth - 6;
            selector(x, rowY(0), systemWidth, StrangePact::ModelA + col, models, col, col ? "System B" : "System A");
            chrome->addChild(new Card({x, 85}, {systemWidth, 265}, Card::Kind::Cv, 7));
            for (int j = 0; j < Width; ++j) {
                float row = rowY(j + 1);
                caption(x + systemWidth / 2, row, names[j]);
                control(col * Width + j, x + 18, row, systemWidth - 36);
            }
        }
        selector(screenX, rowY(0), 62, StrangePact::ViewMode, views, Dual, "Trace layout");
        selector(screenX + 66, rowY(0), 42, StrangePact::Projection, axes, XZ, "Projection plane");
        selector(screenX + 112, rowY(0), 62, StrangePact::Interaction, modes, Cross, "Coupling mode");
        selector(screenX + 178, rowY(0), 44, StrangePact::Scars, views, 0,
                 "Write and read shared XY trails. Off clears them. Right-click for feedback and half-life.");
        selector(screenX + 226, rowY(0), 46, StrangePact::Freeze, views, 0, "Freeze visual history only");
        selector(left + 4, rowY(7), 64, StrangePact::Map, views, 0,
                 "Show the XY brightness map. Right-click the panel for brightness.");
        auto* display = new sc::ui::TrajectoryDisplay;
        display->box = {{screenX, 82}, {screenWidth, screenHeight}};
        if (m) {
            auto* source = m;
            display->prepare = [source, background = drawMap](NVGcontext* vg, auto& paths) {
                source->previewRequest.store(true, std::memory_order_relaxed);
                auto settings = source->settingsForFrame();
                if (background && (source->choice(StrangePact::Map) || source->visibleScars()) &&
                    background(vg, settings)) {
                    settings.axis = XY;
                    if (settings.view == Spatial)
                        settings.view = Overlay;
                }
                source->trajectory.project(paths, settings, aspect);
            };
        } else {
            Engine core;
            Settings s;
            Trajectory preview;
            for (int i = 0; i < 5000; ++i) {
                core.tick(s, 1.f / 48000, false);
                preview.push(core, 48000);
            }
            preview.project(display->paths, ViewSettings{}, aspect);
        }
        panel.addChild(display);
        // Captions occupy the spaces between rows, so omit the horizontal dividers here.
        chrome->addChild(new Card({screenX, 233}, {screenWidth, 117}, Card::Kind::Cv));
        for (int j = 0; j < 7 + DisplayCount; ++j) {
            float center = screenX + (j % 4 + .5f) * screenWidth / 4, row = rowY(5 + j / 4);
            int i = j < 7 ? AtoB + j : StrangePact::Visual + j - 7;
            caption(center, row - 19, j < 7 ? interaction[j] : displayNames[j - 7]);
            control(i, center - gap / 2, row, gap);
        }
        chrome->addChild(new Card({592, 46}, {116, 304}, Card::Kind::Output));

        constexpr int ids[] = {StrangePact::A,        StrangePact::B,       StrangePact::Env,     StrangePact::L,       StrangePact::R,
                               StrangePact::EventOut, StrangePact::X,       StrangePact::Y,       StrangePact::Z,       StrangePact::Dist,
                               StrangePact::SyncOut,  StrangePact::Orbit,   StrangePact::Tension, StrangePact::Collide, StrangePact::Escape,
                               StrangePact::RecallA,  StrangePact::RecallB, StrangePact::Age,     StrangePact::NoteA,   StrangePact::NoteB,
                               StrangePact::Density};
        constexpr const char* labels[] = {"DIST",  "SYNC",  "TENSION", "COLLIDE", "ESCAPE",  "ORBIT",
                                          "RCL A", "RCL B", "AGE",     "DENS",    "PITCH A", "PITCH B"};
        for (int i = 0; i < 21; ++i) {
            int id = ids[i];
            float x = outputX(i % 3), row = rowY(i / 3);
            caption(x, row - 16, id < StrangePact::Image ? outs[id] : labels[id - StrangePact::Dist], true);
            panel.addOutput(createOutputCentered<sc::ui::OutputPort>({x, row}, m, id));
        }
    }
};
} // namespace strangepact
