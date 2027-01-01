#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>
#include "voice.hpp"

namespace drums {
using namespace rack;
enum Control { ModelSelect, Tune, Decay, Tone, Snap, Level, Count };
enum Jack { Trigger = Count, Velocity, Open };
constexpr const char* labels[] = {"MODEL", "TUNE", "DECAY", "TONE", "SNAP", "LEVEL"};

constexpr const char* models[][3] = {
    {"Short", "Deep", "Punch"},
    {"Tight", "Body", "Crack"},
    {"Thin", "Metal", "Grain"},
};

template <Instrument I> struct Drum : sc::ui::CvBankModule {
    Voice<I> voice;
    sc::SchmittGate hit, open;
    Drum() {
        config(Count * 2, I == Hats ? Open + 1 : Velocity + 1, 1, 3);
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        configSwitch(ModelSelect, 0, 2, 1, "Model", {models[I][0], models[I][1], models[I][2]});
        for (int i = 0; i < Count; ++i) {
            if (i)
                configParam(i, 0, 1, i == Level ? .8f : .5f, labels[i], "%", 0, 100);
            configParam(i + Count, -1, 1, 0, std::string(labels[i]) + " influence", "%", 0, 100);
            configInput(i, std::string(labels[i]) + " CV");
        }
        configInput(Trigger, I == Hats ? "Closed hat trigger" : "Trigger");
        configInput(Velocity, "Velocity (0 to 10 V)");
        if constexpr (I == Hats)
            configInput(Open, "Open hat trigger");
        configOutput(0, "Audio");
    }
    float base(int i) { return params[i].getValue() / (i == ModelSelect ? 2.f : 1.f); }
    float volts(int i, float normal = 0) {
        float v = inputs[i].getNormalVoltage(normal);
        return std::isfinite(v) ? v : 0;
    }
    sc::ui::CvModResult mod(int i) {
        return sc::ui::evaluateCvModulation(base(i), params[i + Count].getValue(), volts(i), -10, 10, false);
    }
    int selectedModel() { return int(2 * mod(ModelSelect).liveNorm + .5f); }
    void onSampleRateChange(const SampleRateChangeEvent& e) override {
        voice.changeRate(e.sampleRate);
    }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        hit.reset();
        open.reset();
        voice = {};
        for (auto& light : lights)
            light.setBrightness(0.f);
    }
    void process(const ProcessArgs& args) override {
        bool closed = hit.process(volts(Trigger));
        bool opened = I == Hats && open.process(volts(Open));
        if (closed || opened) {
            auto machine = Machine(selectedModel());
            voice.strike(args.sampleRate, machine, mod(Tune).liveNorm, mod(Decay).liveNorm,
                         mod(Tone).liveNorm, mod(Snap).liveNorm, mod(Level).liveNorm,
                         std::clamp(volts(Velocity, 10) * .1f, 0.f, 1.f), opened && !closed);
            for (int i = 0; i < 3; ++i)
                lights[i].setBrightness(voice.model == i ? 1.f : 0.f);
        }
        outputs[0].setVoltage(5 * voice.next());
    }
};

