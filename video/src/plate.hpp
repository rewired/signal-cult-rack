#pragma once

#include <sc/ui.hpp>
#include <rack.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <string>

namespace {
namespace videoPlates {
using namespace rack;

static const char* collectionBadge(const rack::plugin::Model* model) {
#ifdef SC_COMBINED
    return sc::ui::plateBadge(model);
#else
    if (!model || !model->plugin || model->slug != "Plate" ||
        !sc::ui::isSignalCultPlatePlugin(model->plugin->slug))
        return nullptr;
    return sc::ui::platePluginBadge(model->plugin->slug);
#endif
}

struct Plate : sc::WithPortLanes<sc::PlateModule, video::VideoPorts> {
    bool enabled = true;

    Plate() {
        config(0, 1, 0, 0);
        configInput(0, "Video");
    }

    json_t* dataToJson() override {
        auto* data = sc::PlateModule::dataToJson();
        std::lock_guard<std::mutex> lock(guard);
        json_object_set_new(data, "preview", json_boolean(enabled));
        return data;
    }

    void dataFromJson(json_t* data) override {
        sc::PlateModule::dataFromJson(data);
        if (!data)
            return;
        {
            std::lock_guard<std::mutex> lock(guard);
            enabled = !json_is_false(json_object_get(data, "preview"));
        }
        bumpUiRevision();
    }
};

struct Face : widget::TransparentWidget {
    Plate* plate = nullptr;
    sc::ui::PlateStrips strips;
    float height = 0.f;
    std::shared_ptr<window::Svg> logos[2];

    explicit Face(Plate* p) : plate(p) {
        box.size = Vec(120.f, sc::ui::kPanelHeight);
        logos[0] = window::Svg::load(asset::plugin(video::pluginInstance, "res/brand/signal-cult-light.svg"));
        logos[1] = window::Svg::load(asset::plugin(video::pluginInstance, "res/brand/signal-cult-dark.svg"));
    }

    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        const bool dark = settings::preferDarkPanels;
        auto fill = [&](float x, float y, float w, float h, float r, int color) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y, w, h, r);
            nvgFillColor(vg, sc::rgbHex(color));
            nvgFill(vg);
        };

        auto* mark = logos[dark ? 1 : 0].get();
        if (mark && mark->getSize().y > 0.f) {
            const float side = 30.f;
            const float renderedW = side * (mark->getSize().x / mark->getSize().y);
            sc::ui::drawSignet(vg, *mark, Vec((120.f - renderedW) * 0.5f, 6.f), side);
        }

        int plateAccent = -1;
        int plateSize = 0;
        std::string text = "LABYRINTH";
        if (plate) {
            std::lock_guard<std::mutex> lock(plate->guard);
            plateAccent = plate->customAccentHex;
            plateSize = plate->fontSize;
            text = plate->name;
        }

        const int accent = plateAccent >= 0 ? plateAccent : (dark ? 0xc8102e : 0xe5334b);
        const float cx = 60.f;
        const float top = height > 0.f ? 56.f + height : 46.f;
        const float bottom = 301.f;
        const bool horizontal = bottom - top < 120.f;
        const float inset = 10.f;

        if (height > 0.f)
            fill(6.f, 46.f, 108.f, height + 4.f, sc::ui::kCardRadius, 0x10100e);
        fill(6.f, top, 120.f - 12.f, bottom - top, sc::ui::kCardRadius, dark ? 0xf3f3f0 : 0x242425);
        strips.horizontal(cx, top + inset, bottom - inset, sc::rgbHex(accent));
        strips.draw(vg);

        const auto font = APP->window->loadFont(sc::ui::brandTitleFontPath(video::pluginInstance));
        const auto& activeFont = font ? font : APP->window->uiFont;
        if (!activeFont)
            return;

