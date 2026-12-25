// Included inside namespace score. Only adjacent modules exchange Rack messages.
inline Model *mainModel = nullptr, *inputModel = nullptr, *outputModel = nullptr;
inline bool adjacent(engine::Module* m, Model* model) {
    return m && model && m->model == model && !m->isBypassed();
}
template <typename T> struct Packet {
    int64_t frame = -1, source = -1;
    T data{};
    bool current(int64_t now, int64_t id) const {
        return frame >= 0 && frame == now - 1 && source == id;
    }
};
struct PolyFrame {
    OutputLanes lane;
    uint16_t gates = 0;
    void play(const Notes& n, bool first) {
        if (first) lane = OutputLanes{};
        gates = lane.step(n);
    }
    void write(engine::Output* p, float shift) const {
        for (int j = 0; j < 3; ++j) p[j].setChannels(lane.channels);
        for (int i = 0; i < lane.channels; ++i) {
            p[0].setVoltage(std::clamp(lane.pitch[i] + shift, -10.f, 10.f), i);
            p[1].setVoltage((gates & (1u << i)) ? 10.f : 0.f, i);
            p[2].setVoltage(lane.velocity[i], i);
        }
    }
};
struct Outputs {
    PolyFrame poly[4];
    float cv[8]{}, trig[8]{}, shift = 0;
};
struct MainFrame : Outputs {
    float sync[8]{};
};
// Only the audio thread reads ports. Hold short triggers long enough to see.
struct Readout {
    int64_t host = -1;
    int count[4]{};
    float cv[8]{}, gate[8]{}, sync[8]{};
};
struct BankMeter {
    Mailbox<Readout> updates;
    int64_t until[8]{};
    void sample(const engine::Module::ProcessArgs& a, int64_t host, int size,
                const Outputs* out, const ExternalInputs* in, const float* sync = nullptr) {
        for (int i = 0; i < size; ++i)
            if ((out ? out->trig[i] : in->gate[i]) > 0) until[i] = a.frame + int(.07f*a.sampleRate);
        if ((a.frame & 127) != 0) return;
        Readout r;
        r.host = host;
        for (int i = 0; i < (out ? 4 : 2); ++i) {
            unsigned mask = out ? out->poly[i].gates : in->poly[i].mask;
            for (; mask; mask &= mask-1) ++r.count[i];
        }
        for (int i = 0; i < size; ++i) {
            r.cv[i] = out ? out->cv[i] : 10.f*in->cv[i];
            r.gate[i] = until[i] > a.frame ? 10.f : 0.f;
        }
        if (sync) std::copy_n(sync,8,r.sync);
        updates.send(r);
    }
};
struct ScoreIn : sc::ModuleBase {
    BankMeter monitor;
    std::atomic<bool> connected{false};
    void onBypass(const BypassEvent&) override { connected = false; }
    enum { PolyBase, CvBase = 6, GateBase = 14, NumIn = 22 };
    sc::SchmittGate keys[2][voices], gates[8];
    ScoreIn() {
        config(0, NumIn, 0, 0);
        setDefaultAccent(sc::ProductId::Audio);
        for (int i = 0; i < 6; ++i)
            configInput(i, std::string(i < 3 ? "Poly 2 " : "Poly 3 ") +
                std::array<const char*, 3>{"pitch", "gate", "velocity"}[i % 3]);
        for (int i = 0; i < 8; ++i) {
            configInput(CvBase + i, "CV " + std::to_string(i + 5));
            configInput(GateBase + i, "Gate " + std::to_string(i + 1));
        }
    }
    void process(const ProcessArgs& a) override {
        auto* m = rightExpander.module;
        bool link = adjacent(m, mainModel);
        connected.store(link, std::memory_order_relaxed);
        if (!link) return;
        auto& sink = m->leftExpander;
        auto& packet = *static_cast<Packet<ExternalInputs>*>(sink.producerMessage);
        packet.frame = a.frame;
        packet.source = id;
        auto& data = packet.data;
        auto volts = [](float v) { return std::isfinite(v) ? std::clamp(v, -10.f, 10.f) : 0.f; };
        for (int b = 0; b < 2; ++b) {
            auto* p = &inputs[3 * b];
            auto& n = data.poly[b];
            n = Notes{};
            n.lanes = p[0].getChannels();
            for (int i = 0; i < voices; ++i) {
                if (i >= n.lanes || !p[1].isConnected()) { keys[b][i].reset(); continue; }
                if (keys[b][i].process(volts(p[1].getPolyVoltage(i)))) n.onset |= 1u << i;
                if (keys[b][i].isHigh()) n.mask |= 1u << i;
                n.pitch[i] = volts(p[0].getVoltage(i));
                n.velocity[i] = p[2].isConnected() ? std::max(0.f, volts(p[2].getPolyVoltage(i))) : 8.f;
            }
            n.down = n.mask;
        }
        for (int i = 0; i < 8; ++i) {
            auto& cv = inputs[CvBase + i];
            for (int c = 0; c < voices; ++c)
                data.cv[c * 8 + i] = c < cv.getChannels() ? volts(cv.getVoltage(c)) * .1f : 0.f;
            gates[i].process(volts(inputs[GateBase + i].getVoltage()));
            data.gate[i] = gates[i].isHigh() ? 1.f : 0.f;
        }
        monitor.sample(a,m->id,8,nullptr,&data);
        sink.requestMessageFlip();
    }
};
struct ScoreOut : sc::ModuleBase {
    BankMeter monitor;
    std::atomic<bool> connected{false};
    void onBypass(const BypassEvent&) override { connected = false; }
    enum { PolyBase, CvBase = 12, TrigBase = 20, NumOut = 28 };
    Packet<Outputs> packets[2];
    ScoreOut() {
        config(0, 0, NumOut, 0);
        setDefaultAccent(sc::ProductId::Audio);
        leftExpander.producerMessage = &packets[0];
        leftExpander.consumerMessage = &packets[1];
        for (int i = 0; i < 12; ++i)
            configOutput(i, outputName(polyIndex(4 + i / 3)) +
                std::array<const char*, 3>{" pitch", " gate", " velocity"}[i % 3]);
        for (int i = 0; i < 8; ++i) {
            configOutput(CvBase + i, outputName(cvIndex(i + 4)));
            configOutput(TrigBase + i, outputName(trigIndex(i + 4)));
        }
    }
    void process(const ProcessArgs& a) override {
        auto* m = leftExpander.module;
        auto& packet = *static_cast<Packet<Outputs>*>(leftExpander.consumerMessage);
        static const Outputs silence{};
        bool link = adjacent(m, mainModel) && packet.current(a.frame, m->id);
        connected.store(link, std::memory_order_relaxed);
        auto& data = link ? packet.data : silence;
        monitor.sample(a,link ? m->id : -1,8,&data,nullptr);
        for (int i = 0; i < 4; ++i) data.poly[i].write(&outputs[3*i], data.shift);
        for (int i = 0; i < 8; ++i) {
            outputs[CvBase+i].setVoltage(data.cv[i]);
            outputs[TrigBase+i].setVoltage(data.trig[i]);
        }
    }
};
