#pragma once

#include "brand.hpp"
#include "layout.hpp"
#include "module.hpp"
#include "palette.hpp"

#include <rack.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <mutex>
#include <string>

namespace sc {

// Unified Signal Cult Plate module (replaces diverged Audio, Video & Link copies).
// Canonical JSON: top-level "screwAngles" (via ModuleBase) + dataToJson "name", "accent", "size".
struct PlateModule : ModuleBase {
    std::mutex guard;
    std::string name;
    int customAccentHex = -1; // -1 = product default, else 0xRRGGBB
    int fontSize = 0;         // 0 = auto, else 12..32

    PlateModule() { config(0, 0, 0, 0); }

    void onReset(const ResetEvent& e) override {
        ModuleBase::onReset(e);
        {
            std::lock_guard<std::mutex> lock(guard);
            name.clear();
            customAccentHex = -1;
            fontSize = 0;
        }
        bumpUiRevision();
    }

    json_t* dataToJson() override {
        std::lock_guard<std::mutex> lock(guard);
        auto* data = json_object();
        json_object_set_new(data, "name", json_string(name.c_str()));
        json_object_set_new(data, "accent", json_integer(customAccentHex));
        json_object_set_new(data, "size", json_integer(fontSize));
        return data;
    }

    void dataFromJson(json_t* data) override {
        if (!data)
            return;
        {
            std::lock_guard<std::mutex> lock(guard);
            const char* text = json_string_value(json_object_get(data, "name"));
            name = text ? text : "";
            auto* color = json_object_get(data, "accent");
            customAccentHex = json_is_integer(color)
                                  ? int(std::clamp<json_int_t>(json_integer_value(color), -1, 0xffffff))
                                  : -1;
            auto* sz = json_object_get(data, "size");
            fontSize = json_is_integer(sz)
                           ? int(std::clamp<json_int_t>(json_integer_value(sz), 0, 32))
                           : 0;
        }
        bumpUiRevision();
    }
};

namespace ui {

inline bool isSignalCultPlatePlugin(const std::string& slug) {
    return slug == "SignalCultAudio" || slug == "SignalCultVideo" || slug == "SignalCultLink";
}

inline const char* platePluginBadge(const std::string& slug) {
    if (slug == "SignalCultVideo")
        return "Video";
    if (slug == "SignalCultLink")
        return "Link";
    return "Audio";
}

// A combined plugin identifies the collection by model. Standalone development
// builds still identify it by plugin. A null result means this is not a Plate.
inline const char* plateBadge(const std::string& plugin, const std::string& model) {
    if (plugin == "SignalCult") {
        if (model == "Plate4P") return "4P";
        if (model == "Plate8P") return "8P";
        if (model == "Plate2P") return "2P";
        return nullptr;
    }
    return model == "Plate" && isSignalCultPlatePlugin(plugin) ? platePluginBadge(plugin) : nullptr;
}

inline const char* plateBadge(const rack::plugin::Model* model) {
    return model && model->plugin ? plateBadge(model->plugin->slug, model->slug) : nullptr;
}

struct PlateConfig {
    rack::plugin::Plugin* plugin = nullptr;
    ProductId product = ProductId::Audio;
    int hp = 4;                  // 2 HP (Link spacer), 4 HP (Audio), 8 HP (Video)
    bool showVerticalTitle = true;
    std::string previewFallback = "FELT PIANO";
    std::string lightSvg = "res/Plate.svg";
    std::string darkSvg = "res/Plate-dark.svg";
    int defaultDarkAccentHex = 0x007062;
    int defaultLightAccentHex = 0x20e6c1;
};

// The cached face records the exact strip bounds and color for the live light pass.
struct PlateStrips {
    rack::math::Rect bars[2];
    int count = 0;
    NVGcolor color{};

    void horizontal(float cx, float upper, float lower, NVGcolor accent) {
        color = accent;
        count = 2;
        bars[0] = rack::math::Rect(cx - 12.f, upper - 1.5f, 24.f, 3.f);
        bars[1] = rack::math::Rect(cx - 12.f, lower - 1.5f, 24.f, 3.f);
    }

