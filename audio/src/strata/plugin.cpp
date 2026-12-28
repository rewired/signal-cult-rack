#include "../shared/plugin.hpp"
#include "engine.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>

namespace strata {
using namespace rack;

#include "plot.hpp"

struct Strata : sc::ui::CvBankModule {
    enum { Tune, Scan, Shear, Bend, Beat, Count };
    enum { Pitch = Count, Source, Hold };
    static constexpr const char* names[] = {"Tune", "Scan", "Shear", "Bend", "Beat"};
    static constexpr float defaults[] = {0.5f, 0.f, 0.5f, 0.08f, 0.32f};
    Engine voice;
    Meter meter;
    std::array<float, Count> controls{};
    sc::SchmittGate latch;

    Strata() {
        setDefaultAccent(sc::ProductId::Audio);
        config(Count * 2, Count + 3, 2);
        for (int i = 0; i < Count; ++i) {
            std::string name = names[i];
            if (i == Tune)
                configParam(i, 0, 1, defaults[i], name, " st", 0, 96, -48);
            else if (i == Scan || i == Shear)
                configParam(i, 0, 1, defaults[i], name, " s", 0, i == Scan ? 4 : 8, i == Scan ? 0 : -4);
            else
                configParam(i, 0, 1, defaults[i], name, "%", 0, 100);
            configParam(Count + i, -1, 1, 0, name + " Influence", "%", 0, 100);
            configInput(i, name + " CV");
        }
        configInput(Pitch, "Pitch (1 V/oct)");
        configInput(Source, "Spectral source");
        configInput(Hold, "Hold spectral history (gate)");
        configOutput(0, "Left");
        configOutput(1, "Right");
    }

    float voltage(int i) {
        float v = inputs[i].getVoltage();
        return std::isfinite(v) ? v : 0.f;
    }
    sc::ui::CvModResult mod(int i) {
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[Count + i].getValue(), voltage(i),
                                            -10, 10, false);
    }
    void onReset(const ResetEvent& e) override {
        CvBankModule::onReset(e);
        voice = Engine{};
        latch.reset();
    }
    void process(const ProcessArgs& args) override {
        latch.process(voltage(Hold));
        if (voice.control == 0 || voice.rate != args.sampleRate) {
            for (int i = 0; i < Count; ++i)
                controls[i] = mod(i).liveNorm;
            controls[Tune] = voltage(Pitch) + 8 * controls[Tune] - 4;
        }
        auto pair = voice.process(args.sampleRate, voltage(Source), inputs[Source].isConnected(),
                                  latch.isHigh(), controls[Tune], controls[Scan], 2 * controls[Shear] - 1,
                                  controls[Bend], controls[Beat]);
        meter.push(voice, pair, latch.isHigh(), controls[Scan], 2 * controls[Shear] - 1, controls[Bend],
                   controls[Beat]);
        outputs[0].setVoltage(pair.left);
        outputs[1].setVoltage(pair.right);
    }
};

struct Panel : sc::ui::CvBankPanel {
    explicit Panel(Strata* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Strata.svg"),
                             asset::plugin(pluginInstance, "res/Strata-dark.svg")));
        sc::ui::addPanelScrews(*this, m);
        sc::ui::addPanelBrand(*this, pluginInstance, "Strata", 13);
        auto chrome = new sc::ui::ThemeFramebuffer;
        chrome->box.size = box.size;
        addChild(chrome);
        using Card = sc::ui::SectionCard;
        chrome->addChild(new Card({6, 46}, {110, 112}, Card::Kind::Input));
        chrome->addChild(new Card({6, 162}, {110, 188}, Card::Kind::Input));
        chrome->addChild(new Card({122, 276}, {172, 74}, Card::Kind::Output));
        auto label = [&](float x, float y, std::string s, bool out = false) {
            chrome->addChild(new sc::ui::Caption({x - 24, y - 5}, {48, 10}, s, 8.5f, out));
        };
        auto plot = std::make_shared<Plot>();
        auto screen = new sc::ui::PassiveDisplay;
        screen->box = {{121, 46}, {174, 224}};
        screen->plot = [m, plot](NVGcontext* vg, math::Vec) { plot->draw(vg, m ? &m->meter : nullptr); };
        addChild(screen);
        auto levels = new sc::ui::PassiveDisplay;
        levels->box = {{130, 284}, {102, 58}};
        levels->plot = [plot](NVGcontext* vg, math::Vec) {
            for (int ch = 0; ch < 2; ch++) {
                for (int j = 0; j < 18; j++) {
                    auto c = sc::displayAccent(sc::productAccent(sc::ProductId::Audio));
                    if (plot->data.peak[ch] * 3.6f <= j)
                        c = sc::surfacePalette(true).divider;
                    nvgBeginPath(vg);
                    nvgRect(vg, 7 + j * 5, 6 + ch * 38, 3, 8);
                    nvgFillColor(vg, c);
                    nvgFill(vg);
                }
            }
        };
        addChild(levels);
        for (int i = 0; i < 3; i++) {
            float y = 66 + 38 * i;
            label(76, y, i == 0 ? "V/OCT" : i == 1 ? "IN" : "HOLD");
            addInput(createInputCentered<sc::ui::InputPort>({25, y}, m, Strata::Pitch + i));
        }
        for (int i = 0; i < 2; ++i) {
            float y = 294 + 38 * i;
            label(248, y, i ? "R" : "L", true);
            addOutput(createOutputCentered<sc::ui::OutputPort>({274, y}, m, i));
        }
        for (int i = 0; i < Strata::Count; ++i) {
            float y = 180 + 38 * i;
            label(93, y, string::uppercase(Strata::names[i]));
            auto port = createInputCentered<sc::ui::InputPort>({25, y}, m, i);
            addInput(port);
            auto pair = sc::ui::addCvKnobPair(
                *this, {59, y}, m, i, Strata::Count + i,
                [m, i] {
                    sc::ui::CvKnobVisualState v;
                    v.baseNorm = Strata::defaults[i];
                    if (m) {
                        auto state = m->mod(i);
                        v.baseNorm = m->params[i].getValue();
                        v.spanLow = state.spanLow;
                        v.spanHigh = state.spanHigh;
                        v.liveNorm = state.liveNorm;
                        v.cvConnected = m->inputs[i].isConnected();
                    }
                    return v;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
            registerCvRow(port, 59, pair);
        }
    }
};
} // namespace strata

void registerStrata(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<strata::Strata, strata::Panel>("Strata"));
}