        nvgSave(vg);
        nvgFontFaceId(vg, activeFont->handle);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, sc::rgbHex(dark ? 0xefefed : 0x252525));
        nvgFontSize(vg, 10.f);
        nvgText(vg, cx, 368.f, "plate", nullptr);
        nvgText(vg, cx, 313.f, "IN", nullptr);

        for (char& c : text)
            if (c >= 'a' && c <= 'z')
                c = static_cast<char>(c - 32);

        nvgTranslate(vg, cx, (top + bottom) * 0.5f);
        if (!horizontal)
            nvgRotate(vg, -1.5707963f);
        nvgFillColor(vg, sc::rgbHex(dark ? 0x252525 : 0xefefed));
        const float size = plateSize ? float(plateSize) : (horizontal ? 15.f : (height > 0.f ? 23.f : 26.f));
        nvgFontSize(vg, size);
        nvgTextLetterSpacing(vg, size * 0.045f);
        const float available = horizontal ? 120.f - 22.f : bottom - top - 2.f * inset - 16.f;
        const float width = nvgTextBounds(vg, 0.f, 0.f, text.c_str(), nullptr, nullptr);
        if (width > available && width > 0.f)
            nvgScale(vg, available / width, available / width);
        nvgText(vg, 0.f, 0.f, text.c_str(), nullptr);
        nvgRestore(vg);
    }
};

struct Panel : ModuleWidget {
    sc::ui::ThemeFramebuffer* fb = nullptr;
    Face* face = nullptr;
    video::Preview* preview = nullptr;

