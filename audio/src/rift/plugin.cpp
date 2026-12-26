#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include "engine.hpp"

namespace rift {
using namespace rack;
constexpr const char* names[] = {"Rate", "Energy", "Chaos", "Damp", "Fold", "Memory", "Level"};
constexpr const char* interaction[] = {"A to B", "B to A", "Couple", "Bias", "Delay", "Drive", "Spread"};
constexpr const char* ins[] = {"IN A", "IN B", "V/OCT A", "V/OCT B", "CLK", "HIT", "HOLD", "RST"};
constexpr const char* outs[] = {"A", "B", "L", "R", "X", "Y", "Z", "ENV", "EVENT"};
const std::vector<std::string> models = {"Integrator", "Lorenz", "Rossler", "Chua"};
const std::vector<std::string> modes = {"Sync", "Repel", "Cross", "Ring", "Inject", "Mutate"};
std::string label(int i) {
    return i < AtoB ? names[i % Width] : interaction[i - AtoB];
}
struct Rift : sc::ModuleBase {
    enum { Influence = Count, ModelA = 2 * Count, ModelB, Interaction, Params };
    enum { InA = Count, InB, PitchA, PitchB, Clock, Hit, Hold, Reset, Inputs };
    enum { A, B, L, R, X, Y, Z, Env, EventOut, Outputs };
    Engine core;
    sc::SchmittGate clk, hit, hold, rst;
    Rift() {
        config(Params, Inputs, Outputs, 0);
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        for (int i = 0; i < Count; ++i) {
            std::string name = (i < Width ? "A " : i < AtoB ? "B " : "") + label(i);
            configParam(i, 0, 1, defaults[i], name, "%", 0, 100);
            configParam(Influence + i, -1, 1, 0, name + " influence", "%", 0, 100);
            configInput(i, name + " CV");
        }
        configSwitch(ModelA, 0, 3, Integrator, "System A", models);
        configSwitch(ModelB, 0, 3, Lorenz, "System B", models);
        configSwitch(Interaction, 0, 5, Cross, "Coupling", modes);
        for (int i = InA; i < Inputs; ++i)
            configInput(i, ins[i - InA]);
        for (int i = 0; i < Outputs; ++i)
            configOutput(i, std::string(outs[i]) + (i >= X && i <= Z ? " (A/B, ±5 V)" : ""));
    }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        core.reset();
        clk.reset();
        hit.reset();
        hold.reset();
        rst.reset();
        setDefaultAccent(sc::ProductId::Audio);
    }
    sc::ui::CvModResult mod(int i) {
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[Influence + i].getValue(),
                                            clean(inputs[i].getVoltage()), -10, 10, false);
    }
    int choice(int id) { return clamp(int(params[id].getValue() + .5f), 0, id == Interaction ? 5 : 3); }
    void process(const ProcessArgs& args) override {
        bool pulse = clk.process(inputs[Clock].getVoltage());
        pulse = hit.process(inputs[Hit].getVoltage()) || pulse;
        hold.process(inputs[Hold].getVoltage());
        bool frozen = hold.isHigh();
        if (rst.process(inputs[Reset].getVoltage()))
            core.reset();
        else if (frozen)
            core.trigger = 0;
        else {
            Settings s;
            for (int i = 0; i < Count; ++i)
                s.p[i] = mod(i).liveNorm;
            for (int i = 0; i < 2; ++i) {
                s.model[i] = choice(ModelA + i);
                s.pitch[i] = clean(inputs[PitchA + i].getVoltage());
                s.in[i] = inputs[InA + i].getVoltage();
            }
            s.mode = choice(Interaction);
            core.tick(s, args.sampleTime, pulse);
        }
        for (int i = X; i <= Z; ++i)
            outputs[i].setChannels(2);
        for (int i = 0; i < 2; ++i) {
            auto& v = core.voice[i];
            outputs[A + i].setVoltage(frozen ? 0 : v.audio);
            outputs[X].setVoltage(5 * soft(v.pos.x), i);
            outputs[Y].setVoltage(5 * soft(v.pos.y), i);
            outputs[Z].setVoltage(5 * soft(v.pos.z), i);
        }
        outputs[L].setVoltage(frozen ? 0 : core.left);
        outputs[R].setVoltage(frozen ? 0 : core.right);
        outputs[Env].setVoltage(10 * core.activity);
        outputs[EventOut].setVoltage(!frozen && core.trigger > 0 ? 10 : 0);
    }
};

