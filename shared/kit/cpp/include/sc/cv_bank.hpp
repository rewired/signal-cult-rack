#pragma once

#include "cv_knob.hpp"
#include "layout.hpp"
#include <atomic>
#include <map>
#include <vector>

namespace sc::ui {

// UI-only property. Bit zero denotes the first bank in left-to-right order.
using CvSides = uint32_t;
struct CvBankModule : ModuleBase {
    std::atomic<CvSides> cvRightBanks{0};

    json_t* toJson() override {
        auto* root = ModuleBase::toJson();
        const auto sides = cvRightBanks.load();
        if (sides)
            json_object_set_new(root, "cvRightBanks", json_integer(sides));
        return root;
    }

    void fromJson(json_t* root) override {
        ModuleBase::fromJson(root);
        auto* value = json_object_get(root, "cvRightBanks");
        const auto sides = json_integer_value(value);
        // The first SVG prototype stored its single bank in module data.
        if (!value && json_is_true(json_object_get(json_object_get(root, "data"), "cvInputsRight")))
            cvRightBanks = 1;
        else
            cvRightBanks = sides > 0 && sides <= UINT32_MAX ? CvSides(sides) : 0;
    }

    void selectCvSides(CvSides sides) {
        const auto before = cvRightBanks.exchange(sides);
        pushPropertyAction<CvBankModule, CvSides>(this, "Change CV input position", before, sides,
            [](CvBankModule* target, CvSides value) { target->cvRightBanks = value; });
    }
};

struct CvBankPanel : rack::app::ModuleWidget {
    struct Row {
        rack::app::PortWidget* input;
        std::vector<rack::widget::Widget*> controls;
        float left, right;

        void position(bool swapped) const {
            input->box.pos.x = (swapped ? right : left) - input->box.size.x / 2.f;
            for (auto* part : controls)
                if (part) part->box.pos.x = (swapped ? left : right) - part->box.size.x / 2.f;
        }
    };
    // Registration happens during panel construction. Keep child order, IDs,
    // visibility, hit areas and cable endpoints intact when changing sides.
    std::map<float, std::vector<Row>> cvBanks;
    CvSides applied = 0;
    bool pending = false;

    void registerCvRow(rack::app::PortWidget* input, float knobX,
                       std::initializer_list<rack::widget::Widget*> parts) {
        const float left = input->box.getCenter().x;
        assert(cvBanks.count(left) || cvBanks.size() < 32);
        auto& rows = cvBanks[left];
        rows.push_back({input, parts, left, knobX});
        rows.back().position(false);
        pending = true;
    }

    void registerCvRow(rack::app::PortWidget* input, float knobX, CvKnobPairHandle pair) {
        registerCvRow(input, knobX, {pair.ring, pair.center, pair.attribute});
    }

    void step() override {
        if (!cvBanks.empty() && module) {
            if (auto* bankModule = dynamic_cast<CvBankModule*>(module)) {
                const auto sides = bankModule->cvRightBanks.load();
                if (pending || sides != applied) {
                    CvSides bit = 1;
                    for (const auto& bank : cvBanks) {
                        for (const auto& row : bank.second) row.position(sides & bit);
                        bit <<= 1;
                    }
                    applied = sides;
                    pending = false;
                }
            }
        }
        ModuleWidget::step();
    }

    CvSides optimizedSides(rack::app::RackWidget* view, CvSides current) const {
        CvSides bit = 1;
        for (const auto& bank : cvBanks) {
            int balance = 0;
            for (const auto& row : bank.second) {
                const float mid = row.input->parent->getRelativeOffset({(row.left + row.right) / 2.f, 0.f}, view).x;
                for (auto* cable : view->getCompleteCablesOnPort(row.input)) {
                    auto* source = cable->outputPort;
                    const float x = source->getRelativeOffset(source->box.size.div(2.f), view).x;
                    balance += (x > mid) - (x < mid);
                }
            }
            if (balance > 0) current |= bit;
            if (balance < 0) current &= ~bit;
            bit <<= 1;
        }
        return current;
    }

    static void choices(rack::ui::Menu* menu, int64_t id, CvSides mask) {
        for (bool right : {false, true}) {
            const CvSides choice = right ? mask : 0;
            menu->addChild(rack::createCheckMenuItem(right ? "Right" : "Left", "",
                [id, mask, choice] {
                    auto* m = findModule<CvBankModule>(id);
                    return m && (m->cvRightBanks.load() & mask) == choice;
                },
                [id, mask, choice] {
                    if (auto* m = findModule<CvBankModule>(id))
                        m->selectCvSides((m->cvRightBanks.load() & ~mask) | choice);
                }));
        }
    }

    void appendContextMenu(rack::ui::Menu* menu) override {
        ModuleWidget::appendContextMenu(menu);
        if (!module || cvBanks.empty()) return;
        const auto id = module->id;
        const auto count = std::min<size_t>(cvBanks.size(), 32);
        menu->addChild(new rack::ui::MenuSeparator);
        menu->addChild(rack::createSubmenuItem("CV input position", "", [id, count](rack::ui::Menu* sub) {
            choices(sub, id, count == 32 ? UINT32_MAX : (UINT32_MAX >> (32 - count)));
            if (count > 1) {
                sub->addChild(new rack::ui::MenuSeparator);
                for (size_t i = 0; i < count; ++i) {
                    sub->addChild(rack::createSubmenuItem("Bank " + std::to_string(i + 1), "",
                        [id, i](rack::ui::Menu* bank) { choices(bank, id, CvSides(1) << i); }));
                }
            }
            sub->addChild(new rack::ui::MenuSeparator);
            sub->addChild(rack::createMenuItem("Optimize for connected cables", "", [id] {
                auto* m = findModule<CvBankModule>(id);
                if (!m) return;
                auto* view = APP->scene->rack;
                if (auto* panel = dynamic_cast<CvBankPanel*>(view->getModule(id)))
                    m->selectCvSides(panel->optimizedSides(view, m->cvRightBanks.load()));
            }));
        }));
    }
};

} // namespace sc::ui
