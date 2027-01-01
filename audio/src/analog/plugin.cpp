#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include <sc/passive_display.hpp>
#include "layout.hpp"
namespace analog {
using namespace rack;
template <class T> struct Voice : sc::ui::CvBankModule {
    using L = Layout<T>;
    static constexpr int ni = std::size(L::inputs), no = std::size(L::outputs), n = std::size(L::controls);
    static constexpr bool mono =
        std::is_same_v<T, TieglideBass> || std::is_same_v<T, TieglideCV> || std::is_same_v<T, PitchTrace>;
    struct Lane {
        T engine{};
        sc::SchmittGate gate, accent, slide;
    };
    Lane lanes[mono ? 1 : 16]{};
    int active = 0;
    std::atomic<float> levels[no]{}, trace[100]{};
    std::atomic<int> head{0};
    std::atomic<int> selection[2]{};
    Voice() {
        config(n * 2 + !mono, ni + n, no, 0);
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        for (int i = 0; i < ni; i++)
            configInput(i, L::inputs[i]);
        for (int i = 0; i < no; i++) {
            configOutput(i, L::outputs[i]);
            levels[i] = 0;
        }
        for (int i = 0; i < n; i++) {
            auto c = L::controls[i];
            if (std::is_same_v<T, PoleMix15> && i >= 8)
                configSwitch(i, 0, 14, c.initial, c.name,
                             {"LP4", "LP3", "LP2", "LP1", "BP2", "BP4", "Notch", "AP1", "AP2", "HP1", "HP2",
                              "HP3", "HP4", "LP1 AP", "LP2 AP"});
            else if (std::is_same_v<T, HPLPMatrix> && i == 9)
                configSwitch(i, 0, 5, 0, c.name,
                             {"HP to LP", "LP to HP", "Parallel", "Cross", "Split", "Dual"});
            else
                configParam(i, c.low, c.high, c.initial, c.name, c.unit);
            configParam(n + i, -1, 1, 0, std::string(c.name) + " influence", "%", 0, 100);
            configInput(ni + i, std::string(c.name) + " CV");
        }
        selection[0] = L::controls[n - 2].initial;
        selection[1] = L::controls[n - 1].initial;
        if constexpr (!mono) {
            sc::ui::CvVoiceDisplay::configure(*this, n * 2);
            configBypass(0, 0);
            configBypass(1, 1);
        }
    }
    void clearDisplay() {
        for (auto& level : levels) level.store(0.f, std::memory_order_relaxed);
        for (auto& point : trace) point.store(0.f, std::memory_order_relaxed);
        head.store(0, std::memory_order_release);
    }
    void processBypass(const ProcessArgs& args) override {
        Module::processBypass(args);
        if constexpr (!mono) {
            if (!inputs[1].isConnected() && inputs[0].isConnected()) {
                const int channels = inputs[0].getChannels();
                outputs[1].setChannels(channels);
                for (int ch = 0; ch < channels; ++ch)
                    outputs[1].setVoltage(inputs[0].getVoltage(ch), ch);
            }
        }
    }
    void onReset(const ResetEvent& e) override {
        clearDisplay();
        Module::onReset(e);
        active = 0;
    }
    void onSampleRateChange(const SampleRateChangeEvent&) override { active = 0; }
    void onBypass(const BypassEvent&) override { active = 0; clearDisplay(); }
    float base(int i) {
        auto c = L::controls[i];
        return (params[i].getValue() - c.low) / (c.high - c.low);
    }
    float read(int i, int ch) {
        float x = inputs[i].getPolyVoltage(ch);
        return std::isfinite(x) ? std::clamp(x, -12.f, 12.f) : 0.f;
    }
    sc::ui::CvModResult mod(int i, int ch) {
        return sc::ui::evaluateCvModulation(base(i), params[n + i].getValue(), read(ni + i, ch), -10, 10,
                                            false);
    }
    void process(const ProcessArgs& args) override {
        int voices = 1;
        if constexpr (!mono)
            for (auto& input : inputs)
                voices = std::max(voices, int(input.getChannels()));
        for (auto& output : outputs)
            output.setChannels(voices);
        for (int ch = 0; ch < voices; ch++) {
            auto& lane = lanes[ch];
            if (ch >= active)
                lane = Lane{};
            Frame in{};
            Controls p{};
            for (int i = 0; i < ni; i++)
                in[i] = read(i, ch);
            if constexpr (!mono) {
                if (!inputs[1].isConnected())
                    in[1] = in[0];
            }
            if constexpr (std::is_same_v<T, TieglideBass> || std::is_same_v<T, TieglideCV>) {
                lane.gate.process(in[1]);
                lane.accent.process(in[3]);
                lane.slide.process(in[4]);
                in[1] = lane.gate.isHigh();
                in[3] = lane.accent.isHigh();
                in[4] = lane.slide.isHigh();
                in[6] = inputs[3].isConnected();
                if constexpr (std::is_same_v<T, TieglideBass>)
                    in[7] = inputs[5].isConnected();
            }
            if constexpr (std::is_same_v<T, OptoDyn>) {
                lane.gate.process(in[4]);
                in[4] = lane.gate.isHigh();
                in[5] = inputs[2].isConnected();
            }
            for (int i = 0; i < n; i++) {
                auto c = L::controls[i];
                p[i] = mix(c.low, c.high, mod(i, ch).liveNorm);
            }
            if (!ch && (args.frame & 63) == 0) {
                selection[0] = int(std::round(p[n - 2]));
                selection[1] = int(std::round(p[n - 1]));
            }
            Frame out = lane.engine.tick(args.sampleRate, in, p);
            for (int i = 0; i < no; i++) {
                float v = std::isfinite(out[i]) ? std::clamp(out[i], -12., 12.) : 0.;
                outputs[i].setVoltage(v, ch);
                if (!ch && !i && (args.frame & 15) == 0) {
                    int j = head.load(std::memory_order_relaxed);
                    trace[j].store(v, std::memory_order_relaxed);
                    head.store((j + 1) % 100, std::memory_order_release);
                }
                if (!ch && (args.frame & 31) == 0)
                    levels[i].store(v, std::memory_order_relaxed);
            }
        }
        active = voices;
    }
};
#include "panel.hpp"
} // namespace analog

void registerAnalog(rack::Plugin* plugin) {
    using namespace analog;
    plugin->addModel(rack::createModel<Voice<PoleMix15>, Panel<PoleMix15>>("PoleMix15"));
    plugin->addModel(rack::createModel<Voice<OptoDyn>, Panel<OptoDyn>>("OptoDyn"));
    plugin->addModel(rack::createModel<Voice<SlewClip>, Panel<SlewClip>>("SlewClip"));
    plugin->addModel(rack::createModel<Voice<HPLPMatrix>, Panel<HPLPMatrix>>("HPLPMatrix"));
    plugin->addModel(rack::createModel<Voice<TieglideCV>, Panel<TieglideCV>>("TieglideCV"));
    plugin->addModel(rack::createModel<Voice<TieglideBass>, Panel<TieglideBass>>("TieglideBass"));
    plugin->addModel(rack::createModel<Voice<PitchTrace>, Panel<PitchTrace>>("PitchTrace"));
}