template <Instrument I> struct Panel : sc::ui::CvBankPanel {
    Panel(Drum<I>* m) {
        using namespace sc::ui;
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Drums.svg"),
                             asset::plugin(pluginInstance, "res/Drums-dark.svg")));
        addPanelScrews(*this, m);
        constexpr const char* title = I == Kick ? "dv kick" : I == Snare ? "dv snare" : "dv hats";
        auto* chrome = addPanelBrand(*this, pluginInstance, title, 20, 0, true, "SIGNAL CULT AUDIO");
        using K = SectionCard::Kind;
        constexpr auto grid = PanelGrid::Compact;
        constexpr float pitch = rowPitch(grid);
        constexpr float width = 180.f - 2 * kPanelInset;
        auto label = [&](float x, float y, const char* s, bool inverted = false) {
            chrome->addChild(new Caption({x - 19, y - 6}, {38, 12}, s, 9, inverted));
        };

        // Accent marks the last strike. The underline previews the next model, including CV.
        auto* display = new PassiveDisplay;
        display->box = {{kPanelInset, rowY(0, grid) - 14}, {width, 28}};
        display->plot = [m](NVGcontext* vg, math::Vec size) {
            if (!APP->window->uiFont)
                return;
            const auto ink = sc::surfacePalette(true);
            const auto accent = sc::displayAccent(m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
            const int next = m ? m->selectedModel() : Eight;
            nvgFontFaceId(vg, APP->window->uiFont->handle);
            nvgFontSize(vg, 10.f);
            nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
            for (int i = 0; i < 3; ++i) {
                const float x = (i + .5f) * size.x / 3.f;
                const bool played = m && m->lights[i].getBrightness() > .5f;
                nvgFillColor(vg, played ? accent : ink.panelInk);
                nvgText(vg, x, 13.f, models[I][i], nullptr);
                if (i == next) {
                    nvgBeginPath(vg);
                    nvgRoundedRect(vg, x - 11, 21, 22, 2, 1);
                    nvgFillColor(vg, accent);
                    nvgFill(vg);
                }
            }
        };
        addChild(display);
        chrome->addChild(new SectionCard({kPanelInset, rowY(1, grid) - pitch / 2},
                                         {width, pitch * Count}, K::Cv, Count));
        for (int i = 0; i < Count; ++i) {
            float y = rowY(i + 1, grid);
            auto* port = createInputCentered<InputPort>({31, y}, m, i);
            addInput(port);
            auto addPair = i == ModelSelect ? &addCvKnobPair<InfluenceRingKnob, SteppedBaseCenterKnob>
                                             : &addCvKnobPair<>;
            auto pair = addPair(
                *this, {149, y}, m, i, Count + i,
                [m, i] {
                    CvKnobVisualState s;
                    s.baseNorm = i == Level ? .8f : .5f;
                    if (m) {
                        auto v = m->mod(i);
                        s.baseNorm = m->base(i);
                        s.spanLow = v.spanLow;
                        s.spanHigh = v.spanHigh;
                        s.liveNorm = i == ModelSelect ? .5f * std::round(2.f * v.liveNorm) : v.liveNorm;
                        s.cvConnected = m->inputs[i].isConnected();
                    }
                    return s;
                },
                [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                }, {}, nullptr);
            registerCvRow(port, 149, pair);
            label(90, y, labels[i]);
        }
        // Fixed horizontal I/O strip, independent of the reversible CV bank.
        constexpr float top = kPrimaryIoY - 23;
        constexpr float textY = kPrimaryIoY + 22;
        chrome->addChild(new SectionCard({kPanelInset, top}, {114, 58}, K::Input));
        chrome->addChild(new SectionCard({130, top}, {38, 58}, K::Output));
        for (int i = 0; i < (I == Hats ? 3 : 2); ++i) {
            const float x = kCvInputX + 38 * i;
            addInput(createInputCentered<InputPort>({x, kPrimaryIoY}, m, Trigger + i));
            label(x, textY, i == 1 ? "VEL" : i == 2 ? "OPEN" : I == Hats ? "CLOSE" : "TRIG");
        }
        label(149, textY, "OUT", true);
        addOutput(createOutputCentered<OutputPort>({149, kPrimaryIoY}, m, 0));
    }
    void appendContextMenu(ui::Menu* menu) override {
        sc::ui::CvBankPanel::appendContextMenu(menu);
        sc::addAccentMenu(menu, static_cast<Drum<I>*>(module));
    }
};
} // namespace drums

void registerDrums(rack::Plugin* plugin) {
    using namespace drums;
    plugin->addModel(rack::createModel<Drum<Kick>, Panel<Kick>>("DVKick"));
    plugin->addModel(rack::createModel<Drum<Snare>, Panel<Snare>>("DVSnare"));
    plugin->addModel(rack::createModel<Drum<Hats>, Panel<Hats>>("DVHats"));
}
