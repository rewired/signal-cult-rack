#pragma once

#include "palette.hpp"

#include <rack.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <random>
#include <string>

namespace sc {

inline constexpr float kFullRotation = 6.28318530718f;
inline constexpr float kTriggerLowThreshold = 0.1f;
inline constexpr float kTriggerHighThreshold = 1.0f;

using ScrewAngles = std::array<float, 4>;

inline ScrewAngles randomScrewAngles() {
    static thread_local std::mt19937 generator(std::random_device{}());
    std::uniform_real_distribution<float> distribution(0.f, kFullRotation);
    ScrewAngles angles{};
    for (auto& angle : angles)
        angle = distribution(generator);
    return angles;
}

inline size_t randomAccentIndex() {
    static thread_local std::mt19937 generator(std::random_device{}());
    return std::uniform_int_distribution<size_t>(0, kAccentColors.size() - 1)(generator);
}

// Standardized Signal Cult Schmitt trigger (0.1 V low / 1.0 V high).
struct SchmittGate {
    rack::dsp::SchmittTrigger trigger;

    void reset() { trigger.reset(); }
    bool isHigh() const { return trigger.s == rack::dsp::SchmittTrigger::HIGH; }
    bool process(float voltage) {
        return trigger.process(voltage, kTriggerLowThreshold, kTriggerHighThreshold);
    }
    bool process(rack::engine::Input& input) {
        return input.isConnected() ? process(input.getVoltage()) : false;
    }
};

// Safe engine lookup by moduleId for async menu lambdas and undo actions.
template <typename ModuleT = rack::engine::Module>
inline ModuleT* findModule(int64_t moduleId) {
    if (moduleId < 0 || !APP || !APP->engine)
        return nullptr;
    return dynamic_cast<ModuleT*>(APP->engine->getModule(moduleId));
}

// Generic undo/redo ModuleAction resolving the target safely by moduleId.
template <typename ModuleT, typename ValueT>
struct PropertyAction : rack::history::ModuleAction {
    ValueT before{};
    ValueT after{};
    std::function<void(ModuleT*, const ValueT&)> applyFn;

    void undo() override {
        if (auto* target = findModule<ModuleT>(moduleId))
            applyFn(target, before);
    }

    void redo() override {
        if (auto* target = findModule<ModuleT>(moduleId))
            applyFn(target, after);
    }
};

template <typename ModuleT, typename ValueT>
inline void pushPropertyAction(ModuleT* target, const std::string& label, const ValueT& before,
                               const ValueT& after, std::function<void(ModuleT*, const ValueT&)> applyFn) {
    if (!target || before == after || !APP || !APP->history)
        return;
    auto* action = new PropertyAction<ModuleT, ValueT>;
    action->name = label;
    action->moduleId = target->id;
    action->before = before;
    action->after = after;
    action->applyFn = std::move(applyFn);
    APP->history->push(action);
}

// Canonical Signal Cult Module base:
// - Stores unique screw slot angles in [0, 2*pi] under top-level "screwAngles".
// - Restores saved angles only when savedId == id (duplicating/pasting gets fresh angles).
// - Optionally manages a canonical accent color index serialized under "accent" string ID.
struct ModuleBase : rack::engine::Module {
    ScrewAngles screwAngles = randomScrewAngles();
    std::atomic<size_t> accentIndex{4};
    std::atomic<uint32_t> uiRevision{1};
    bool hasSelectableAccent = false;

    void setDefaultAccent(ProductId product) {
        accentIndex.store(defaultAccentIndex(product), std::memory_order_relaxed);
    }

    void setAccentIndex(size_t index) {
        accentIndex.store(index % kAccentColors.size(), std::memory_order_relaxed);
        uiRevision.fetch_add(1, std::memory_order_release);
    }

    size_t getAccentIndex() const {
        return accentIndex.load(std::memory_order_relaxed) % kAccentColors.size();
    }

    const AccentSpec& getAccentSpec() const { return kAccentColors[getAccentIndex()]; }

    void bumpUiRevision() { uiRevision.fetch_add(1, std::memory_order_release); }

    json_t* toJson() override {
        auto* root = rack::engine::Module::toJson();
        auto* angles = json_array();
        for (const float angle : screwAngles)
            json_array_append_new(angles, json_real(angle));
        json_object_set_new(root, "screwAngles", angles);
        return root;
    }

    void fromJson(json_t* root) override {
        const bool creating = id < 0;
        rack::engine::Module::fromJson(root);
        if (!creating || !root)
            return;

        // Rack strips module IDs when it duplicates or pastes a module.
        auto* savedId = json_object_get(root, "id");
        auto* angles = json_object_get(root, "screwAngles");
        if (!json_is_integer(savedId) || id < 0 || json_integer_value(savedId) != id ||
            json_array_size(angles) != screwAngles.size())
            return;

        ScrewAngles restored{};
        for (size_t i = 0; i < restored.size(); ++i) {
            const auto* entry = json_array_get(angles, i);
            const double angle = json_number_value(entry);
            if (!json_is_number(entry) || !(angle >= 0. && angle <= kFullRotation))
                return;
            restored[i] = static_cast<float>(angle);
        }
        screwAngles = restored;
    }

    // Call from subclass dataToJson/dataFromJson when using canonical accent storage.
    void writeAccentToJson(json_t* data) const {
        if (!data || !hasSelectableAccent)
            return;
        json_object_set_new(data, "accent", json_string(kAccentColors[getAccentIndex()].id));
    }

    bool readAccentFromJson(json_t* data) {
        if (!data || !hasSelectableAccent)
            return false;
        const char* idStr = json_string_value(json_object_get(data, "accent"));
        const int idx = findAccentIndexById(idStr);
        if (idx < 0)
            return false;
        setAccentIndex(static_cast<size_t>(idx));
        return true;
    }

    json_t* dataToJson() override {
        auto* data = json_object();
        writeAccentToJson(data);
        return data;
    }

    void dataFromJson(json_t* data) override { readAccentFromJson(data); }
};

inline void addAccentMenu(rack::ui::Menu* menu, ModuleBase* module,
                          const std::string& actionName = "change accent color") {
    if (!menu || !module || !module->hasSelectableAccent)
        return;
    const int64_t moduleId = module->id;
    menu->addChild(rack::createSubmenuItem(
        "Accent color", module->getAccentSpec().name, [moduleId, actionName](rack::ui::Menu* choices) {
            for (size_t i = 0; i < kAccentColors.size(); ++i) {
                choices->addChild(rack::createCheckMenuItem(
                    kAccentColors[i].name, "",
                    [moduleId, i] {
                        auto* target = findModule<ModuleBase>(moduleId);
                        return target && target->getAccentIndex() == i;
                    },
                    [moduleId, i, actionName] {
                        auto* target = findModule<ModuleBase>(moduleId);
                        if (!target)
                            return;
                        const size_t previous = target->getAccentIndex();
                        if (previous == i)
                            return;
                        target->setAccentIndex(i);
                        pushPropertyAction<ModuleBase, size_t>(
                            target, actionName, previous, i,
                            [](ModuleBase* m, const size_t& val) { m->setAccentIndex(val); });
                    }));
            }
        }));
}

} // namespace sc
