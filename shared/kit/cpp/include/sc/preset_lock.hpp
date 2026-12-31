#pragma once
#include <rack.hpp>
#include <atomic>

namespace sc {
// Base provides a cv array with one atomic locked flag per control.
// The DSP must bypass modulation when its control is locked.
template <class Base> struct PresetCvModule : Base {
    void setPresetControl(int param, float value, int control) {
        if (!this->cv[control].locked.load(std::memory_order_relaxed))
            this->getParamQuantity(param)->setValue(value);
    }

    json_t* dataToJson() override {
        auto* root = Base::dataToJson();
        auto* locks = json_array();
        for (size_t i = 0; i < this->cv.size(); ++i) {
            if (this->cv[i].locked.load(std::memory_order_relaxed))
                json_array_append_new(locks, json_integer(i));
        }
        json_object_set_new(root, "presetLocks", locks);
        return root;
    }

    void clearLocks() {
        for (auto& control : this->cv)
            control.locked.store(false, std::memory_order_relaxed);
    }

    void dataFromJson(json_t* root) override {
        Base::dataFromJson(root);
        clearLocks();
        const auto* locks = json_object_get(root, "presetLocks");
        for (size_t i = 0; i < json_array_size(locks); ++i) {
            auto* value = json_array_get(locks, i);
            const auto index = json_integer_value(value);
            if (json_is_integer(value) && index >= 0 && static_cast<size_t>(index) < this->cv.size())
                this->cv[index].locked.store(true, std::memory_order_relaxed);
        }
    }

    void onReset(const rack::engine::Module::ResetEvent& event) override {
        Base::onReset(event);
        clearLocks();
    }
};

namespace ui {
template <class KnobBase> struct LockableCvKnob : KnobBase {
    virtual std::atomic<bool>* presetLock() const = 0;
    using KnobBase::getParamQuantity;
    using KnobBase::module;
    using KnobBase::paramId;
    static constexpr const char* lockShortcut = "Shift+Right-click";

    static LockableCvKnob* findKnob(int64_t moduleId, int pid) {
        if (moduleId < 0 || pid < 0 || !APP || !APP->scene || !APP->scene->rack)
            return nullptr;
        auto* panel = APP->scene->rack->getModule(moduleId);
        return panel ? dynamic_cast<LockableCvKnob*>(panel->getParam(pid)) : nullptr;
    }

    struct LockChange : rack::history::ModuleAction {
        int paramId = -1;
        bool locked = false;

        void set(bool value) {
            auto* knob = findKnob(moduleId, paramId);
            if (knob && knob->presetLock())
                knob->presetLock()->store(value, std::memory_order_relaxed);
        }

        void undo() override { set(!locked); }
        void redo() override { set(locked); }
    };

    bool isLocked() const { return presetLock() && presetLock()->load(std::memory_order_relaxed); }

    void toggleLock() {
        auto* lockFlag = presetLock();
        if (!module || !lockFlag)
            return;
        const bool lock = !isLocked();
        lockFlag->store(lock, std::memory_order_relaxed);
        auto* change = new LockChange;
        change->name = lock ? "lock parameter against presets and CV" : "unlock parameter";
        change->moduleId = module->id;
        change->paramId = paramId;
        change->locked = lock;
        APP->history->push(change);
    }

    void onButton(const typename KnobBase::ButtonEvent& event) override {
        if (presetLock() && event.button == GLFW_MOUSE_BUTTON_RIGHT && event.action == GLFW_PRESS &&
            (event.mods & RACK_MOD_MASK) == RACK_MOD_SHIFT) {
            toggleLock();
            event.consume(nullptr);
            return;
        }
        if (isLocked()) {
            if (event.button == GLFW_MOUSE_BUTTON_RIGHT && event.action == GLFW_PRESS) {
                auto* menu = rack::createMenu();
                if (auto* quantity = getParamQuantity())
                    menu->addChild(rack::createMenuLabel(quantity->getLabel() + ": " +
                                                         quantity->getDisplayValueString() +
                                                         quantity->getUnit()));
                menu->addChild(rack::createMenuLabel("LOCKED"));
                const int64_t mid = module ? module->id : -1;
                const int pid = paramId;
                menu->addChild(rack::createMenuItem("Unlock parameter", lockShortcut, [mid, pid] {
                    if (auto* knob = findKnob(mid, pid))
                        knob->toggleLock();
                }));
            }
            event.consume(nullptr);
            return;
        }
        KnobBase::onButton(event);
    }

    void onDoubleClick(const typename KnobBase::DoubleClickEvent& event) override {
        if (isLocked())
            event.consume(nullptr);
        else
            KnobBase::onDoubleClick(event);
    }

    void onHoverScroll(const typename KnobBase::HoverScrollEvent& event) override {
        if (isLocked())
            event.consume(nullptr);
        else
            KnobBase::onHoverScroll(event);
    }

    void onDragMove(const typename KnobBase::DragMoveEvent& event) override {
        if (!isLocked())
            KnobBase::onDragMove(event);
    }

    void onAction(const typename KnobBase::ActionEvent& event) override {
        if (!isLocked())
            KnobBase::onAction(event);
    }

    void appendContextMenu(rack::ui::Menu* menu) override {
        KnobBase::appendContextMenu(menu);
        if (presetLock()) {
            const int64_t mid = module ? module->id : -1;
            const int pid = paramId;
            menu->addChild(rack::createCheckMenuItem(
                "Lock against presets and CV", lockShortcut,
                [mid, pid] {
                    auto* knob = findKnob(mid, pid);
                    return knob && knob->isLocked();
                },
                [mid, pid] {
                    if (auto* knob = findKnob(mid, pid))
                        knob->toggleLock();
                }));
        }
    }
};
} // namespace ui
} // namespace sc
