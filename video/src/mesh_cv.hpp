#pragma once
#include "mesh.hpp"

namespace video {

// 12 HP expander placed immediately to the right of Mesh for deep CV modulation
// (clip/part selection, polyphonic morph targets, displacement, emissive, explode, FOV and 3D slice).
struct MeshCV : StyledModule {
    enum ParamIds {
        CLIP, PART, MORPH, DISPLACE, EMISSIVE, EXPLODE, FOV, SLICE,
        CLIP_CV, PART_CV, MORPH_CV, DISPLACE_CV, EMISSIVE_CV, EXPLODE_CV, FOV_CV, SLICE_CV,
        NUM_PARAMS
    };
    enum InputIds {
        CLIP_IN, PART_IN, MORPH_IN, DISPLACE_IN, EMISSIVE_IN, EXPLODE_IN, FOV_IN, SLICE_IN,
        NUM_INPUTS
    };
    struct ControlSpec {
        const char* label;
        const char* name;
        float low, high, initial;
        const char* unit;
        float displayMult;
    };
    static inline constexpr ControlSpec specs[8] = {
        {"CLIP",     "Animation clip",      0.f,   1.f,  0.f,  "%",  100.f},
        {"PART",     "Visible object",      0.f,   1.f,  0.f,  "%",  100.f},
        {"MORPH",    "Morph weights (poly)",0.f,   1.f,  0.f,  "%",  100.f},
        {"DISPLACE", "Vertex displacement", 0.f,  1.5f, .25f,  "%",  100.f},
        {"EMISSIVE", "Emissive gain",       0.f,   4.f,  1.f,  "%",  100.f},
        {"EXPLODE",  "Normal explode",      0.f,  1.5f,  0.f,  "%",  100.f},
        {"FOV",      "Camera perspective",  0.f,  .38f, .10f,  "%",  100.f},
        {"SLICE",    "3D slice plane",    -1.2f,  1.2f, 1.2f,  " r",   1.f}
    };

    std::atomic<bool> linked{false};
    std::array<std::atomic<bool>, 8> connected{};
    std::array<std::atomic<float>, 8> volts{};

    MeshCV() {
        config(NUM_PARAMS, NUM_INPUTS, 0, 0);
        for (int i = 0; i < 8; ++i) {
            const auto& s = specs[i];
            configParam(i, s.low, s.high, s.initial, s.name, s.unit, 0.f, s.displayMult);
            configParam(8 + i, -1.f, 1.f, 0.f, std::string(s.name) + " CV influence", "%", 0.f, 100.f);
            configInput(i, std::string(s.name) + " CV");
            connected[i].store(false, std::memory_order_relaxed);
            volts[i].store(0.f, std::memory_order_relaxed);
        }
    }

    float baseNorm(int i) {
        const auto& s = specs[i];
        return (params[i].getValue() - s.low) / (s.high - s.low);
    }

    float evalNorm(int i, float v) {
        return clamp(baseNorm(i) + clamp(v * .1f, -1.f, 1.f) * params[8 + i].getValue(), 0.f, 1.f);
    }

    float evalValue(int i, float v) {
        const auto& s = specs[i];
        return s.low + evalNorm(i, v) * (s.high - s.low);
    }

    sc::ui::CvKnobVisualState visual(int i) {
        sc::ui::CvKnobVisualState st;
        st.baseNorm = baseNorm(i);
        const auto range = sc::ui::evaluateCvModulation(st.baseNorm, params[8 + i].getValue(),
            volts[i].load(std::memory_order_relaxed), -10, 10, false);
        st.cvConnected = connected[i].load(std::memory_order_relaxed);
        st.spanLow = range.spanLow;
        st.spanHigh = range.spanHigh;
        st.liveNorm = range.liveNorm;
        return st;
    }

    void onExpanderChange(const ExpanderChangeEvent& e) override {
        StyledModule::onExpanderChange(e);
        if (e.side == 0) routingChanged();
    }

    void processBypass(const ProcessArgs& args) override {
        StyledModule::processBypass(args);
        linked.store(false,std::memory_order_relaxed);
        auto* host=leftExpander.module;
        if (host && host->model && host->model->plugin==pluginInstance && host->model->slug=="Mesh" &&
                host->rightExpander.producerMessage) {
            *static_cast<MeshExpanderMessage*>(host->rightExpander.producerMessage)=MeshExpanderMessage{};
            host->rightExpander.messageFlipRequested=true;
        }
    }

