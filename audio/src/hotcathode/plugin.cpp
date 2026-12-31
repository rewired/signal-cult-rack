#include "../shared/plugin.hpp"
#include "../tubes/calibrated.hpp"
#include "../tubes/ecc83_coupled.hpp"
#include "../tubes/power.hpp"
#include <type_traits>
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>
#include "glass.hpp"

namespace hot {
using namespace rack;
enum Control { Drive, Bias, Load, Supply, Level, Mix, Count };
static constexpr const char* labels[] = {"Drive", "Bias", "Load", "Supply", "Level", "Mix"};
static constexpr float defaults[] = {1.f / 6, float(tubes::Fitted6P1::trim / 3.3), 1, .28f, .5f, 1};
static constexpr float range[] = {6, 3.3f, 230, 25, 2, 100};
static constexpr float offset[] = {0, 0, 100, 5, 0, 0};
static constexpr const char* units[] = {"x", " V", " kOhm", " V", "x", "%"};

constexpr int gridModel = 2 * Count + 2, specimenSeed = gridModel + 1;
constexpr int tubeType = 2 * Count + 1;
static constexpr float valveRange[] = {6, 4, 78, 150, 2, 100};
static constexpr float valveOffset[] = {0, -4, 22, 150, 0, 0};
inline float physical(int i, float value, bool ecc) {
    return ecc ? valveOffset[i] + valveRange[i] * value : offset[i] + range[i] * value;
}
enum PowerParameter { Topology = specimenSeed+1, BiasMode, Wiring, Screen, Sag, Reserve, Core, Stereo, Monitor, Parameters };
inline int choice(engine::Module* m, int id, int maximum) {
    float x=m ? m->params[id].getValue() : 0.f;
    return std::isfinite(x) ? int(std::clamp(x,0.f,float(maximum))+.5f) : 0;
}
inline int typeOf(engine::Module* m) { return choice(m,tubeType,6); }
inline float stageValue(int i, float v, tubes::power::Rating r) {
    if (i==Bias) return float(-r.bias*(1+1.5*(defaults[Bias]-v)));
    if (i==Supply) return float(r.plate*(1+.6*(v-defaults[Supply])));
    if (i==Load) return float(.001*r.load*(.4+.6*v));
    return physical(i,v,false);
}
inline float knobValue(engine::Module* m, int i, float v) {
    int t=typeOf(m);
    if (t<2) return physical(i,v,t==1);
    return stageValue(i,v,(choice(m,Topology,1) ? tubes::power::pair : tubes::power::single)[t-2]);
}
struct TubeQuantity : engine::ParamQuantity {
    float getDisplayValue() override { return knobValue(module,paramId,getValue()); }
    void setDisplayValue(float value) override {
        float a=knobValue(module,paramId,0), b=knobValue(module,paramId,1);
        if (std::isfinite(value) && b != a)
            setValue((value-a)/(b-a));
    }
};

struct Channel {
    tubes::power::Stage power;
    tubes::ECC83Circuit valve;
    tubes::CoupledCircuit coupled;
    tubes::BasicCircuit reference;
    tubes::CalibratedCircuit fitted;
    dsp::Upsampler<2, 16> up;
    dsp::Decimator<2, 16> down;
    // 32-tap linear phase FIRs, read on the second oversample.
    float delay[15]{};
    int head = 0;
    float dc = 0, light = 0;
    void reset() {
        power = {};
        valve = {};
        coupled = {};
        reference = {};
        fitted = {};
        up.reset();
        down.reset();
        std::fill_n(delay, 15, 0.f);
        head = 0;
        dc = light = 0;
    }
    template <class Stage>
    float tick(Stage& circuit, float x, const float* v, float rate, tubes::OperatingPoint& pt) {
        float dry = delay[head];
        delay[head] = x;
        head = (head + 1) % 15;
        constexpr bool ecc = std::is_same_v<Stage, tubes::ECC83Circuit> ||
                             std::is_same_v<Stage, tubes::CoupledCircuit>;
        typename Stage::Settings s;
        constexpr bool outputStage = std::is_same_v<Stage, tubes::power::Stage>;
        double drive=.6*v[Drive], scale=ecc ? -1.f/6 : -2.f;
        if constexpr (outputStage) {
            auto r=circuit.opt.rating();
            s={stageValue(Supply,v[Supply],r),stageValue(Bias,v[Bias],r),
               stageValue(Load,v[Load],r)*1000.};
            drive*=r.peak/1.5;
            scale=-7./r.plate;
        } else if constexpr (ecc)
            s = {physical(Supply, v[Supply], true), physical(Bias, v[Bias], true),
                 1000. * physical(Load, v[Load], true)};
        else
            s = {5. + 25. * v[Supply], 3.3 * v[Bias], 100e3 + 230e3 * v[Load]};
        float block[2];
        up.process(x, block);
        for (float& z : block) {
            auto next = circuit.process(s, drive * z, 2. * rate);
            pt = next.tube;
            // Undo the common-cathode inversion before parallel mixing.
            z = float(scale * next.audio);
        }
        float wet = down.process(block);
        if (!std::isfinite(wet)) wet = 0;
        dc += (wet - dc) * std::min(1.f, 31.416f / rate);
        float signal = dry + v[Mix] * (v[Level] * (wet - dc) - dry);
        float current = float(pt.current.plate * 1e6);
        if (std::isfinite(current))
            light += (current - light) * std::min(1.f, 55.f / rate);
        return std::clamp(signal, -12.f, 12.f);
    }
};

struct HotCathode : sc::ui::CvBankModule {
    enum { Left = Count, Right };
    enum { PlateA, PlateB, GridA, GridB, GlowA, GlowB, OutR, OutL, Outputs };
    enum { ModelSelect = 2 * Count };
    int seed = -1, powerKey = -1;
    bool original = false, valve = false;
    float transition = 1, previous[2]{}, anchor[2]{};
    bool ecc() { return typeOf(this)==1; }
    Channel channels[2];
    float smoothed[Count]{};
    std::atomic<float> live[Count], microamps[2];
    int frame = 0;
    bool started = false;
    tubes::power::Options options;
    int stereo = 0, monitor = 0;
    HotCathode() {
        // Materialize the immutable curves before the first audio callback.
        tubes::tubeMap();
        tubes::fittedMap();
        tubes::ecc83Map();
        tubes::specimens();
        config(Parameters, Count + 2, Outputs, 0);
        configSwitch(gridModel, 0, 1, 1, "ECC83 circuit", {"A - Original", "B - Coupled"});
        configSwitch(specimenSeed, 0, 8, 0, "Specimen seed",
                     {"0 - Matched", "1", "2", "3", "4", "5", "6", "7", "8"});
        configSwitch(tubeType, 0, 6, 0, "Tube type",
                     {"6P1", "ECC83 / 12AX7", "EL84", "6V6GT", "EL34", "KT88", "300B"});
        configSwitch(Topology,0,1,0,"Output stage",{"Single-ended","Push-pull"});
        configSwitch(BiasMode,0,1,1,"Bias response",{"Fixed","Cathode"});
        configSwitch(Wiring,0,2,0,"Screen connection",{"Separate supply","Ultralinear","Triode"});
        configSwitch(Screen,0,2,1,"Screen voltage",{"80%","100%","110%"});
        configSwitch(Sag,0,2,1,"Supply resistance",{"Stiff","Nominal","Double"});
        configSwitch(Reserve,0,2,1,"Reservoirs",{"8 uF","16 uF","47 uF"});
        configSwitch(Core,0,2,1,"Transformer core",{"Linear","Nominal","Early saturation"});
        configSwitch(Stereo,0,2,0,"Stereo coupling",{"Dual mono","Shared supply","Shared supply and bias"});
        configSwitch(Monitor,0,3,0,"GRID A/B outputs",{"Control current","Supply sag","Flux","Screen current"});
        configSwitch(ModelSelect, 0, 1, 1, "Circuit", {"A - Original", "B - Calibrated"});
        for (int id : {int(Monitor), int(Stereo), int(ModelSelect), int(gridModel)})
            getParamQuantity(id)->randomizeEnabled = false;
        setDefaultAccent(sc::ProductId::Audio);
        for (int i = 0; i < Count; i++) {
            live[i] = defaults[i];
            configParam<TubeQuantity>(i, 0, 1, defaults[i], labels[i], units[i], 0, range[i], offset[i]);
            configParam(i + Count, -1, 1, 0, std::string(labels[i]) + " influence", "%", 0, 100);
            configInput(i, std::string(labels[i]) + " CV");
        }
        configInput(Left, "Left / mono");
        configInput(Right, "Right (normalled from left)");
        for (int i = 0; i < 2; ++i) {
            microamps[i] = 18.f;
            std::string side = i ? "B" : "A";
            configOutput(PlateA + i, side + " plate voltage (6P1 /3, ECC83 /30, power /150)");
            configOutput(GridA + i, side + " grid monitor (10 uA/V 6P1, 50 uA/V ECC83, selectable on power tubes)");
            configOutput(GlowA + i, side + " glow envelope");
        }
        configOutput(OutL, "Left / mono");
        configOutput(OutR, "Right");
        configBypass(Left, OutL);
        configBypass(Right, OutR);
    }
    sc::ui::CvModResult mod(int i) {
        float v = inputs[i].getVoltage();
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[i + Count].getValue(),
                                            std::isfinite(v) ? v : 0.f, -10, 10, false);
    }
    void clear() {
        for (auto& c : channels)
            c.reset();
        transition = 1;
        started = false;
        frame = 0;
    }
    void onSampleRateChange(const SampleRateChangeEvent&) override { clear(); }
    void onBypass(const BypassEvent&) override { clear(); }
    void onReset(const ResetEvent& e) override {
        CvBankModule::onReset(e);
        clear();
    }
    void process(const ProcessArgs& args) override {
        int t=typeOf(this);
        bool outputStage=t>=2, selectValve=t==1;
        // Poll power menu settings at the meter rate, always refreshing on type changes.
        int key = powerKey;
        if (!outputStage) {
            key = -1;
            stereo = monitor = 0;
        } else if (!frame || !started || powerKey < 0 || options.type != t - 2) {
            options.type=t-2;
            options.push=choice(this,Topology,1);
            options.cathode=choice(this,BiasMode,1);
            int wire=t==6 ? 0 : choice(this,Wiring,2);
            int voltage=wire || t==6 ? 1 : choice(this,Screen,2);
            int sag=choice(this,Sag,2), reserve=choice(this,Reserve,2), core=choice(this,Core,2);
            options.tap=wire==1 ? (t==3 ? .21 : .4) : wire==2 ? 1. : 0.;
            options.screen=voltage==0 ? .8 : voltage==1 ? 1 : 1.1;
            options.sag=sag;
            options.reserve=reserve==0 ? .5 : reserve==1 ? 1. : 47./16;
            options.core=core;
            stereo=choice(this,Stereo,2);
            if (!options.cathode && stereo == 2) stereo = 1;
            monitor=choice(this,Monitor,3);
            if (t==6 && monitor==3) monitor=0;
            key=t+8*options.push+16*options.cathode+32*wire+128*voltage+
                512*sag+2048*reserve+8192*core+32768*stereo;
        }
        bool selectA = t==0 && params[ModelSelect].getValue() < .5f;
        float value = params[specimenSeed].getValue();
        int selected = selectValve && params[gridModel].getValue() >= .5f
            ? (std::isfinite(value) ? int(std::clamp(value, 0.f, 8.f) + .5f) : 0) : -1;
        if (key != powerKey || selected != seed || selectA != original || selectValve != valve) {
            bool ramp = started;
            clear();
            if (ramp) {
                transition = 0;
                std::copy_n(previous, 2, anchor);
            }
            powerKey=key;
            seed = selected;
            valve = selectValve;
            original = selectA;
        }
        for (int i = 0; i < Count; ++i) {
            float target = mod(i).liveNorm;
            if (!std::isfinite(target))
                target = defaults[i];
            smoothed[i] = started
                              ? smoothed[i] + (target - smoothed[i]) * std::min(1.f, 2000.f * args.sampleTime)
                              : target;
            if (!frame)
                live[i].store(smoothed[i], std::memory_order_relaxed);
        }
        if (!started && seed >= 0)
            for (int i = 0; i < 2; ++i)
                channels[i].coupled.stage = tubes::TriodeStage<tubes::CoupledECC83>(
                    tubes::CoupledECC83::section(seed, i));
        if (!started && outputStage)
            for (auto& channel : channels) channel.power.opt=options;
        started = true;
        transition = std::min(1.f, transition + 200.f * args.sampleTime);
        float left = inputs[Left].getVoltage();
        for (int i = 0; i < 2; ++i) {
            float x = i ? inputs[Right].getNormalVoltage(left) : left;
            tubes::OperatingPoint pt{};
            auto& ch = channels[i];
            x = std::isfinite(x) ? std::clamp(x, -12.f, 12.f) : 0.f;
            float y = outputStage ? ch.tick(ch.power, x, smoothed, args.sampleRate, pt)
                          : seed >= 0 ? ch.tick(ch.coupled, x, smoothed, args.sampleRate, pt)
                          : valve ? ch.tick(ch.valve, x, smoothed, args.sampleRate, pt)
                          : original ? ch.tick(ch.reference, x, smoothed, args.sampleRate, pt)
                               : ch.tick(ch.fitted, x, smoothed, args.sampleRate, pt);
            if (transition < 1)
                y = anchor[i] + transition * (y - anchor[i]);
            previous[i] = y;
            outputs[i ? OutR : OutL].setVoltage(y);
            outputs[PlateA + i].setVoltage(std::clamp(float(pt.plate / (outputStage ? 150. : valve ? 30. : 3.)), 0.f, 10.f));
            if (outputStage) {
                auto& p=ch.power;
                double mon=monitor==1 ? p.rails.b*.1 : monitor==2 ?
                    (p.flux-(options.push ? 0 : p.idle+options.tap*p.idleScreen))*options.rating().load*5/options.rating().plate :
                    monitor==3 ? p.screenCurrent*100 : pt.current.grid*1000;
                outputs[GridA+i].setVoltage(std::clamp(float(mon),-10.f,10.f));
            } else outputs[GridA + i].setVoltage(std::clamp(float(pt.current.grid * (valve ? 2e4 : 1e5)), 0.f, 10.f));
            outputs[GlowA + i].setVoltage(std::clamp(ch.light * (outputStage ? .00005f : valve ? .005f : .25f), 0.f, 10.f));
            if (!frame)
                microamps[i].store(ch.light, std::memory_order_relaxed);
        }
        // Identical RC coefficients make averaging the parallel rail states
        // equivalent to driving a doubled supply with both loads, one frame late.
        if (stereo) {
            auto& a=channels[0].power;
            auto& b=channels[1].power;
            a.rails.b=b.rails.b=.5*(a.rails.b+b.rails.b);
            a.rails.screen=b.rails.screen=.5*(a.rails.screen+b.rails.screen);
            if (stereo==2) a.shift=b.shift=.5*(a.shift+b.shift);
        }
        frame = (frame + 1) & 31;
    }
};
struct Panel : sc::ui::CvBankPanel {
    void appendContextMenu(ui::Menu* menu) override {
        CvBankPanel::appendContextMenu(menu);
        if (!module)
            return;
        menu->addChild(new ui::MenuSeparator);
        const auto id = module->id;
        auto submenu = [&](int param, bool hideLast=false) {
            auto* q = static_cast<engine::SwitchQuantity*>(module->getParamQuantity(param));
            auto items=q->labels;
            if (hideLast) items.pop_back();
            menu->addChild(createIndexSubmenuItem(
                q->name, items,
                [id, param, maximum = int(items.size()) - 1] {
                    auto* m = sc::findModule<HotCathode>(id);
                    if (param == Monitor && maximum == 2 && choice(m, param, 3) == 3) return size_t(0);
                    return size_t(choice(m, param, maximum));
                },
                [id, param](size_t option) {
                    auto* m = sc::findModule<HotCathode>(id);
                    if (!m || m->params[param].getValue() == float(option))
                        return;
                    auto* change = new history::ParamChange;
                    change->name = "change " + m->getParamQuantity(param)->name;
                    change->moduleId = id;
                    change->paramId = param;
                    change->oldValue = m->params[param].getValue();
                    change->newValue = float(option);
                    m->getParamQuantity(param)->setValue(float(option));
                    APP->history->push(change);
                }));
        };
        submenu(tubeType);
        int t=typeOf(module);
        if (t>=2) {
            submenu(Topology);
            submenu(BiasMode);
            if (t!=6) {
                submenu(Wiring);
                if (!choice(module,Wiring,2)) submenu(Screen);
            }
            submenu(Sag);
            submenu(Reserve);
            submenu(Core);
            submenu(Stereo, !choice(module, BiasMode, 1));
            submenu(Monitor,t==6);
        } else if (t==0)
            submenu(HotCathode::ModelSelect);
        else {
            submenu(gridModel);
            if (module->params[gridModel].getValue() >= .5f)
                submenu(specimenSeed);
        }
    }
    explicit Panel(HotCathode* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/HotCathode.svg"),
                             asset::plugin(pluginInstance, "res/HotCathode-dark.svg")));
        auto* chrome =
            sc::ui::addPanelBrand(*this, pluginInstance, "hot cathode", 13, 0, true, "SIGNAL CULT AUDIO");
        sc::ui::addPanelScrews(*this, m);
        using Card = sc::ui::SectionCard;
        chrome->addChild(new Card({12, 47}, {108, 228}, Card::Kind::Cv, 6));
        for (int i = 0; i < Count; i++) {
            float y = sc::ui::rowY(i);
            auto* jack = createInputCentered<sc::ui::InputPort>({31, y}, m, i);
            addInput(jack);
            auto pair = sc::ui::addCvKnobPair(
                *this, {101, y}, m, i, i + Count,
                [m, i] {
                    sc::ui::CvKnobVisualState state;
                    state.baseNorm = m ? m->params[i].getValue() : defaults[i];
                    if (m) {
                        auto v = m->mod(i);
                        state.cvConnected = m->inputs[i].isConnected();
                        state.spanLow = v.spanLow;
                        state.spanHigh = v.spanHigh;
                        state.liveNorm = m->live[i].load(std::memory_order_relaxed);
                    }
                    return state;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
            registerCvRow(jack, 101, pair);
            chrome->addChild(new sc::ui::Caption({45, y - 8}, {42, 16}, string::uppercase(labels[i]), 8.3f));
        }
        chrome->addChild(new Card({12, 279}, {108, 69}, Card::Kind::Input, 2));
        for (int i = 0; i < 2; ++i) {
            float y = sc::ui::rowY(6 + i);
            addInput(createInputCentered<sc::ui::InputPort>({31, y}, m, HotCathode::Left + i));
            chrome->addChild(new sc::ui::Caption({45, y - 8}, {71, 16}, i ? "IN R" : "IN L / MONO", 8.7f));
        }
        chrome->addChild(new Card({378, 47}, {60, 301}, Card::Kind::Output));
        const char* names[] = {"PLATE A", "PLATE B", "GRID A", "GRID B",
                               "GLOW A",  "GLOW B",  "OUT R",  "OUT L/MONO"};
        for (int i = 0; i < HotCathode::Outputs; ++i) {
            // Preserve the saved jack IDs while displaying left above right.
            int row = i == HotCathode::OutL ? 6 : i == HotCathode::OutR ? 7 : i;
            float y = sc::ui::rowY(row) + 3.f * (7 - row) / 7;
            chrome->addChild(new sc::ui::Caption({378, y - 20}, {60, 10}, names[i], 8.f, true));
            addOutput(createOutputCentered<sc::ui::OutputPort>({408, y}, m, i));
        }
        auto* screen = new sc::ui::PassiveDisplay;
        screen->box = {{126, 47}, {246, 301}};
        screen->plot = [m](NVGcontext* vg, Vec) { Glass{vg}.body(typeOf(m)); };
        screen->emission = [m](NVGcontext* vg, Vec) {
            auto live = [m](int i) { return m ? m->live[i].load(std::memory_order_relaxed) : defaults[i]; };
            int t=typeOf(m);
            Glass{vg}.light(m ? m->microamps[0].load() : 20.f, m ? m->microamps[1].load() : 20.f,
                            knobValue(m, Supply, live(Supply)), knobValue(m, Bias, live(Bias)),
                            knobValue(m, Load, live(Load)), t,
                            sc::displayAccent(m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio)));
        };
        addChild(screen);
    }
};
} // namespace hot

void registerHotCathode(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<hot::HotCathode, hot::Panel>("HotCathode"));
}
