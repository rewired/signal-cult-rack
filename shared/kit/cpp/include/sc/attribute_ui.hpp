#pragma once

#include "attributes.hpp"
#include "cv_knob.hpp"
#include <memory>

namespace sc {

inline json_t* attributeToJson(const AttributeMapping& m) {
    return json_pack("{s:i,s:s,s:s,s:b}", "version", 1, "source", m.source.c_str(),
                     "mode", m.mode == MappingMode::Add ? "add" : "modulate",
                     "bipolar", static_cast<int>(m.bipolar));
}

inline AttributeMapping attributeFromJson(json_t* data) {
    const char* source = nullptr;
    const char* mode = nullptr;
    int bipolar = 0;
    if (json_integer_value(json_object_get(data, "version")) != 1 ||
        json_unpack(data, "{s:s,s:s,s:b}", "source", &source, "mode", &mode, "bipolar", &bipolar))
        return {};
    const std::string name(mode);
    if (name != "add" && name != "modulate")
        return {};
    return {source, name == "add" ? MappingMode::Add : MappingMode::Modulate, bipolar != 0};
}

namespace ui {

inline constexpr AccentSpec kAttributeInk{"attribute", "Attribute", makeRgb(255, 130, 217),
                                         makeRgb(170, 17, 118)};

// Owned by the panel. Never consulted by DSP, scene evaluation or serialization.
struct AttributeLayer {
    bool editing = false;
};

struct AttributeSwitch : rack::widget::OpaqueWidget {
    std::shared_ptr<AttributeLayer> layer = std::make_shared<AttributeLayer>();
    std::function<const AccentSpec&()> accentFn;

    AttributeSwitch() { box.size = {80.f, 19.f}; }

    void onButton(const ButtonEvent& e) override {
        if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
            layer->editing = e.pos.x >= box.size.x * .4f;
            e.consume(this);
        }
    }

    void draw(const DrawArgs& args) override {
        auto font = APP->window->uiFont;
        if (!font)
            return;
        auto* vg = args.vg;
        const bool attr = layer->editing;
        const bool dark = rack::settings::preferDarkPanels;
        const auto& ink = attr ? kAttributeInk : (accentFn ? accentFn() : kSignalCultRed);
        const float split = box.size.x * .4f;
        nvgSave(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0, 0, box.size.x, box.size.y, 3.f);
        nvgFillColor(vg, gray(18));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, attr ? split : 1.f, 1.f, (attr ? box.size.x - split : split) - 1.f,
                       box.size.y - 2.f, 2.f);
        nvgFillColor(vg, accentColor(ink, dark));
        nvgFill(vg);
        nvgFontFaceId(vg, font->handle);
        nvgFontSize(vg, 9.f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        const auto selected = gray(dark ? 16 : 250);
        nvgFillColor(vg, attr ? gray(200) : selected);
        nvgText(vg, split / 2, box.size.y / 2, "CV", nullptr);
        nvgFillColor(vg, attr ? selected : gray(200));
        nvgText(vg, (split + box.size.x) / 2, box.size.y / 2, "ATTR", nullptr);
        nvgRestore(vg);
    }
};

struct AttributeBinding {
    std::shared_ptr<AttributeLayer> layer;
    std::function<AttributeMapping()> read;
    std::function<void(const AttributeMapping&)> write;
    std::function<std::vector<AttributeDescriptor>()> sources;

    void menu(rack::ui::Menu* menu) const {
        const auto m = read();
        menu->addChild(new rack::ui::MenuSeparator);
        menu->addChild(rack::createMenuLabel("Attribute"));
        const auto option = [&](const std::string& label, AttributeMapping next) {
            menu->addChild(rack::createMenuItem(label, CHECKMARK(next == m),
                [set = write, next] { set(next); }));
        };
        auto next = m;
        next.source.clear();
        option("None", next);
        for (const auto& source : sources()) {
            next.source = source.id;
            option(source.label, next);
        }
        menu->addChild(new rack::ui::MenuSeparator);
        option("Add", {m.source, MappingMode::Add, m.bipolar});
        option("Modulate CV", {m.source, MappingMode::Modulate, m.bipolar});
        option("Unipolar", {m.source, m.mode, false});
        option("Bipolar", {m.source, m.mode, true});
    }
};

// Accessors must capture stable keys by value. Reads and edits resolve the module again after undo.
template <class Module, class Get, class Set, class Sources>
AttributeBinding bindAttribute(std::shared_ptr<AttributeLayer> layer, Module* module,
                               Get get, Set set, Sources sources) {
    const int64_t id = module ? module->id : -1;
    return {layer,
        [id, get] {
            auto* target = findModule<Module>(id);
            return target ? get(target) : AttributeMapping{};
        },
        [id, get, set](const AttributeMapping& next) {
            if (auto* target = findModule<Module>(id)) {
                const auto before = get(target);
                if (before == next)
                    return;
                set(target, next);
                pushPropertyAction<Module, AttributeMapping>(target, "Change attribute mapping",
                                                             before, next, set);
            }
        },
        [id, sources] {
            auto* target = findModule<Module>(id);
            return target ? sources(target) : std::vector<AttributeDescriptor>{};
        }};
}

// Place on the second label line. The provider formats the normal CV readout.
struct AttributeCaption : rack::widget::OpaqueWidget {
    AttributeBinding binding;
    std::function<std::string()> cvText;
    std::function<float()> amount;