    void process(const ProcessArgs& args) override {
        float v[8]{};
        for (int i = 0; i < 8; ++i) {
            const bool patched = inputs[i].isConnected();
            v[i] = patched ? inputs[i].getVoltage() : 0.f;
            connected[i].store(patched, std::memory_order_relaxed);
            volts[i].store(v[i], std::memory_order_relaxed);
        }
        const bool docked = leftExpander.module && leftExpander.module->model &&
            leftExpander.module->model->plugin == pluginInstance &&
            leftExpander.module->model->slug == "Mesh";
        linked.store(docked, std::memory_order_relaxed);
        if (!docked || !leftExpander.module->rightExpander.producerMessage) return;

        auto* msg = static_cast<MeshExpanderMessage*>(leftExpander.module->rightExpander.producerMessage);
        msg->magic = MeshExpanderMessage::kMagic;
        msg->active = !isBypassed();
        msg->hasClipCv = inputs[CLIP_IN].isConnected() || params[CLIP].getValue() > 1e-3f;
        msg->clipNorm = evalNorm(CLIP, v[CLIP]);
        msg->hasPartCv = inputs[PART_IN].isConnected() || params[PART].getValue() > 1e-3f;
        msg->partNorm = evalNorm(PART, v[PART]);
        msg->displace = evalValue(DISPLACE, v[DISPLACE]);
        msg->emissive = evalValue(EMISSIVE, v[EMISSIVE]);
        msg->explode = evalValue(EXPLODE, v[EXPLODE]);
        msg->fov = evalValue(FOV, v[FOV]);
        const float sliceVal = evalValue(SLICE, v[SLICE]);
        msg->clipEnabled = sliceVal < 1.18f;
        msg->clipPlane = sliceVal;
        msg->uvScrollX = 0.f;
        msg->uvScrollY = 0.f;

        const int morphCh = inputs[MORPH_IN].getChannels();
        const float morphBase = params[MORPH].getValue();
        msg->hasMorph = morphCh > 0 || morphBase > 1e-4f;
        if (morphCh > 1) {
            for (int k = 0; k < 4; ++k)
                msg->morph[k] = k < morphCh ? evalNorm(MORPH, inputs[MORPH_IN].getVoltage(k)) : 0.f;
        } else {
            msg->morph[0] = evalNorm(MORPH, v[MORPH]);
            msg->morph[1] = msg->morph[2] = msg->morph[3] = 0.f;
        }
        leftExpander.module->rightExpander.messageFlipRequested = true;
    }
};

struct MeshCVPanel : Panel {
    struct LinkBadge : widget::TransparentWidget {
        MeshCV* source = nullptr;
        LinkBadge(Vec pos, Vec size, MeshCV* m) : source(m) { box = {pos, size}; }
        void draw(const DrawArgs& args) override {
            const bool ok = source && source->linked.load(std::memory_order_relaxed);
            const float cy = box.size.y * .5f;
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, 11.f, cy, 3.2f);
            nvgFillColor(args.vg, ok ? brandRed(true) : themed(0x7c7c80, 0x62646b));
            nvgFill(args.vg);
            drawText(args.vg, {21.f, cy + .5f}, ok ? "MESH LINKED" : "DOCK RIGHT OF MESH", 8.f,
                NVG_ALIGN_LEFT, ok ? rgb(0xf4f3ef) : themed(0xb2b2b6, 0x8f929b), "Nunito-Bold.ttf");
        }
    };

    explicit MeshCVPanel(MeshCV* m) : Panel(m, 12, "Mesh CV") {
        // Aligned to Mesh's 3-bank vertical rhythm on Panel180 (12 HP).
        addChild(new Section({{inset, 46.f}, {156.f, 99.f}}, Section::Controls, 3));
        addChild(new Section({{inset, 152.f}, {156.f, 99.f}}, Section::Controls, 3));
        addChild(new Section({{inset, 258.f}, {156.f, 66.f}}, Section::Controls, 2));

        constexpr float rowY[8] = {62.5f, 95.5f, 128.5f, 168.5f, 201.5f, 234.5f, 274.5f, 307.5f};
        for (int i = 0; i < 8; ++i) {
            addInput(createInputCentered<CvPort>({31.f, rowY[i]}, m, i));
            auto knobs = sc::ui::addCvKnobPair(*this, {149.f, rowY[i]}, m, i, 8 + i,
                [m, i]{ return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, VectorPanel::accent);
            registerCvRow(getInput(i), 149.f, knobs);
            addChild(new Caption({49.f, rowY[i]}, MeshCV::specs[i].label, NVG_ALIGN_LEFT));
        }

        addChild(new Section({{inset, 330.f}, {156.f, 20.f}}, Section::Glass));
        addChild(new LinkBadge({inset, 330.f}, {156.f, 20.f}, m));
    }
};

} // namespace video