struct Panel : sc::ui::PanelBase {
    void selector(Rift* m, float x, int id) {
        auto* button = new sc::ui::PanelActionButton;
        button->box = {{x, 54}, {119, 24}};
        button->chevron = {pluginInstance, "expand_more"};
        button->accent = [m] {
            return sc::panelAccent(m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
        };
        button->value = [m, id] {
            int i = m ? m->choice(id) : id - Rift::ModelA;
            if (id == Rift::Interaction)
                return modes[i];
            return (id == Rift::ModelA ? "A   " : "B   ") + models[i];
        };
        button->activate = [m, id] {
            if (!m)
                return;
            auto* menu = createMenu();
            auto& options = id == Rift::Interaction ? modes : models;
            auto moduleId = m->id;
            for (int i = 0; i < int(options.size()); ++i) {
                menu->addChild(createMenuItem(options[i], m->choice(id) == i ? "✔" : "", [moduleId, id, i] {
                    auto* target = sc::findModule<Rift>(moduleId);
                    if (!target || target->choice(id) == i)
                        return;
                    auto* change = new history::ParamChange;
                    change->moduleId = moduleId;
                    change->paramId = id;
                    change->oldValue = target->params[id].getValue();
                    change->newValue = i;
                    target->params[id].setValue(i);
                    APP->history->push(change);
                }));
            }
        };
        addChild(button);
    }
    explicit Panel(Rift* m) {
        setModule(m);
        initPanel(pluginInstance, "res/Rift.svg", "res/Rift-dark.svg", m, "RIFT", 13);
        auto* chrome = new sc::ui::ThemeFramebuffer;
        chrome->box.size = box.size;
        addChild(chrome);
        using Card = sc::ui::SectionCard;
        auto caption = [&](float x, float y, std::string s, bool out = false) {
            chrome->addChild(new sc::ui::Caption({x - 27, y - 5}, {54, 10}, s, 7.8f, out));
        };
        chrome->addChild(new Card({6, 46}, {48, 304}, Card::Kind::Input));
        for (int i = 0; i < 8; ++i) {
            float y = sc::ui::rowY(i) + 3;
            caption(30, y - 16, ins[i]);
            addInput(createInputCentered<sc::ui::InputPort>({30, y}, m, Rift::InA + i));
        }
        for (int col = 0; col < 3; ++col) {
            float x = 59 + 130 * col;
            int group = col == 1 ? 2 : col == 2 ? 1 : 0;
            selector(m, x + 3, Rift::ModelA + group);
            chrome->addChild(new Card({x, 85}, {125, 265}, Card::Kind::Cv, 7));
            for (int j = 0; j < Width; ++j) {
                int i = group * Width + j;
                float y = sc::ui::rowY(j + 1);
                caption(x + 62, y, label(i));
                addInput(createInputCentered<sc::ui::InputPort>({x + 19, y}, m, i));
                sc::ui::addCvKnobPair(
                    *this, {x + 105, y}, m, i, Rift::Influence + i,
                    [m, i] {
                        sc::ui::CvKnobVisualState v;
                        if (m) {
                            auto r = m->mod(i);
                            v.baseNorm = m->params[i].getValue();
                            v.spanLow = r.spanLow;
                            v.spanHigh = r.spanHigh;
                            v.liveNorm = r.liveNorm;
                            v.cvConnected = m->inputs[i].isConnected();
                        }
                        return v;
                    },
                    [m]() -> const sc::AccentSpec& {
                        return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                    });
            }
        }
        chrome->addChild(new Card({449, 46}, {85, 304}, Card::Kind::Output));
        caption(491, 61, "AUDIO", true);
        caption(491, 170, "MOTION", true);
        for (int i = 0; i < Rift::Outputs; ++i) {
            float x = i == Rift::EventOut ? 491 : 471 + 41 * (i % 2);
            float y = i < 4 ? 97 + 45 * (i / 2) : 207 + 45 * ((i - 4) / 2);
            caption(x, y - 17, outs[i], true);
            addOutput(createOutputCentered<sc::ui::OutputPort>({x, y}, m, i));
        }
        caption(491, 330, "XYZ · A/B", true);
    }
};
} // namespace rift
void registerRift(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<rift::Rift, rift::Panel>("Rift"));
}
