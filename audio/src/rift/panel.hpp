#pragma once
#include "rift.hpp"

namespace rift {
inline void selectValue(int64_t moduleId, int id, int value) {
    auto* target = sc::findModule<Rift>(moduleId);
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
    app::ModuleWidget& panel;
    Rift* m;
    Plugin* plugin;
    sc::ui::ThemeFramebuffer* chrome = nullptr;
    void caption(float x, float y, std::string text, bool out = false) {
        chrome->addChild(new sc::ui::Caption({x - 27, y - 5}, {54, 10}, text, 7.8f, out));
    }
    void control(int id, float x, float y, float distance) {
        auto* source = m;
        int cv = Rift::cvId(id);
        panel.addInput(createInputCentered<sc::ui::InputPort>({x, y}, m, cv));
        sc::ui::addCvKnobPair(
            panel, {x + distance, y}, m, id, Rift::depthId(id),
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
        if (id == Rift::Freeze) {
            button->value = []() { return std::string("Freeze"); };
            button->selected = [source] { return source && source->choice(Rift::Freeze); };
            button->activate = [source, id] {
                if (source)
                    selectValue(source->id, id, !source->choice(id));
            };
        } else {
            button->chevron = {plugin, "expand_more"};
            button->value = [source, id, initial, &choices] {
                int i = source ? source->choice(id) : initial;
                return (id == Rift::ModelA ? "A   " : id == Rift::ModelB ? "B   " : "") + choices[i];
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
        chrome->addChild(new Card({6, 46}, {48, 304}, Card::Kind::Input));
        for (int i = 0; i < 8; ++i) {
            float y = sc::ui::rowY(i) + 3;
            caption(30, y - 16, ins[i]);
            panel.addInput(createInputCentered<sc::ui::InputPort>({30, y}, m, Rift::InA + i));
        }
        for (int col = 0; col < 2; ++col) {
            float x = col ? 455 : 59;
            selector(x + 3, 66, 119, Rift::ModelA + col, models, col, col ? "System B" : "System A");
            chrome->addChild(new Card({x, 85}, {125, 265}, Card::Kind::Cv, 7));
            for (int j = 0; j < Width; ++j) {
                float y = sc::ui::rowY(j + 1);
                caption(x + 62, y, names[j]);
                control(col * Width + j, x + 19, y, 86);
            }
        }
        selector(191, 66, 68, Rift::ViewMode, views, Dual, "Trace layout");
        selector(263, 66, 46, Rift::Projection, axes, XZ, "Projection plane");
        selector(313, 66, 75, Rift::Interaction, modes, Cross, "Coupling mode");
        auto* display = new sc::ui::TrajectoryDisplay;
        display->box = {{191, 85}, {256, 128}};
        if (m) {
            auto* source = m;
            display->read = [source](auto& paths) {
                source->previewRequest.store(true, std::memory_order_relaxed);
                source->trajectory.project(paths, source->settingsForFrame(), 2.f);
            };
        } else {
            Engine core;
            Settings s;
            Trajectory preview;
            for (int i = 0; i < 5000; ++i) {
                core.tick(s, 1.f / 48000, false);
                preview.push(core, 48000);
            }
            preview.project(display->paths, ViewSettings{}, 2.f);
        }
        panel.addChild(display);
        chrome->addChild(new Card({189, 217}, {261, 133}, Card::Kind::Cv, 3));
        for (int j = 0; j < 7 + DisplayCount; ++j) {
            float x = 207 + 65 * (j % 4), y = 245 + 44 * (j / 4);
            int i = j < 7 ? AtoB + j : Rift::Visual + j - 7;
            caption(x + 14, y - 17, j < 7 ? interaction[j] : displayNames[j - 7]);
            control(i, x, y, 29);
        }
        selector(392, 66, 55, Rift::Freeze, views, 0, "Freeze visual history only");
        chrome->addChild(new Card({585, 46}, {129, 304}, Card::Kind::Output));
        caption(649, 60, "AUDIO", true);
        caption(649, 161, "MOTION", true);
        for (int i = 0; i < Rift::Image; ++i) {
            float x = i >= 4 && i < 7 ? 609 + 40 * (i - 4) : 624 + 51 * (i < 4 ? i % 2 : i - 7);
            float y = i < 4 ? 93 + 43 * (i / 2) : i < 7 ? 194 : 237;
            caption(x, y - 17, outs[i], true);
            panel.addOutput(createOutputCentered<sc::ui::OutputPort>({x, y}, m, i));
        }
    }
};
} // namespace rift