    AttributeCaption(AttributeBinding b, std::function<std::string()> text, std::function<float()> depth)
        : binding(std::move(b)), cvText(std::move(text)), amount(std::move(depth)) {
        box.size = {76.f, 12.f};
    }

    void onButton(const ButtonEvent& e) override {
        if (binding.layer->editing && e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
            binding.menu(rack::createMenu());
            e.consume(this);
        }
    }

    void draw(const DrawArgs& args) override {
        const auto font = APP->window->uiFont;
        if (!font)
            return;
        const auto mapping = binding.read();
        const bool editing = binding.layer->editing;
        const bool dark = rack::settings::preferDarkPanels;
        const auto ink = accentColor(kAttributeInk, dark);
        const float y = box.size.y * .5f;
        auto* vg = args.vg;
        nvgSave(vg);
        nvgFontFaceId(vg, font->handle);
        nvgFontSize(vg, 8.f);
        std::string text;
        float width = box.size.x - 9.f;
        if (editing) {
            const auto schema = binding.sources();
            const int index = resolveAttribute(mapping, schema).column;
            text = index >= 0 ? schema[index].label : (mapping.source.empty() ? "None" : "Missing");
            if (index >= 0) {
                const auto value = rack::string::f("%+.0f%%", amount() * 100.f);
                nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
                nvgFillColor(vg, ink);
                nvgText(vg, box.size.x, y, value.c_str(), nullptr);
            }
            width = box.size.x - 27.f;
        } else {
            text = cvText();
            if (!mapping.source.empty()) {
                const float x = box.size.x - 4.f;
                nvgBeginPath(vg);
                nvgMoveTo(vg, x, y - 3.f);
                nvgLineTo(vg, x + 3.f, y);
                nvgLineTo(vg, x, y + 3.f);
                nvgLineTo(vg, x - 3.f, y);
                nvgClosePath(vg);
                nvgFillColor(vg, ink);
                nvgFill(vg);
            }
        }
        nvgIntersectScissor(vg, 0, 0, width, box.size.y);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, editing ? ink : panelGray(45, 224, dark));
        nvgText(vg, 0, y, text.c_str(), nullptr);
        nvgRestore(vg);
    }
};

// Both ring targets remain registered with Rack for automation and history.
inline CvKnobPairHandle addAttributeKnobPair(
    rack::app::ModuleWidget& panel, rack::math::Vec center, rack::engine::Module* module,
    int baseId, int influenceId, int amountId, const AttributeBinding& binding,
    std::function<CvKnobVisualState()> cvState, std::function<const AccentSpec&()> accent,
    std::function<float()> rawCvOffset, const CvKnobGeometry& geom = {}) {
    auto menu = [binding](rack::ui::Menu* m) { binding.menu(m); };
    auto* amount = rack::createParamCentered<InfluenceRingKnob>(center, module, amountId);
    amount->geom = geom;
    amount->box.size = {geom.size, geom.size};
    amount->box.pos = center.minus(amount->box.size.div(2.f));
    amount->visibleFn = [layer = binding.layer] { return layer->editing; };
    amount->setVisible(amount->visibleFn());
    amount->contextMenuFn = menu;
    amount->accentFn = []() -> const AccentSpec& { return kAttributeInk; };
    amount->stateFn = [cvState, binding, amount, rawCvOffset] {
        auto s = cvState();
        const auto m = binding.read();
        const auto resolved = resolveAttribute(m, binding.sources());
        auto* q = amount->getParamQuantity();
        const float depth = q ? q->getValue() : 0.f;
        const float cv = s.cvConnected ? rawCvOffset() : 0.f;
        s.spanLow = resolved.evaluate(s.baseNorm, cv, 0.f, depth);
        s.spanHigh = resolved.evaluate(s.baseNorm, cv, 1.f, depth);
        s.cvConnected = resolved.column >= 0;
        s.modulated = true;
        s.hideLiveDot = true;
        return s;
    };
    panel.addParam(amount);
    auto pair = addCvKnobPair(panel, center, module, baseId, influenceId, cvState, accent, geom, menu);
    pair.ring->visibleFn = [layer = binding.layer] { return !layer->editing; };
    pair.ring->setVisible(pair.ring->visibleFn());
    pair.attribute = amount;
    return pair;
}

} // namespace ui
} // namespace sc