    void vertical(float cx, float top, float bottom, NVGcolor accent) {
        color = accent;
        count = 1;
        bars[0] = rack::math::Rect(cx - 1.5f, top, 3.f, bottom - top);
    }

    static float emission(float brightness) {
        const float dim = std::clamp(1.f - brightness, 0.f, 1.f);
        return .32f * dim * dim;
    }

    void draw(NVGcontext* vg, bool light = false) const {
        const float strength = light ? emission(rack::settings::rackBrightness) : 1.f;
        if (strength <= 0.f)
            return;
        nvgSave(vg);
        auto ink = color;
        ink.a *= strength;
        for (int i = 0; i < count; ++i) {
            const auto& r = bars[i];
            if (light && rack::settings::haloBrightness > 0.f) {
                auto inner = ink, outer = ink;
                inner.a *= .55f * rack::settings::haloBrightness;
                outer.a = 0.f;
                nvgBeginPath(vg);
                nvgRect(vg, r.pos.x - 6.f, r.pos.y - 6.f, r.size.x + 12.f, r.size.y + 12.f);
                nvgFillPaint(vg, nvgBoxGradient(vg, r.pos.x, r.pos.y, r.size.x, r.size.y,
                                               1.5f, 12.f, inner, outer));
                nvgFill(vg);
            }
            nvgBeginPath(vg);
            nvgRoundedRect(vg, r.pos.x, r.pos.y, r.size.x, r.size.y, count == 1 ? 1.5f : 0.f);
            nvgFillColor(vg, ink);
            nvgFill(vg);
        }
        nvgRestore(vg);
    }
};

struct PlateFace : rack::widget::TransparentWidget {
    PlateModule* plate = nullptr;
    PlateStrips strips;
    PlateConfig cfg;
    std::shared_ptr<rack::window::Svg> logos[2];

    PlateFace(PlateModule* m, PlateConfig config) : plate(m), cfg(std::move(config)) {
        box.size = rack::math::Vec(cfg.hp * kHp, kPanelHeight);
        if (cfg.plugin) {
            const char* lightPath =
                cfg.hp <= 2 ? "res/brand/signal-cult-favicon-light.svg" : "res/brand/signal-cult-light.svg";
            const char* darkPath =
                cfg.hp <= 2 ? "res/brand/signal-cult-favicon-dark.svg" : "res/brand/signal-cult-dark.svg";
            logos[0] = rack::window::Svg::load(rack::asset::plugin(cfg.plugin, lightPath));
            logos[1] = rack::window::Svg::load(rack::asset::plugin(cfg.plugin, darkPath));
        }
    }

    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        const bool dark = rack::settings::preferDarkPanels;
        int plateAccent = -1;
        int plateSize = 0;
        std::string text = cfg.previewFallback;
        if (plate) {
            std::lock_guard<std::mutex> lock(plate->guard);
            plateAccent = plate->customAccentHex;
            plateSize = plate->fontSize;
            text = plate->name;
        }

        const float w = box.size.x;
        const float cx = w * .5f;
        const int accentHex =
            plateAccent >= 0 ? plateAccent : (dark ? cfg.defaultDarkAccentHex : cfg.defaultLightAccentHex);
        const NVGcolor accent = rgbHex(accentHex);

        auto* mark = logos[dark ? 1 : 0].get();
        if (mark && mark->getSize().y > 0.f) {
            const float side = cfg.hp <= 2 ? 18.f : 30.f;
            const float renderedW = side * (mark->getSize().x / mark->getSize().y);
            drawSignet(vg, *mark, rack::math::Vec((w - renderedW) * .5f, 21.f), side);
        }

        const float top = 46.f;
        const float bottom = 351.f;
        const float inset = 16.f;

        if (!cfg.showVerticalTitle) {
            // Compact spacer plate (e.g., 2 HP Link Plate): centered accent bar.
            strips.vertical(cx, top + 8.f, bottom - 8.f, accent);
            strips.draw(vg);
            return;
        }

