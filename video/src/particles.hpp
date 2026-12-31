#pragma once
#include "../../particles/controls.hpp"

namespace video {
namespace particleRack {
using namespace particles;
struct Scope {
    std::array<float, 228> samples{};
    std::array<bool, 228> gaps{};
};
template <int K, class Engine> struct Device : StyledModule {
    static constexpr int ins = K == 0 ? 2 : 4;
    static constexpr int kind = K;
    Engine core;
    sc::SchmittGate gate, resetGate;
    std::array<std::atomic<float>, 8> current{};
    LatestFrame<Scope> display;
    Scope trace;
    int bin = 0, sub = 0;
    float peak = 0;
    Device() {
        const auto& s = specs[K];
        setDefaultAccent(K ? sc::ProductId::Audio : sc::ProductId::Video);
        config(18, ins + 8, 8 - ins, 0);
        for (int i = 0; i < 8; i++) {
            configParam(i, 0, 1, s.defaults[i], s.labels[i], "%", 0, 100);
            configParam(i + 8, -1, 1, 0, std::string(s.labels[i]) + " Influence", "%", 0, 100);
            configInput(ins + i, std::string(s.labels[i]) + " CV");
            current[i] = s.defaults[i];
            if (i < ins)
                configInput(i, s.ports[i]);
            else
                configOutput(i - ins, s.ports[i]);
        }
        configSwitch(16, 0, s.modes.size() - 1, 0, "Mode", s.modes);
        configSwitch(17, 0, s.options.size() - 1, 0, s.option, s.options);
        if constexpr (K >= 2) {
            configBypass(0, 2);
            configBypass(1, 3);
        }
        if constexpr (K == 3)
            configBypass(2, 0);
    }
    Controls controls() {
        Controls c;
        for (int i = 0; i < 8; i++) {
            c[i] = unit(params[i].getValue() +
                        params[i + 8].getValue() * limit(inputs[ins + i].getVoltage() * .1f));
            current[i].store(c[i], std::memory_order_relaxed);
        }
        return c;
    }
    void onReset(const ResetEvent& e) override {
        StyledModule::onReset(e);
        gate.reset();
        resetGate.reset();
        if constexpr (K < 2)
            core = {};
        else
            core.reset();
    }
    int mode() { return clamp(int(std::round(params[16].getValue())), 0, 3); }
    int option() { return clamp(int(std::round(params[17].getValue())), 0, 2); }
    Stereo input() {
        float l = inputs[0].getVoltage();
        return Stereo{l, inputs[1].getNormalVoltage(l)} * .2f;
    }
    void stereo(int i, Stereo v) {
        outputs[i].setVoltage(5 * v.l);
        outputs[i + 1].setVoltage(5 * v.r);
    }
    void scope(float sample, float rate, bool gap = false) {
        if (std::abs(sample) > std::abs(peak))
            peak = sample;
        if (++sub < std::max(1, int(rate * .002f)))
            return;
        trace.samples[bin] = limit(peak);
        trace.gaps[bin] = gap;
        peak = 0;
        sub = 0;
        if (++bin == int(trace.samples.size()))
            bin = 0;
        if (bin % 12 == 0)
            display.publish(trace);
    }
};

struct Source : Device<1, Dust> {
    void process(const ProcessArgs& a) override {
        if (resetGate.process(inputs[3].getVoltage()))
            core = {};
        auto v = core.process(a.sampleTime, controls(), mode(), option(), inputs[0].isConnected(),
                              gate.process(inputs[0].getVoltage()), inputs[1].getVoltage(),
                              inputs[2].getNormalVoltage(10) * .1f);
        outputs[0].setVoltage(5 * v.click);
        outputs[1].setVoltage(5 * v.pip);
        stereo(2, v.audio);
        scope(v.audio.l + v.audio.r, a.sampleRate);
    }
};
struct Echo : Device<2, Decay> {
    void process(const ProcessArgs& a) override {
        if (resetGate.process(inputs[3].getVoltage()))
            core.reset();
        gate.process(inputs[2].getVoltage());
        Stereo wet;
        auto v = core.process(a.sampleTime, controls(), mode(), 4 >> option(), input(), gate.isHigh(), wet);
        stereo(0, wet);
        stereo(2, v);
        scope(v.l, a.sampleRate);
    }
    void onSampleRateChange(const SampleRateChangeEvent&) override { core.reset(); }
};
struct Glitch : Device<3, Corrupt> {
    TimedValue<bool> blank{false};
    void process(const ProcessArgs& a) override {
        auto c = controls();
        auto v = core.process(a.sampleTime, c, mode(), option(), input(), inputs[3].isConnected(),
                              gate.process(inputs[3].getVoltage()));
        outputs[1].setVoltage(core.active ? 10 : 0);
        stereo(2, v);
        blank.store(core.blankImage, std::memory_order_relaxed);
        if (a.frame % CaptureClock::stride == 0 && CaptureClock::readers.load())
            blank.sampleAt(a.frame);
        scope(v.l, a.sampleRate, core.active);
    }
    void onSampleRateChange(const SampleRateChangeEvent&) override { core.reset(); }
};
struct GlitchState : EvaluationState {
    static constexpr int outputCount = 1;
    bool accepts(int p) const { return p == 2; }
    Frame renderNode(const RenderContext& context, int) override {
        auto src = readVideo(getInput(2), context);
        auto* m = static_cast<Glitch*>(module);
        if (!src.texture.id || m->isBypassed() || !m->blank.load(std::memory_order_relaxed))
            return src;
        auto& dest = targets[0];
        if (!dest.resize(src.texture.size, GL_RGBA16))
            return {{}, "Corrupt framebuffer unavailable"};
        glBindFramebuffer(GL_FRAMEBUFFER, dest.fbo);
        GLfloat prior[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, prior);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glClearColor(prior[0], prior[1], prior[2], prior[3]);
        return {dest.texture, nullptr};
    }
};

struct ScanImage {
    static constexpr int width = 128, height = 32;
    std::array<float, width * height> pixels{};
    unsigned generation = 0;
    bool valid = false;
};
struct Scanner : Device<0, Imprint> {
    LatestFrame<ScanImage> rows;
    ScanImage row, previous;
    std::atomic<float> cursor{0};
    void process(const ProcessArgs& a) override {
        auto c = controls();
        if (auto* r = rows.consume()) {
            previous = row;
            row = *r;
        }
        bool valid = row.valid && row.generation == unsigned(takeRevision->load());
        auto v = core.process(a.sampleTime, c, mode(), option(), valid ? row.pixels.data() : nullptr,
                              ScanImage::width, gate.process(inputs[1].getVoltage()), ScanImage::height,
                              previous.valid && previous.generation == row.generation ? previous.pixels.data()
                                                                                      : nullptr);
        cursor.store(float(core.phase), std::memory_order_relaxed);
        float ports[] = {v.trigger ? 10.f : 0.f, v.octaves,  v.velocity * 10, v.pan * 5,
                         v.density * 10,         v.audio * 5};
        for (int i = 0; i < 6; i++)
            outputs[i].setVoltage(ports[i]);
    }
};
struct ImageReader {
    VideoProgram program;
    RenderTarget target;
    ScanImage line;
    double lastTime = -1.;
    void release() {
        lastTime = -1.;
        target.release();
        program.release();
    }
    void sample(Scanner& m, double time) {
        RenderContext context(program, time);
        const auto generation = unsigned(m.takeRevision->load());
        if (context.time == lastTime && generation == line.generation)
            return;
        lastTime = context.time;
        line.valid = false;
        line.generation = generation;
        ScopedGlState state;
        Size size{ScanImage::width, ScanImage::height};
        if (!m.isBypassed() && program.initialize()) {
            auto src = readSampledVideo(GraphInput{m.graphId(), 0}, context);
            if (src.texture.id && target.resize(size, GL_RGBA16)) {
                glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
                glViewport(0, 0, size.width, size.height);
                program.draw(Pass::ReadRaster, size, src.texture);
                std::array<float, ScanImage::width * ScanImage::height> raw;
                {
                    TightPack pack;
                    glReadPixels(0, 0, size.width, size.height, GL_RED, GL_FLOAT, raw.data());
                }
                for (int i = 0; i < size.width * size.height; i++)
                    line.pixels[i] = raw[textureIndex(size, i)];
                line.valid = true;
            }
        }
        m.rows.publish(line);
    }
};

template <class M, class Base = Panel> struct Face : Base {
    M* device;
    Scope trace;
    static constexpr int k = M::kind;
    explicit Face(M* m) : Base(m, 18, specs[k].name), device(m) {
        if (k)
            this->brand->footerText = "SIGNAL CULT AUDIO";
        const auto& s = specs[k];
        for (int j = 0; j < 2; j++) {
            auto labels = j ? s.options : s.modes;
            auto* choice = selectionButton(
                *this, Vec(j ? 163 : 12, 54), Vec(j ? 95 : 145, 24),
                [m, j, labels] { return labels[m ? (j ? m->option() : m->mode()) : 0]; },
                [m, j, labels] {
                    if (m)
                        parameterMenu(m, 16 + j, labels);
                });
            if (k)
                choice->accent = []() { return themed(0x007062, 0x20e6c1); };
        }
        this->addChild(new Section({{12, 84}, {246, 56}}, Section::Glass));
        for (int i = 0; i < 8; i++) {
            float x = i < 4 ? 12 : 138, y = 162 + 32 * (i % 4);
            if (i % 4 == 0)
                this->addChild(new Section({{x, 146}, {120, 128}}, Section::Controls, 4));
            auto* jack = createInputCentered<CvPort>({x + 16, y}, m, M::ins + i);
            this->addInput(jack);
            auto pair = sc::ui::addCvKnobPair(
                *this, {x + 104, y}, m, i, i + 8,
                [m, i] {
                    sc::ui::CvKnobVisualState st;
                    st.baseNorm = m ? m->params[i].getValue() : specs[k].defaults[i];
                    st.cvConnected = m && m->inputs[M::ins + i].isConnected();
                    float depth = m ? std::abs(m->params[8 + i].getValue()) : 0;
                    st.spanLow = unit(st.baseNorm - depth);
                    st.spanHigh = unit(st.baseNorm + depth);
                    st.liveNorm = m ? m->current[i].load() : st.baseNorm;
                    return st;
                },
                []() -> const sc::AccentSpec& {
                    return sc::productAccent(k ? sc::ProductId::Audio : sc::ProductId::Video);
                });
            this->registerCvRow(jack, x + 104, pair);
            auto* caption = new Caption({x + 34, y}, string::uppercase(s.labels[i]), NVG_ALIGN_LEFT);
            caption->availableWidth = 52;
            this->addChild(caption);
        }
        this->addChild(new Section({{12, 286}, {M::ins * 30.f, 53}}, Section::InputArea));
        this->addChild(
            new Section({{18 + M::ins * 30.f, 286}, {(8 - M::ins) * 30.f, 53}}, Section::OutputArea));
        for (int i = 0; i < 8; i++) {
            bool out = i >= M::ins;
            Vec p(27 + 30 * i + (out ? 6 : 0), 306);
            if (std::string(s.ports[i]) == "IMAGE") {
                if (out)
                    this->addOutput(createOutputCentered<VideoPort>(p, m, i - M::ins));
                else
                    this->addInput(createInputCentered<VideoPort>(p, m, i));
            } else if (out)
                this->addOutput(createOutputCentered<sc::ui::OutputPort>(p, m, i - M::ins));
            else
                this->addInput(createInputCentered<CvPort>(p, m, i));
            this->portCaption(p.x, s.ports[i], out);
        }
    }
    void draw(const Widget::DrawArgs& args) override {
        Base::draw(args);
        if (!device || k == 0)
            return;
        if (auto* data = device->display.consume())
            trace = *data;
        auto* vg = args.vg;
        nvgBeginPath(vg);
        for (int i = 0; i < 228; i++) {
            float x = i + 21, v = trace.samples[i];
            if (trace.gaps[i]) {
                nvgRect(vg, x, 90, 1, 44);
            } else {
                float r = std::max(.35f, std::abs(v) * 21);
                nvgRect(vg, x, 112 - r, 1, 2 * r);
            }
        }
        nvgFillColor(vg, k ? rgb(0x20e6c1) : rgb(0xe5334b));
        nvgFill(vg);
        if constexpr (k == 3) {
            nvgBeginPath(vg);
            for (int i = 0; i < 228; i++)
                if (trace.gaps[i])
                    nvgRect(vg, i + 21, 90, 1, 44);
            nvgFillColor(vg, rgb(0x892031));
            nvgFill(vg);
        }
    }
};
struct ScannerPanel : Face<Scanner>, VideoConsumer {
    ImageReader reader;
    using Face::Face;
    bool samplesOnly(int p, const GraphSnapshot&) const override {
        return p == 0 && device && !device->isBypassed();
    }
    void step() override {
        if (device && glfwGetCurrentContext()) {
            reader.sample(*device, APP->window->getFrameTime());
        }
        Face::step();
    }
    void draw(const DrawArgs& args) override {
        Face::draw(args);
        if (!device)
            return;
        if (!reader.line.valid)
            drawText(args.vg, {135, 112}, "Connect IMAGE", 10, NVG_ALIGN_CENTER, rgb(0xefefed));
        else {
            auto* vg = args.vg;
            for (int shade = 1; shade <= 7; shade++) {
                nvgBeginPath(vg);
                for (int y = 0; y < 32; y++)
                    for (int x = 0; x < 128; x++) {
                        if (int(reader.line.pixels[128 * y + x] * 7 + .5f) == shade)
                            nvgRect(vg, 20 + 1.8f * x, 88 + 1.5f * y, 1.85f, 1.55f);
                    }
                nvgFillColor(vg, nvgRGB(shade * 32, shade * 32, shade * 32));
                nvgFill(vg);
            }
            float x = device->cursor.load(), y = device->current[0].load();
            if (device->mode() == 3) {
                float t = x * 6.2831853f;
                x = .5f + .5f * y * std::cos(t);
                y = .5f + .5f * y * std::sin(t);
            }
            nvgBeginPath(vg);
            nvgRect(vg, 20 + 230 * x, 88, 1.5f, 48);
            nvgRect(vg, 20, 88 + 47 * y, 230, 1);
            nvgFillColor(vg, brandRed(true));
            nvgFill(vg);
        }
    }
    void onContextDestroy(const ContextDestroyEvent& e) override {
        if (device)
            device->rows.publish(ScanImage{});
        reader.release();
        Face::onContextDestroy(e);
    }
};
using GlitchPanel = EvaluationPanel<Face<Glitch, VideoNode>, GlitchState>;
} // namespace particleRack
} // namespace video
