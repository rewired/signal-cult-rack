#pragma once
#include "../shared/plugin.hpp"
#include <sc/ui.hpp>

namespace nixie {
using namespace rack;
inline Model *mainModel = nullptr, *gateModel = nullptr;

struct GatePacket {
    int64_t frame = -1, source = -1;
    unsigned patched = 0, high = 0;
    static constexpr unsigned numbers = 0x3ff, point = 1u << 10;
};

inline bool adjacent(engine::Module* m, Model* model) {
    return model && m && m->model == model && !m->isBypassed();
}

struct Overdrive : sc::ModuleBase {
    sc::SchmittGate gates[11];
    std::atomic<bool> linked{false};
    Overdrive() {
        config(0, 11, 0, 11);
        setDefaultAccent(sc::ProductId::Audio);
        for (int i = 0; i < 11; ++i) {
            std::string label = i == 10 ? "Decimal point" : "Digit " + std::to_string(i);
            configInput(i, label + " gate");
            configLight(i, label + " gate high");
        }
    }
    void clearGates() {
        for (int i = 0; i < 11; ++i) {
            gates[i].reset();
            lights[i].setBrightness(0);
        }
        linked = false;
    }
    void onBypass(const BypassEvent&) override { clearGates(); }
    void onReset(const ResetEvent& e) override {
        ModuleBase::onReset(e);
        clearGates();
    }
    void process(const ProcessArgs& args) override {
        GatePacket packet{args.frame, id};
        for (int i = 0; i < 11; ++i) {
            if (inputs[i].isConnected())
                packet.patched |= 1u << i;
            float v = inputs[i].getVoltage();
            gates[i].process(inputs[i].isConnected() && std::isfinite(v) ? v : 0.f);
            bool high = gates[i].isHigh();
            if (high)
                packet.high |= 1u << i;
            lights[i].setBrightnessSmooth(high ? 1.f : 0.f, args.sampleTime);
        }
        auto* host = rightExpander.module;
        bool link = adjacent(host, mainModel);
        linked.store(link, std::memory_order_relaxed);
        if (!link)
            return;
        auto& sink = host->leftExpander;
        *static_cast<GatePacket*>(sink.producerMessage) = packet;
        sink.requestMessageFlip();
    }
};

struct OverdrivePanel : sc::ui::PanelBase {
    explicit OverdrivePanel(Overdrive* m) {
        setModule(m);
        initPanel(pluginInstance, "res/NixieOverdrive.svg", "res/NixieOverdrive-dark.svg", m,
                  "cathode overdrive", 10, 141, true, "SIGNAL CULT AUDIO");
        sc::ui::addDockLight(*this, m ? &m->linked : nullptr, false);
        auto* chrome = new sc::ui::ThemeFramebuffer;
        chrome->box.size = box.size;
        addChild(chrome);
        using Card = sc::ui::SectionCard;
        chrome->addChild(new Card({12, 47}, {126, 248}, Card::Kind::Input, 5));
        chrome->addChild(new Card({12, 299}, {126, 49}, Card::Kind::Input));
        for (int i = 0; i < 11; ++i) {
            float x = 31.f + 63.f * (i % 2);
            float y = i == 10 ? 323.5f : 71.8f + 49.6f * (i / 2);
            addInput(createInputCentered<sc::ui::InputPort>({x, y}, m, i));
            chrome->addChild(new sc::ui::Caption({x + 14, y - 9}, {i == 10 ? 68.f : 16.f, 18},
                                                 i == 10 ? "POINT" : std::to_string(i),
                                                 i == 10 ? 10.f : 13.f));
            addChild(createLightCentered<SmallLight<GreenLight>>({x + (i == 10 ? 96.f : 36.f), y}, m, i));
        }
    }
};
} // namespace nixie