        // Standard labelled row plate (Audio 4 HP / Video 8 HP).
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 6.f, top, w - 12.f, bottom - top, kCardRadius);
        nvgFillColor(vg, dark ? rgbHex(0xf3f3f0) : rgbHex(0x242425));
        nvgFill(vg);

        strips.horizontal(cx, top + inset, bottom - inset, accent);
        strips.draw(vg);

        const auto font = cfg.plugin ? APP->window->loadFont(brandTitleFontPath(cfg.plugin)) : nullptr;
        const auto& activeFont = font ? font : APP->window->uiFont;
        if (!activeFont)
            return;

        nvgSave(vg);
        nvgFontFaceId(vg, activeFont->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, dark ? rgbHex(0xefefed) : rgbHex(0x252525));
        nvgFontSize(vg, 10.f);
        nvgText(vg, cx, 368.f, "plate", nullptr);

        for (char& c : text)
            if (c >= 'a' && c <= 'z')
                c = static_cast<char>(c - 32);

        nvgTranslate(vg, cx, (top + bottom) * .5f);
        nvgRotate(vg, -1.5707963f);
        nvgFillColor(vg, dark ? rgbHex(0x252525) : rgbHex(0xefefed));
        const float size = plateSize ? float(plateSize) : 26.f;
        nvgFontSize(vg, size);
        nvgTextLetterSpacing(vg, size * .045f);
        const float available = bottom - top - 2.f * inset - 16.f;
        const float width = nvgTextBounds(vg, 0.f, 0.f, text.c_str(), nullptr, nullptr);
        if (width > available && width > 0.f)
            nvgScale(vg, available / width, available / width);
        nvgText(vg, 0.f, 0.f, text.c_str(), nullptr);
        nvgRestore(vg);
    }
};

struct PlateTextField : rack::ui::TextField {
    int64_t moduleId = -1;
    bool colorMode = false;
    bool autoFocus = false;
    bool initializing = true;
    bool edited = false;
    std::string initialName;
    int initialAccent = -1;

    PlateTextField(PlateModule* p, bool color = false, bool focus = false)
        : moduleId(p ? p->id : -1), colorMode(color), autoFocus(focus) {
        box.size.x = 205.f;
        placeholder = color ? "Custom #RRGGBB" : "Row name";
        std::string initialText;
        if (p) {
            std::lock_guard<std::mutex> lock(p->guard);
            if (!color) {
                initialName = p->name;
                initialText = p->name;
            } else {
                initialAccent = p->customAccentHex;
                initialText = p->customAccentHex < 0 ? "" : rack::string::f("#%06X", p->customAccentHex);
            }
            setText(initialText);
        }
        initializing = false;
        selectAll();
    }

    ~PlateTextField() override { finishEdit(); }

    void finishEdit() {
        if (!edited)
            return;
        edited = false;
        if (auto* p = findModule<PlateModule>(moduleId)) {
            if (!colorMode) {
                std::string afterName;
                {
                    std::lock_guard<std::mutex> lock(p->guard);
                    afterName = p->name;
                }
                pushPropertyAction<PlateModule, std::string>(
                    p, "rename plate", initialName, afterName, [](PlateModule* m, const std::string& val) {
                        {
                            std::lock_guard<std::mutex> lock(m->guard);
                            m->name = val;
                        }
                        m->bumpUiRevision();
                    });
            } else {
                int afterAccent = -1;
                {
                    std::lock_guard<std::mutex> lock(p->guard);
                    afterAccent = p->customAccentHex;
                }
                pushPropertyAction<PlateModule, int>(
                    p, "change plate accent", initialAccent, afterAccent, [](PlateModule* m, const int& val) {
                        {
                            std::lock_guard<std::mutex> lock(m->guard);
                            m->customAccentHex = val;
                        }
                        m->bumpUiRevision();
                    });
            }
        }
    }

