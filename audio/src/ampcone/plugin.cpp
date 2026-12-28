#include "../shared/plugin.hpp"
#include <sc/ui.hpp>
#include "amp.hpp"

namespace ampcone {
using namespace rack;
Model *ampModel = nullptr, *coneModel = nullptr;
struct Control {
    const char *label, *name, *unit;
    float low, high, initial;
};
constexpr Control ampControls[] = {{"DRIVE", "Preamp drive", "x", .1, 8, 2.4},
                                   {"BIAS", "Bias", "", -.75, .75, .16},
                                   {"TIGHT", "Input high-pass", " Hz", 10, 250, 42},
                                   {"BASS", "Bass", " dB", -12, 12, 0},
                                   {"MID", "Mid", " dB", -12, 12, -1.7},
                                   {"TREBLE", "Treble", " dB", -12, 12, 1.2},
                                   {"MASTER", "Master", "x", 0, 3, 1.25},
                                   {"SAG", "Supply sag", "%", 0, 100, 70},
                                   {"PRES", "Presence", "%", 0, 100, 0},
                                   {"DAMP", "Damping", "%", 0, 100, 62.5}};
constexpr Control speakerControls[] = {{"DRIVE", "Speaker drive", " dB", -30, 12, 0},
                                       {"MASS", "Moving mass", " g", 8, 80, 18},
                                       {"SPRING", "Spring stiffness", " N/m", 1200, 12000, 4800},
                                       {"DAMP", "Mechanical damping", " Ns/m", 1, 14, 2.4},
                                       {"MOTOR", "Force factor", " T m", 4, 14, 8},
                                       {"ASYM", "Suspension asymmetry", "%", -90, 90, 22},
                                       {"BREAKUP", "Breakup modes", "%", 0, 180, 100},
                                       {"HEAT", "Heating", "%", 0, 200, 100}};
constexpr const char* labels[] = {"POS", "VEL", "ACC", "EXCUR", "LOAD", "HEAT", "RAW", "OUT"};
constexpr const char* names[] = {"Position (5 V at 3 mm)",
                                 "Velocity (1 V per m/s)",
                                 "Acceleration (1 V per 1000 m/s²)",
                                 "Excursion envelope (5 V at 3 mm)",
                                 "Coil loss (1 V per 5 W)",
                                 "Temperature rise (1 V per 10 K)",
                                 "Piston audio",
                                 "Speaker audio"};

struct Message {
    int64_t frame = -1, source = -1;
    double voltage = 0, ohms = 0, watts = 0;
    bool active = false;
};
struct Scope {
    static constexpr int size = 160;
    std::atomic<float> a[size]{}, b[size]{}, first{0}, second{0}, third{0};
    std::atomic<int> head{0};
    void push(float x, float y) {
        int at = head.load(std::memory_order_relaxed);
        a[at].store(x, std::memory_order_relaxed);
        b[at].store(y, std::memory_order_relaxed);
        head.store((at + 1) % size, std::memory_order_release);
    }
};
inline float safe(double x) {
    return std::isfinite(x) ? float(std::clamp(x, -10., 10.)) : 0.f;
}
inline double gain(double db) {
    return std::exp2(db / 6.020599913279624);
}

template <bool A> struct Voice : sc::ui::CvBankModule {
    static constexpr int count = A ? 10 : 8, mainOut = A ? 1 : 7;
    static constexpr const Control* controls = A ? ampControls : speakerControls;
    Message buffers[2];
    std::atomic<bool> linked{false};
    Scope scope;
    cone::Amp amp{48000, {}};
    cone::Speaker<2> speaker{48000, {}};
    double fs = 0, smooth = 0, slow = 0, rms = 0, load = 0, travel = 0, watts = 0;
    int divider = 0, stride = 0;
    double value[count]{};
    Voice() {
        for (int i = 0; i < Scope::size; i++) {
            scope.a[i] = 0;
            scope.b[i] = 0;
        }
        config(count * 2, 1 + count, mainOut + 1, 0);
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        configInput(0, "Audio");
        for (int i = 0; i < count; ++i) {
            auto c = controls[i];
            configParam(i, c.low, c.high, c.initial, c.name, c.unit);
            configParam(count + i, -1, 1, 0, std::string(c.name) + " influence", "%", 0, 100);
            configInput(i + 1, std::string(c.name) + " CV");
        }
        if constexpr (A) {
            configOutput(0, "Preamp");
            configOutput(1, "Power amp");
        } else
            for (int i = 0; i < 8; i++)
                configOutput(i, names[i]);
        configBypass(0, mainOut);
        auto& port = A ? rightExpander : leftExpander;
        port.producerMessage = &buffers[0];
        port.consumerMessage = &buffers[1];
    }
    float base(int i) {
        const auto& c = controls[i];
        return (params[i].getValue() - c.low) / (c.high - c.low);
    }
    sc::ui::CvModResult mod(int i) {
        return sc::ui::evaluateCvModulation(base(i), params[count + i].getValue(),
                                            safe(inputs[i + 1].getVoltage()), -10, 10, false);
    }
    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        fs = 0;
        linked = false;
    }
    void onBypass(const BypassEvent&) override {
        linked = false;
        fs = 0;
    }
    void onExpanderChange(const ExpanderChangeEvent&) override { linked = false; }
    void prepare(double rate) {
        fs = rate;
        smooth = -std::expm1(-1 / (.003 * fs));
        slow = -std::expm1(-1 / (.06 * fs));
        stride = std::max(1, int(std::round(.030 * rate / Scope::size)));
        if constexpr (A)
            amp = cone::Amp(rate, {});
        else
            speaker = cone::Speaker<2>(rate, {});
        watts = load = rms = travel = 0;
        divider = 0;
        for (int i = 0; i < count; i++)
            value[i] = params[i].getValue();
    }
    void process(const ProcessArgs& args) override {
        if (fs != args.sampleRate)
            prepare(args.sampleRate);
        for (int i = 0; i < count; i++) {
            const auto& c = controls[i];
            double target = c.low + (c.high - c.low) * mod(i).liveNorm;
            value[i] += (target - value[i]) * smooth;
        }
        auto& port = A ? rightExpander : leftExpander;
        auto peer = port.module;
        bool adjacent = peer && peer->model == (A ? coneModel : ampModel) && !peer->isBypassed() &&
                        (A ? peer->leftExpander.moduleId : peer->rightExpander.moduleId) == id;
        const auto& in = *static_cast<const Message*>(port.consumerMessage);
        const bool valid = adjacent && in.frame == args.frame - 1 && in.source == peer->id && in.active;
        const bool coupled = valid && (A || !inputs[0].isConnected());
        linked.store(coupled, std::memory_order_relaxed);
        Message send;
        send.frame = args.frame;
        send.source = id;
        send.active = A || !inputs[0].isConnected();
        const double u = safe(inputs[0].getVoltage()) * .2;
        const bool sample = ++divider >= stride;
        if (sample)
            divider = 0;
        if constexpr (A) {
            cone::AmpSettings p;
            p.drive = value[0];
            p.bias = value[1];
            p.tightHz = value[2];
            p.bass = gain(value[3]);
            p.mid = gain(value[4]);
            p.treble = gain(value[5]);
            p.master = value[6];
            p.sag = value[7] * .01;
            p.presence = value[8] * .01;
            amp.update(p);
            send.ohms = (100 - value[9]) * .04;
            send.voltage = amp.process(u, coupled ? in.watts : watts);
            // The speaker receives the open-circuit source and solves the series drop internally.
            // A fixed 8 ohm monitor load keeps the solo jack independent of docking.
            const double monitor = send.voltage * 8 / (8 + send.ohms);
            watts = monitor * monitor / 8;
            outputs[0].setVoltage(safe(5 * amp.pre));
            outputs[1].setVoltage(safe(monitor / 4.8));
            rms += slow * (send.voltage * send.voltage - rms);
            if (sample) {
                scope.push(u, send.voltage / 24);
                scope.first = std::sqrt(rms);
                scope.second = amp.supply;
                scope.third = 100 * (1 - amp.supply / 24);
            }
        } else {
            cone::Driver p;
            p.mass = value[1] * .001;
            p.stiffness = value[2];
            p.damping = value[3];
            p.motor = value[4];
            p.asymmetry = value[5] * .01;
            p.breakup = value[6] * .01;
            p.heat = value[7] * .01;
            p.sourceOhms = coupled ? in.ohms : 0;
            speaker.updateMechanical(p);
            const double voltage = std::clamp((coupled ? in.voltage : u * 24) * gain(value[0]), -60., 60.);
            const double y = speaker.process(voltage);
            if (!std::isfinite(y) || !std::isfinite(speaker.power) || std::abs(speaker.x) > .04) {
                fs = 0;
                for (auto& o : outputs)
                    o.setVoltage(0);
                return;
            }
            send.watts = speaker.power;
            travel = std::max(std::abs(speaker.x), travel * (1 - slow));
            load += slow * (speaker.power - load);
            double out[] = {speaker.x * 5000 / 3, speaker.v, speaker.acceleration * .001,
                            travel * 5000 / 3,    load * .2, speaker.temperature * .1,
                            speaker.raw * .003,   y * .003};
            for (int i = 0; i < 8; i++)
                outputs[i].setVoltage(safe(out[i]));
            if (sample) {
                scope.push(speaker.x * 1000, value[1]);
                scope.first = std::sqrt(p.stiffness / p.mass) / 6.28318530718;
                scope.second = travel * 1000;
                scope.third = speaker.temperature;
            }
        }
        if (adjacent) {
            auto& sink = A ? peer->leftExpander : peer->rightExpander;
            *static_cast<Message*>(sink.producerMessage) = send;
            sink.requestMessageFlip();
        }
    }
};
#include "panel.hpp"
} // namespace ampcone
void registerAmpCone(rack::Plugin* plugin) {
    using namespace ampcone;
    plugin->addModel(ampModel = rack::createModel<Voice<true>, Panel<true>>("Amp"));
    plugin->addModel(coneModel = rack::createModel<Voice<false>, Panel<false>>("Cone"));
}
