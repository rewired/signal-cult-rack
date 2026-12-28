#include "../shared/plugin.hpp"
#include "engine.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>

namespace overchoir {
using namespace rack;

#include "plot.hpp"

struct Overchoir : sc::ui::CvBankModule {
    enum { Tune, Scan, Shear, Bend, Beat, Count };
    enum { Pitch = Count, Source, Hold };
    static constexpr const char* names[] = {"Tune", "Scan", "Shear", "Bend", "Beat"};
    static constexpr float defaults[] = {0.5f, 0.f, 0.5f, 0.08f, 0.32f};
    struct Channel {
        Engine voice;
        std::array<float, Count> controls{};
        sc::SchmittGate latch;
    };
    std::array<Channel, 16> channels;
    int previous = 0, captureWidth = 0;
    bool shared = true;
    Meter meter;

    Overchoir() {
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

    float voltage(int i, int ch) {
        float v = inputs[i].getPolyVoltage(ch);
        return std::isfinite(v) ? v : 0.f;
    }
    sc::ui::CvModResult mod(int i, int ch = 0) {
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[Count + i].getValue(),
                                            voltage(i, ch), -10, 10, false);
    }
    void onReset(const ResetEvent& e) override {
        CvBankModule::onReset(e);
        channels[0].latch.reset();
        previous = captureWidth = 0;
        shared = true;
    }

    void process(const ProcessArgs& args) override {
        int count = 1;
        for (auto& input : inputs)
            count = std::max(count, int(input.getChannels()));
        const int sources = inputs[Source].getChannels();
        const int gates = inputs[Hold].getChannels();
        auto& root = channels[0].voice;
        channels[0].latch.process(voltage(Hold, 0));
        if (gates <= 1 && channels[0].latch.isHigh())
            count = std::max(count, captureWidth);
        else
            captureWidth = sources;
        for (int ch = 0; ch < count; ++ch) {
            auto& lane = channels[ch];
            if (ch >= previous) {
                lane.voice.restart();
                if (ch)
                    lane.latch.reset();
            }
            if (ch && gates > 1)
                lane.latch.process(voltage(Hold, ch));
        }

        // A held poly capture survives unplugging IN. A poly gate can stop
        // individual writers, so fork the mono history before the first write.
        bool common = sources <= 1 && gates <= 1 && (shared || !channels[0].latch.isHigh());
        if (!common && shared && !root.seeded) {
            for (int ch = 1; ch < count; ++ch) {
                static_cast<Spectrum&>(channels[ch].voice) = root;
                channels[ch].voice.control = 0;
            }
        }
        if (!common && shared && root.seeded)
            for (int ch = 1; ch < count; ++ch)
                channels[ch].voice.clearHistory();
        shared = common;
        previous = count;
        outputs[0].setChannels(count);
        outputs[1].setChannels(count);
        for (int ch = 0; ch < count; ++ch) {
            auto& lane = channels[ch];
            auto& voice = lane.voice;
            auto& controls = lane.controls;
            if (voice.control == 0 || voice.rate != args.sampleRate) {
                for (int i = 0; i < Count; ++i)
                    controls[i] = mod(i, ch).liveNorm;
                controls[Tune] = voltage(Pitch, ch) + 8 * controls[Tune] - 4;
            }
            auto pair = voice.process(args.sampleRate, voltage(Source, ch), sources > 0,
                                      (gates > 1 ? lane : channels[0]).latch.isHigh(), controls[Tune],
                                      controls[Scan], 2 * controls[Shear] - 1, controls[Bend], controls[Beat],
                                      shared && ch ? &root : nullptr);
            outputs[0].setVoltage(pair.left, ch);
            outputs[1].setVoltage(pair.right, ch);
            meter.observe(ch, voice, pair);
        }
        const auto& c = channels[0].controls;
        meter.publish(root, count, channels[0].latch.isHigh(), c[Scan], 2 * c[Shear] - 1, c[Bend], c[Beat]);
    }
};

struct Panel : sc::ui::CvBankPanel {
    explicit Panel(Overchoir* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Overchoir.svg"),
                             asset::plugin(pluginInstance, "res/Overchoir-dark.svg")));
        sc::ui::addPanelScrews(*this, m);
        sc::ui::addPanelBrand(*this, pluginInstance, "overchoir", 13);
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
            addInput(createInputCentered<sc::ui::InputPort>({25, y}, m, Overchoir::Pitch + i));
        }
        for (int i = 0; i < 2; ++i) {
            float y = 294 + 38 * i;
            label(248, y, i ? "R" : "L", true);
            addOutput(createOutputCentered<sc::ui::OutputPort>({274, y}, m, i));
        }
        for (int i = 0; i < Overchoir::Count; ++i) {
            float y = 180 + 38 * i;
            label(93, y, string::uppercase(Overchoir::names[i]));
            auto port = createInputCentered<sc::ui::InputPort>({25, y}, m, i);
            addInput(port);
            auto pair = sc::ui::addCvKnobPair(
                *this, {59, y}, m, i, Overchoir::Count + i,
                [m, i, dots = std::array<float, 16>{}]() mutable {
                    sc::ui::CvKnobVisualState v;
                    v.baseNorm = Overchoir::defaults[i];
                    if (m) {
                        auto state = m->mod(i);
                        v.baseNorm = m->params[i].getValue();
                        v.spanLow = state.spanLow;
                        v.spanHigh = state.spanHigh;
                        v.liveNorm = state.liveNorm;
                        v.cvConnected = m->inputs[i].isConnected();
                        if (m->inputs[i].getChannels() > 1) {
                            v.polyVoices = m->inputs[i].getChannels();
                            for (int ch = 0; ch < v.polyVoices; ++ch)
                                dots[ch] = m->mod(i, ch).liveNorm;
                            v.polyLiveNorms = dots.data();
                        }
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
} // namespace overchoir

void registerOverchoir(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<overchoir::Overchoir, overchoir::Panel>("Overchoir"));
}