    void chooseAccent(int colorValue) {
        finishEdit();
        if (auto* p = findModule<PlateModule>(moduleId)) {
            int before = -1;
            {
                std::lock_guard<std::mutex> lock(p->guard);
                before = p->customAccentHex;
                p->customAccentHex = colorValue;
            }
            p->bumpUiRevision();
            pushPropertyAction<PlateModule, int>(
                p, "change plate accent", before, colorValue, [](PlateModule* m, const int& val) {
                    {
                        std::lock_guard<std::mutex> lock(m->guard);
                        m->customAccentHex = val;
                    }
                    m->bumpUiRevision();
                });
            initialAccent = colorValue;
            initializing = true;
            setText(colorValue < 0 ? "" : rack::string::f("#%06X", colorValue));
            initializing = false;
        }
    }

    void step() override {
        rack::ui::TextField::step();
        if (autoFocus) {
            APP->event->setSelectedWidget(this);
            autoFocus = false;
        }
    }

    void onChange(const ChangeEvent& e) override {
        rack::ui::TextField::onChange(e);
        if (initializing)
            return;
        auto* p = findModule<PlateModule>(moduleId);
        if (!p)
            return;
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(p->guard);
            if (!colorMode) {
                p->name = text;
                changed = true;
            } else if (text.empty()) {
                p->customAccentHex = -1;
                changed = true;
            } else {
                auto hex = text.substr(!text.empty() && text[0] == '#' ? 1 : 0);
                if (hex.size() == 6 &&
                    hex.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
                    p->customAccentHex = std::stoi(hex, nullptr, 16);
                    changed = true;
                }
            }
        }
        if (changed) {
            edited = true;
            p->bumpUiRevision();
        }
    }

    void onAction(const ActionEvent&) override {
        if (auto* overlay = getAncestorOfType<rack::ui::MenuOverlay>())
            overlay->requestDelete();
    }
};

struct PlateWidget : rack::app::ModuleWidget {
    PlateFace* face = nullptr;
    PlateConfig cfg;

    PlateWidget(PlateModule* m, PlateConfig config) : cfg(std::move(config)) {
        setModule(m);
        setPanel(rack::createPanel(rack::asset::plugin(cfg.plugin, cfg.lightSvg),
                                   rack::asset::plugin(cfg.plugin, cfg.darkSvg)));
        auto* fb = new ThemeFramebuffer;
        fb->box.size = box.size;
        fb->revisionSource = m ? &m->uiRevision : nullptr;
        face = new PlateFace(m, cfg);
        fb->addChild(face);
        addChild(fb);
        addPanelScrews(*this, m, cfg.hp <= 2);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        rack::app::ModuleWidget::drawLayer(args, layer);
        if (layer == 1)
            face->strips.draw(args.vg, true);
    }

    void onDoubleClick(const DoubleClickEvent& e) override {
        if (!face || !face->plate || !cfg.showVerticalTitle)
            return;
        auto* menu = rack::createMenu();
        menu->addChild(new PlateTextField(face->plate, false, true));
        e.consume(this);
    }