    explicit Panel(Plate* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(video::pluginInstance, "res/Plate.svg"),
                             asset::plugin(video::pluginInstance, "res/Plate-dark.svg")));
        fb = new sc::ui::ThemeFramebuffer;
        fb->box.size = box.size;
        fb->revisionSource = m ? &m->uiRevision : nullptr;
        face = new Face(m);
        fb->addChild(face);
        addChild(fb);
        sc::ui::addPanelScrews(*this, m);

        auto* input = createInputCentered<video::VideoPort>(Vec(60.f, 334.f), m, 0);
        addInput(input);
        preview = new video::Preview;
        preview->input = input;
        addChild(preview);
    }

    void drawLayer(const DrawArgs& args, int layer) override {
        ModuleWidget::drawLayer(args, layer);
        if (layer == 1)
            face->strips.draw(args.vg, true);
    }

    void onDoubleClick(const DoubleClickEvent& e) override {
        if (!face || !face->plate)
            return;
        const float y = APP->scene->rack->getMousePos().y - box.pos.y;
        if (face->height > 0.f && y >= 46.f && y < 50.f + face->height) {
            if (!APP->scene->getFirstDescendantOfType<video::FullscreenPreview>()) {
                auto* overlay = new video::FullscreenPreview(module->id);
                APP->scene->addChild(overlay);
                APP->event->setSelectedWidget(overlay);
                APP->window->setFullScreen(true);
            }
            e.consume(this);
            return;
        }
        auto* menu = createMenu();
        menu->addChild(new sc::ui::PlateTextField(face->plate, false, true));
        e.consume(this);
    }

    void step() override {
        auto* p = face ? face->plate : nullptr;
        bool previewEnabled = true;
        if (p) {
            std::lock_guard<std::mutex> lock(p->guard);
            previewEnabled = p->enabled;
        }
        const bool active = p && previewEnabled && !p->isBypassed() && p->inputs[0].isConnected();
        const auto size = preview->frame.texture.size;
        const float h = active && preview->frame.texture.id && size.width > 0 && size.height > 0
                            ? math::clamp(104.f * size.height / size.width, 8.f, 185.f)
                            : 58.5f;
        const float nextHeight = active || !p ? h : 0.f;
        if (face && std::abs(nextHeight - face->height) > 0.05f) {
            face->height = nextHeight;
            if (fb)
                fb->dirty = true;
        }
        preview->visible = active;
        preview->box = math::Rect(Vec(8.f, 48.f), Vec(104.f, h));
        ModuleWidget::step();
    }

    void appendContextMenu(ui::Menu* menu) override {
        auto* p = face ? face->plate : nullptr;
        if (!p)
            return;
        const int64_t id = p->id;
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel("Row name"));
        menu->addChild(new sc::ui::PlateTextField(p));
        menu->addChild(createSubmenuItem("Font size", "", [id](ui::Menu* sub) {
            for (int size : {0, 12, 16, 20, 24, 28, 32}) {
                sub->addChild(createCheckMenuItem(
                    size ? std::to_string(size) : "Auto", "",
                    [id, size] {
                        auto* m = sc::findModule<Plate>(id);
                        if (!m)
                            return false;
                        std::lock_guard<std::mutex> lock(m->guard);
                        return m->fontSize == size;
                    },
                    [id, size] {
                        if (auto* m = sc::findModule<Plate>(id)) {
                            int before = 0;
                            {
                                std::lock_guard<std::mutex> lock(m->guard);
                                before = m->fontSize;
                                m->fontSize = size;
                            }
                            m->bumpUiRevision();
                            sc::pushPropertyAction<Plate, int>(
                                m, "change plate size", before, size, [](Plate* target, const int& val) {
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
        menu->addChild(createMenuItem("Select row", "", [id] {
            auto* r = APP->scene->rack;
            auto* self = r->getModule(id);
            if (!self)
                return;
            auto modules = r->getModules();
            float end = std::numeric_limits<float>::max();
            for (auto* w : modules) {
                if (std::abs(w->box.pos.y - self->box.pos.y) < 1.f && w->box.pos.x > self->box.pos.x && collectionBadge(w->model))
                    end = std::min(end, w->box.pos.x);
            }
            r->deselectAll();
            for (auto* w : modules)
                if (std::abs(w->box.pos.y - self->box.pos.y) < 1.f && w->box.pos.x >= self->box.pos.x &&
                    w->box.pos.x < end)
                    r->select(w);
        }));
        menu->addChild(createSubmenuItem("Jump to", "", [](ui::Menu* sub) {
            auto modules = APP->scene->rack->getModules();
            std::sort(modules.begin(), modules.end(), [](ModuleWidget* a, ModuleWidget* b) {
                return std::abs(a->box.pos.y - b->box.pos.y) < 1.f ? a->box.pos.x < b->box.pos.x
                                                                   : a->box.pos.y < b->box.pos.y;
            });
            for (auto* w : modules) {
                const char* badge = collectionBadge(w->model);
                if (!w->module || !badge)
                    continue;
                auto* data = w->module->dataToJson();
                const char* label = data ? json_string_value(json_object_get(data, "name")) : nullptr;
                std::string name = (label && *label) ? label : "Untitled";
                if (data)
                    json_decref(data);
                const int64_t targetId = w->module->id;
                sub->addChild(createMenuItem(name, badge, [targetId] {
                    if (auto* target = APP->scene->rack->getModule(targetId)) {
                        auto* scroll = APP->scene->rackScroll;
                        const auto view = scroll->box.size.div(scroll->getZoom());
                        scroll->setGridOffset(target->box.pos.minus(app::RACK_OFFSET)
                                                  .minus(Vec(15.f, (view.y - sc::ui::kPanelHeight) * 0.5f))
                                                  .div(app::RACK_GRID_SIZE));
                    }
                }));
            }
        }));
        menu->addChild(createCheckMenuItem(
            "Preview", "",
            [id] {
                auto* m = sc::findModule<Plate>(id);
                if (!m)
                    return true;
                std::lock_guard<std::mutex> lock(m->guard);
                return m->enabled;
            },
            [id] {
                if (auto* m = sc::findModule<Plate>(id)) {
                    bool before = true;
                    bool after = false;
                    {
                        std::lock_guard<std::mutex> lock(m->guard);
                        before = m->enabled;
                        after = !before;
                        m->enabled = after;
                    }
                    m->bumpUiRevision();
                    sc::pushPropertyAction<Plate, bool>(
                        m, "toggle plate preview", before, after, [](Plate* target, const bool& val) {
                            {
                                std::lock_guard<std::mutex> lock(target->guard);
                                target->enabled = val;
                            }
                            target->bumpUiRevision();
                        });
                }
            }));
        menu->addChild(createSubmenuItem("Accent", "", [id](ui::Menu* sub) {
            auto* m = sc::findModule<Plate>(id);
            if (!m)
                return;
            auto* field = new sc::ui::PlateTextField(m, true);
            const int colors[] = {-1, 0x20e6c1, 0xe5334b, 0x6491ff, 0xffb18a, 0xffd714, 0x57d9ef, 0xadadaf};
            const char* names[] = {"Default", "Turquoise", "Red", "Blue", "Peach", "Yellow", "Cyan", "Grey"};
            for (int i = 0; i < 8; ++i) {
                const int color = colors[i];
                sub->addChild(createCheckMenuItem(
                    names[i], "",
                    [id, color] {
                        auto* mod = sc::findModule<Plate>(id);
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

} // namespace videoPlates
} // namespace