    void appendContextMenu(rack::ui::Menu* menu) override {
        auto* p = face ? face->plate : nullptr;
        if (!p)
            return;
        const int64_t id = p->id;
        menu->addChild(new rack::ui::MenuSeparator);
        if (cfg.showVerticalTitle) {
            menu->addChild(rack::createMenuLabel("Row name"));
            menu->addChild(new PlateTextField(p));
            menu->addChild(rack::createSubmenuItem("Font size", "", [id](rack::ui::Menu* sub) {
                for (int size : {0, 12, 16, 20, 24, 28, 32}) {
                    sub->addChild(rack::createCheckMenuItem(
                        size ? std::to_string(size) : "Auto", "",
                        [id, size] {
                            auto* m = findModule<PlateModule>(id);
                            if (!m)
                                return false;
                            std::lock_guard<std::mutex> lock(m->guard);
                            return m->fontSize == size;
                        },
                        [id, size] {
                            if (auto* m = findModule<PlateModule>(id)) {
                                int before = 0;
                                {
                                    std::lock_guard<std::mutex> lock(m->guard);
                                    before = m->fontSize;
                                    m->fontSize = size;
                                }
                                m->bumpUiRevision();
                                pushPropertyAction<PlateModule, int>(
                                    m, "change plate size", before, size,
                                    [](PlateModule* target, const int& val) {
                                        {
                                            std::lock_guard<std::mutex> lock(target->guard);
                                            target->fontSize = val;
                                        }
                                        target->bumpUiRevision();
                                    });
                            }
                        }));
                }
            }));
            menu->addChild(rack::createMenuItem("Select row", "", [id] {
                auto* r = APP->scene->rack;
                auto* self = r->getModule(id);
                if (!self)
                    return;
                auto modules = r->getModules();
                float end = std::numeric_limits<float>::max();
                for (auto* w : modules) {
                    if (std::abs(w->box.pos.y - self->box.pos.y) < 1.f && w->box.pos.x > self->box.pos.x &&
                        plateBadge(w->model))
                        end = std::min(end, w->box.pos.x);
                }
                r->deselectAll();
                for (auto* w : modules)
                    if (std::abs(w->box.pos.y - self->box.pos.y) < 1.f && w->box.pos.x >= self->box.pos.x &&
                        w->box.pos.x < end)
                        r->select(w);
            }));
            menu->addChild(rack::createSubmenuItem("Jump to", "", [](rack::ui::Menu* sub) {
                auto modules = APP->scene->rack->getModules();
                std::sort(modules.begin(), modules.end(), [](ModuleWidget* a, ModuleWidget* b) {
                    return std::abs(a->box.pos.y - b->box.pos.y) < 1.f ? a->box.pos.x < b->box.pos.x
                                                                       : a->box.pos.y < b->box.pos.y;
                });
                for (auto* w : modules) {
                    const char* badge = plateBadge(w->model);
                    if (!w->module || !badge)
                        continue;
                    auto* data = w->module->dataToJson();
                    const char* label = data ? json_string_value(json_object_get(data, "name")) : nullptr;
                    std::string displayName = (label && *label) ? label : "Untitled";
                    if (data)
                        json_decref(data);
                    const int64_t targetId = w->module->id;
                    sub->addChild(rack::createMenuItem(displayName, badge, [targetId] {
                        if (auto* target = APP->scene->rack->getModule(targetId)) {
                            auto* scroll = APP->scene->rackScroll;
                            const auto view = scroll->box.size.div(scroll->getZoom());
                            scroll->setGridOffset(target->box.pos.minus(rack::app::RACK_OFFSET)
                                                      .minus(rack::math::Vec(15.f, (view.y - kPanelHeight) * .5f))
                                                      .div(rack::app::RACK_GRID_SIZE));
                        }
                    }));
                }
            }));
        }

        menu->addChild(rack::createSubmenuItem("Accent", "", [id](rack::ui::Menu* sub) {
            auto* m = findModule<PlateModule>(id);
            if (!m)
                return;
            auto* field = new PlateTextField(m, true);
            const int colors[] = {-1, 0x20e6c1, 0xe5334b, 0x6491ff, 0xffb18a, 0xffd714, 0x57d9ef, 0xadadaf};
            const char* names[] = {"Default", "Turquoise", "Red", "Blue", "Peach", "Yellow", "Cyan", "Grey"};
            for (int i = 0; i < 8; ++i) {
                const int color = colors[i];
                sub->addChild(rack::createCheckMenuItem(
                    names[i], "",
                    [id, color] {
                        auto* mod = findModule<PlateModule>(id);
                        if (!mod)
                            return false;
                        std::lock_guard<std::mutex> lock(mod->guard);
                        return mod->customAccentHex == color;
                    },
                    [field, color] { field->chooseAccent(color); }));
            }
            sub->addChild(field);
        }));
    }
};

} // namespace ui
} // namespace sc
