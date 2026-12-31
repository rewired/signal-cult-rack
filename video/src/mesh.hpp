#pragma once
#include <fstream>
#include <filesystem>
#include "glb_draw.hpp"

namespace video {

// Live modulation message sent by an optional docked Mesh CV expander (rightExpander).
struct MeshExpanderMessage {
    uint64_t magic = 0;
    bool active = false;
    bool hasClipCv = false;
    float clipNorm = 0.f;      // 0..1 selects animation clip when hasClipCv
    bool hasPartCv = false;
    float partNorm = 0.f;      // 0..1 selects visible part when hasPartCv
    float displace = .25f;     // 0..1.5 vertex displacement amount
    float emissive = 1.f;      // 0..4 emissive multiplier
    float fov = .10f;          // 0..0.38 perspective strength
    float explode = 0.f;       // 0..1.5 normal explode offset
    bool clipEnabled = false;
    float clipPlane = 1.f;     // -1.2..1.2 Z slice plane
    float uvScrollX = 0.f;     // -1..1 UV U offset
    float uvScrollY = 0.f;     // -1..1 UV V offset
    bool hasMorph = false;
    float morph[4]{0.f,0.f,0.f,0.f};
    static constexpr uint64_t kMagic = 0x53434D4553484356ull; // "SCMESHCV"
};

struct Mesh : VectorControls<15> {
    enum {
        ANIM_PHASE = 30,
        ANIM_PHASE_CV = 31,
        ANIM_SPEED = 32,
        ANIM_SPEED_CV = 33
    };
    enum {
        VIDEO = vecIn,
        ANIM_PHASE_IN = 16,
        ANIM_SPEED_IN = 17,
        ANIM_TRIG_IN = 18
    };
    enum AnimMode { ANIM_LOOP = 0, ANIM_PING_PONG = 1, ANIM_ONE_SHOT = 2 };
    inline static constexpr std::array<int,7> clockOptions{0,1,2,4,8,16,32};
    inline static constexpr std::array<float,6> crossfadeOptions{0.f,.1f,.2f,.35f,.5f,1.f};
    struct Selection {
        std::string path;
        int part=-1, material=-1;
        std::vector<float> reflections{};
        int videoDelay=0;
        int animation=-2, animMode=ANIM_LOOP;
        int videoMode=GlbDraw::VIDEO_BASE;
        int renderPass=GlbDraw::PASS_BEAUTY;
        int renderStyle=GlbDraw::STYLE_SOLID;
        int clockBeats=0;
        float crossfade=.2f;
        int sceneIndex=-1;
        float reflection(size_t i) const {
            return i<reflections.size()?reflections[i]:1.f;
        }
        bool operator==(const Selection& other) const {
            return path==other.path && part==other.part && material==other.material &&
                   reflections==other.reflections && videoDelay==other.videoDelay &&
                   animation==other.animation && animMode==other.animMode &&
                   videoMode==other.videoMode && renderPass==other.renderPass &&
                   renderStyle==other.renderStyle && clockBeats==other.clockBeats &&
                   crossfade==other.crossfade && sceneIndex==other.sceneIndex;
        }
    };
    struct LiveMod {
        int clipOverride=-2;       // -2 = none, -1 = off, >=0 = clip index
        int partOverride=-2;       // -2 = none, -1 = all, >=0 = part index
        float displace=.25f;
        float emissive=1.f;
        float fov=.10f;
        float explode=0.f;
        bool clipEnabled=false;
        float clipPlane=1.f;
        float uvScrollX=0.f, uvScrollY=0.f;
        bool hasMorph=false;
        float morph[4]{0.f,0.f,0.f,0.f};
        bool operator==(const LiveMod& o) const {
            return clipOverride==o.clipOverride && partOverride==o.partOverride &&
                   displace==o.displace && emissive==o.emissive && fov==o.fov &&
                   explode==o.explode && clipEnabled==o.clipEnabled && clipPlane==o.clipPlane &&
                   uvScrollX==o.uvScrollX && uvScrollY==o.uvScrollY && hasMorph==o.hasMorph &&
                   morph[0]==o.morph[0] && morph[1]==o.morph[1] && morph[2]==o.morph[2] && morph[3]==o.morph[3];
        }
    };
    Selection selection;
    std::shared_ptr<const glb::Scene> scene;
    std::string loadError;
    std::string displayPath;
    uint64_t revision=0;
    std::atomic<uint64_t> historyClearRevision{0};
    std::atomic<int> animCountAtomic{0};
    std::atomic<int> partCountAtomic{0};
    std::atomic<int> selectedAnimAtomic{-1};
    std::atomic<float> animDuration{0.f};
    std::atomic<int> animModeAtomic{ANIM_LOOP};
    std::atomic<float> crossfadeAtomic{.2f};
    std::atomic<uint64_t> animResetSerial{0};
    std::atomic<uint64_t> modelSerial{0};
    std::atomic<float> lastClockedAnimSec{-1.f};
    std::atomic<bool> animPhaseConn{false}, animSpeedConn{false};
    std::atomic<bool> expanderConnected{false};
    std::array<std::atomic<float>,glb::kMaxClips> clipDurations{};
    TimedValue<float> animPhaseVolt{0.f}, animSpeedVolt{0.f}, animPhaseOffset{0.f};
    TimedValue<double> animTime{0.0};
    TimedValue<uint64_t> clockRestart{0};
    TimedValue<int> liveClip{-1}, livePrevClip{-1}, livePartOverride{-2};
    TimedValue<float> livePrevTime{0.f}, liveBlendAlpha{1.f};
    TimedValue<float> modDisplace{.25f}, modEmissive{1.f}, modFov{.10f}, modExplode{0.f};
    TimedValue<float> modClipPlane{1.f}, modUvX{0.f}, modUvY{0.f};
    TimedValue<bool> modClipEnabled{false}, modHasMorph{false};
    std::array<TimedValue<float>,4> modMorph;
    sc::SchmittGate animTrigGate;
    uint64_t lastAnimReset=0, lastModelSerial=0;
    double animClock=0.0;
    int activeClipEngine=-1, prevClipEngine=-1;
    float prevClipTimeEngine=0.f, blendAlphaEngine=1.f;
    MeshExpanderMessage expanderBuf[2]{};
    static inline constexpr const char* importedLabels[]={
        "PART X","PART Y","PART Z","MOVE X","MOVE Y","MOVE Z","SIZE X","SIZE Y","SIZE Z"};
    static inline constexpr const char* animModeLabels[]={"Loop","Ping-Pong","One-shot"};
    static inline constexpr const char* videoModeLabels[]={
        "Base color","Emissive / Screen","Reflection / MatCap","Vertex displacement"};
    static inline constexpr const char* renderPassLabels[]={
        "Beauty (RGBA)","Depth (Z)","Normals (RGB)","Part / Material ID"};
    static inline constexpr const char* renderStyleLabels[]={"Solid","Wireframe","Points"};
    static bool usesMaterial(const glb::Scene& s,int part,int mat) {
        return std::any_of(s.batches.begin(),s.batches.end(),
            [part,mat](const auto& b){return (part<0 || b.part==part) && b.material==mat;});
    }
    static int firstUsedMaterial(const glb::Scene& s,int part) {
        for(const auto& b:s.batches)
            if((part<0 || b.part==part) && s.materials[b.material].display) return b.material;
        for(const auto& b:s.batches)
            if(part<0 || b.part==part) return b.material;
        return -1;
    }
    void restartAnimation() {
        animResetSerial.fetch_add(1,std::memory_order_relaxed);
    }
    double currentAnimTime() const { return animTime.load(std::memory_order_relaxed); }
    float currentPhaseOffset() const { return animPhaseOffset.load(std::memory_order_relaxed); }
    int currentLiveClip() const { return liveClip.load(std::memory_order_relaxed); }
    int currentLivePart() const { return livePartOverride.load(std::memory_order_relaxed); }
    int currentPrevClip() const { return livePrevClip.load(std::memory_order_relaxed); }
    float currentPrevTime() const { return livePrevTime.load(std::memory_order_relaxed); }
    float currentBlendAlpha() const { return liveBlendAlpha.load(std::memory_order_relaxed); }
    LiveMod currentLiveMod() const {
        LiveMod m;
        m.clipOverride = liveClip.load(std::memory_order_relaxed);
        m.partOverride = livePartOverride.load(std::memory_order_relaxed);
        m.displace = modDisplace.load(std::memory_order_relaxed);
        m.emissive = modEmissive.load(std::memory_order_relaxed);
        m.fov = modFov.load(std::memory_order_relaxed);
        m.explode = modExplode.load(std::memory_order_relaxed);
        m.clipEnabled = modClipEnabled.load(std::memory_order_relaxed);
        m.clipPlane = modClipPlane.load(std::memory_order_relaxed);
        m.uvScrollX = modUvX.load(std::memory_order_relaxed);
        m.uvScrollY = modUvY.load(std::memory_order_relaxed);
        m.hasMorph = modHasMorph.load(std::memory_order_relaxed);
        for (int i=0;i<4;i++) m.morph[i] = modMorph[i].load(std::memory_order_relaxed);
        return m;
    }
    void onExpanderChange(const ExpanderChangeEvent& e) override {
        StyledModule::onExpanderChange(e);
        if (e.side == 1) routingChanged();
    }
    void process(const ProcessArgs& args) override {
        VectorControls<15>::process(args);
        const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
        // Read optional right-docked Mesh CV expander.
        MeshExpanderMessage expMsg{};
        if (rightExpander.module && !rightExpander.module->isBypassed() && rightExpander.module->model &&
            rightExpander.module->model->plugin == pluginInstance &&
            rightExpander.module->model->slug == "MeshCV" && rightExpander.consumerMessage) {
            const auto* msg = static_cast<const MeshExpanderMessage*>(rightExpander.consumerMessage);
            if (msg->magic == MeshExpanderMessage::kMagic && msg->active) expMsg = *msg;
        }
        expanderConnected.store(expMsg.active, std::memory_order_relaxed);
        const int clipCount = animCountAtomic.load(std::memory_order_relaxed);
        const int partCount = partCountAtomic.load(std::memory_order_relaxed);
        int targetClip = selectedAnimAtomic.load(std::memory_order_relaxed);
        if (expMsg.active && expMsg.hasClipCv && clipCount > 0) {
            targetClip = clamp(int(std::floor(expMsg.clipNorm * float(clipCount))), 0, clipCount - 1);
        }
        int partOv = -2;
        if (expMsg.active && expMsg.hasPartCv && partCount > 0) {
            // 0 = All objects, 1..partCount = individual parts.
            const int idx = clamp(int(std::floor(expMsg.partNorm * float(partCount + 1))), 0, partCount);
            partOv = idx - 1;
        }
        livePartOverride.store(partOv, std::memory_order_relaxed);
        modDisplace.store(expMsg.active ? expMsg.displace : .25f, std::memory_order_relaxed);
        modEmissive.store(expMsg.active ? expMsg.emissive : 1.f, std::memory_order_relaxed);
        modFov.store(expMsg.active ? expMsg.fov : .10f, std::memory_order_relaxed);
        modExplode.store(expMsg.active ? expMsg.explode : 0.f, std::memory_order_relaxed);
        modClipEnabled.store(expMsg.active && expMsg.clipEnabled, std::memory_order_relaxed);
        modClipPlane.store(expMsg.active ? expMsg.clipPlane : 1.f, std::memory_order_relaxed);
        modUvX.store(expMsg.active ? expMsg.uvScrollX : 0.f, std::memory_order_relaxed);
        modUvY.store(expMsg.active ? expMsg.uvScrollY : 0.f, std::memory_order_relaxed);
        modHasMorph.store(expMsg.active && expMsg.hasMorph, std::memory_order_relaxed);
        for (int i=0;i<4;i++) modMorph[i].store(expMsg.active ? expMsg.morph[i] : 0.f, std::memory_order_relaxed);

        const bool phasePatch = inputs[ANIM_PHASE_IN].isConnected();
        const bool speedPatch = inputs[ANIM_SPEED_IN].isConnected();
        const float pVolt = phasePatch ? inputs[ANIM_PHASE_IN].getVoltage() : 0.f;
        const float sVolt = speedPatch ? inputs[ANIM_SPEED_IN].getVoltage() : 0.f;
        animPhaseConn.store(phasePatch, std::memory_order_relaxed);
        animSpeedConn.store(speedPatch, std::memory_order_relaxed);
        animPhaseVolt.store(pVolt, std::memory_order_relaxed);
        animSpeedVolt.store(sVolt, std::memory_order_relaxed);
        const float speedNorm = clamp((params[ANIM_SPEED].getValue() + 4.f) * .125f +
            clamp(sVolt * .1f, -1.f, 1.f) * params[ANIM_SPEED_CV].getValue(), 0.f, 1.f);
        const float speed = -4.f + speedNorm * 8.f;
        const float phaseNorm = clamp(params[ANIM_PHASE].getValue() +
            clamp(pVolt * .1f, -1.f, 1.f) * params[ANIM_PHASE_CV].getValue(), 0.f, 1.f);
        animPhaseOffset.store(phaseNorm, std::memory_order_relaxed);

        const bool trigEdge = animTrigGate.process(inputs[ANIM_TRIG_IN].getNormalVoltage(0.f));
        const int mode = animModeAtomic.load(std::memory_order_relaxed);
        const float cf = crossfadeAtomic.load(std::memory_order_relaxed);
        const uint64_t resetSerial = animResetSerial.load(std::memory_order_relaxed);
        const uint64_t ms = modelSerial.load(std::memory_order_acquire);
        const float clockedPrev = lastClockedAnimSec.load(std::memory_order_relaxed);
        const float prevEvalT = clockedPrev >= 0.f ? clockedPrev : float(animTime.live.load(std::memory_order_relaxed));

        const bool restart = resetSerial != lastAnimReset || trigEdge;
        if (ms != lastModelSerial) {
            lastModelSerial = ms;
            lastAnimReset = resetSerial;
            prevClipEngine = -1;
            blendAlphaEngine = 1.f;
            activeClipEngine = targetClip;
            const float newDur = (targetClip >= 0 && targetClip < int(clipDurations.size()))
                ? clipDurations[targetClip].load(std::memory_order_relaxed) : 0.f;
            animClock = (mode == ANIM_ONE_SHOT && speed < 0.f) ? double(newDur) : 0.0;
        } else if (targetClip != activeClipEngine) {
            if (activeClipEngine >= 0 && targetClip >= 0 && cf > 1e-4f) {
                prevClipEngine = activeClipEngine;
                prevClipTimeEngine = prevEvalT;
                blendAlphaEngine = 0.f;
            } else {
                prevClipEngine = -1;
                blendAlphaEngine = 1.f;
            }
            activeClipEngine = targetClip;
            const float newDur = (targetClip >= 0 && targetClip < int(clipDurations.size()))
                ? clipDurations[targetClip].load(std::memory_order_relaxed) : 0.f;
            animClock = (mode == ANIM_ONE_SHOT && speed < 0.f) ? double(newDur) : 0.0;
        }
        const float dur = (activeClipEngine >= 0 && activeClipEngine < int(clipDurations.size()))
            ? clipDurations[activeClipEngine].load(std::memory_order_relaxed)
            : animDuration.load(std::memory_order_relaxed);

        if (blendAlphaEngine < 1.f) {
            if (cf > 1e-4f) blendAlphaEngine = std::min(1.f, blendAlphaEngine + args.sampleTime / cf);
            else blendAlphaEngine = 1.f;
            if (blendAlphaEngine >= 1.f) prevClipEngine = -1;
        }

        if (restart) {
            clockRestart.store(clockRestart.live.load(std::memory_order_relaxed)+1,std::memory_order_relaxed);
            lastAnimReset = resetSerial;
            animClock = (mode == ANIM_ONE_SHOT && speed < 0.f) ? double(dur) : 0.0;
            prevClipEngine = -1;
            blendAlphaEngine = 1.f;
        } else if (dur > 1e-6f) {
            animClock += double(speed) * double(args.sampleTime);
            if (mode == ANIM_LOOP) {
                animClock = std::fmod(animClock, double(dur));
                if (animClock < 0.0) animClock += double(dur);
            } else if (mode == ANIM_PING_PONG) {
                const double span = 2.0 * double(dur);
                animClock = std::fmod(animClock, span);
                if (animClock < 0.0) animClock += span;
            } else {
                animClock = std::clamp(animClock, 0.0, double(dur));
            }
        } else {
            animClock = 0.0;
        }
        double evalT = 0.0;
        if (dur > 1e-6f) {
            const double combined = animClock + double(phaseNorm) * double(dur);
            if (std::abs(speed) < 1e-5f && animClock == 0.0) {
                evalT = std::clamp(double(phaseNorm) * double(dur), 0.0, double(dur));
            } else if (mode == ANIM_LOOP) {
                evalT = std::fmod(combined, double(dur));
                if (evalT < 0.0) evalT += double(dur);
            } else if (mode == ANIM_PING_PONG) {
                const double span = 2.0 * double(dur);
                double u = std::fmod(combined, span);
                if (u < 0.0) u += span;
                evalT = u <= double(dur) ? u : span - u;
            } else {
                evalT = std::clamp(combined, 0.0, double(dur));
            }
        }
        animTime.store(evalT, std::memory_order_relaxed);
        liveClip.store(activeClipEngine, std::memory_order_relaxed);
        livePrevClip.store(prevClipEngine, std::memory_order_relaxed);
        livePrevTime.store(prevClipTimeEngine, std::memory_order_relaxed);
        liveBlendAlpha.store(blendAlphaEngine, std::memory_order_relaxed);
        if (capture) {
            animPhaseVolt.sampleAt(args.frame);
            animSpeedVolt.sampleAt(args.frame);
            animPhaseOffset.sampleAt(args.frame);
            animTime.sampleAt(args.frame);
            clockRestart.sampleAt(args.frame);
            liveClip.sampleAt(args.frame);
            livePrevClip.sampleAt(args.frame);
            livePrevTime.sampleAt(args.frame);
            liveBlendAlpha.sampleAt(args.frame);
            livePartOverride.sampleAt(args.frame);
            modDisplace.sampleAt(args.frame);
            modEmissive.sampleAt(args.frame);
            modFov.sampleAt(args.frame);
            modExplode.sampleAt(args.frame);
            modClipEnabled.sampleAt(args.frame);
            modClipPlane.sampleAt(args.frame);
            modUvX.sampleAt(args.frame);
            modUvY.sampleAt(args.frame);
            modHasMorph.sampleAt(args.frame);
            for (int i=0;i<4;i++) modMorph[i].sampleAt(args.frame);
        }
    }
    sc::ui::CvKnobVisualState animVisual(bool isSpeed) {
        sc::ui::CvKnobVisualState s;
        s.baseNorm = isSpeed
            ? (params[ANIM_SPEED].getValue() + 4.f) * .125f
            : params[ANIM_PHASE].getValue();
        const float infl = params[isSpeed ? ANIM_SPEED_CV : ANIM_PHASE_CV].getValue();
        const float volt = (isSpeed ? animSpeedVolt : animPhaseVolt).load(std::memory_order_relaxed);
        const auto range = sc::ui::evaluateCvModulation(s.baseNorm, infl, volt, -10, 10, false);
        s.cvConnected = (isSpeed ? animSpeedConn : animPhaseConn).load(std::memory_order_relaxed);
        s.spanLow = range.spanLow;
        s.spanHigh = range.spanHigh;
        s.liveNorm = range.liveNorm;
        return s;
    }
    void apply(Selection next,bool history=false,bool reload=false) {
        auto before=selection;
        auto model=scene;
        std::string error;
        next.videoDelay=next.videoDelay>0 ? 1 : 0;
        next.animMode=clamp(next.animMode,int(ANIM_LOOP),int(ANIM_ONE_SHOT));
        next.videoMode=clamp(next.videoMode,int(GlbDraw::VIDEO_BASE),int(GlbDraw::VIDEO_DISPLACE));
        next.renderPass=clamp(next.renderPass,int(GlbDraw::PASS_BEAUTY),int(GlbDraw::PASS_PART_ID));
        next.renderStyle=clamp(next.renderStyle,int(GlbDraw::STYLE_SOLID),int(GlbDraw::STYLE_POINTS));
        if (std::find(clockOptions.begin(),clockOptions.end(),next.clockBeats)==clockOptions.end())
            next.clockBeats=0;
        next.crossfade=std::clamp(std::isfinite(next.crossfade)?next.crossfade:.2f,0.f,2.f);
        try {
            if(next.path.empty()) model.reset();
            else if(reload || next.path!=before.path || next.sceneIndex!=before.sceneIndex || !model)
                model=glb::load(next.path,reload,next.sceneIndex);
        } catch(const std::exception& e) {
            if(history) { osdialog_message(OSDIALOG_WARNING,OSDIALOG_OK,e.what());return; }
            error=e.what();
            model.reset();
        }
        if(model) {
            if(next.sceneIndex>=int(model->sceneNames.size())) next.sceneIndex=model->activeScene;
            if(next.reflections.size()>model->materials.size()) next.reflections.resize(model->materials.size());
            if(next.part<0 || next.part>=int(model->parts.size())) next.part=-1;
            if(next.material==-2) next.material=firstUsedMaterial(*model,next.part);
            if(next.material<0 || next.material>=int(model->materials.size())) next.material=-1;
            if(next.animation==-2) next.animation=model->animations.empty() ? -1 : 0;
            if(next.animation<0 || next.animation>=int(model->animations.size())) next.animation=-1;
        } else if (next.path.empty()) {
            next.animation=-1;
            next.sceneIndex=-1;
        }
        if(!reload && next==before && model==scene && error==loadError) return;
        const bool modelChanged = model!=scene;
        loadError=std::move(error);
        scene=std::move(model);
        selection=next;
        if (selection.path.empty()) {
            displayPath.clear();
        } else {
            try {
                displayPath=std::filesystem::u8path(selection.path).filename().u8string()+"  /  Restore logo";
            } catch (const std::exception&) {
                displayPath=selection.path+"  /  Restore logo";
            }
        }
        const int nAnims = scene ? int(scene->animations.size()) : 0;
        const int nParts = scene ? int(scene->parts.size()) : 0;
        if (modelChanged) {
            for (int i=0;i<nAnims;++i)
                clipDurations[i].store(scene->animations[i].duration,std::memory_order_relaxed);
            historyClearRevision.fetch_add(1,std::memory_order_relaxed);
        }
        animCountAtomic.store(nAnims, std::memory_order_relaxed);
        partCountAtomic.store(nParts, std::memory_order_relaxed);
        selectedAnimAtomic.store(scene ? selection.animation : -1, std::memory_order_relaxed);
        const float dur=(scene && selection.animation>=0) ? scene->animations[selection.animation].duration : 0.f;
        animDuration.store(dur,std::memory_order_relaxed);
        animModeAtomic.store(selection.animMode,std::memory_order_relaxed);
        crossfadeAtomic.store(selection.crossfade,std::memory_order_relaxed);
        if (modelChanged) {
            modelSerial.fetch_add(1, std::memory_order_release);
            lastClockedAnimSec.store(-1.f, std::memory_order_relaxed);
            liveClip.store(scene ? selection.animation : -1, std::memory_order_relaxed);
            livePrevClip.store(-1, std::memory_order_relaxed);
            liveBlendAlpha.store(1.f, std::memory_order_relaxed);
            restartAnimation();
        }
        for(int i=6;i<15;i++) {
            std::string label=scene?importedLabels[i-6]:specs[i].name;
            auto* q=getParamQuantity(i);
            q->name=string::uppercase(label);
            getParamQuantity(i+15)->name=string::uppercase(label+" CV influence");
            getInputInfo(i)->name=label+" CV";
            if(scene && i>=9 && i<12) {
                q->displayBase=0.f; q->displayMultiplier=1.f/90.f; q->unit=" r";
            } else if(scene && i>=12) {
                q->displayBase=std::pow(2.f,1.f/90.f); q->displayMultiplier=1.f; q->unit="×";
            } else {
                q->displayBase=0.f; q->displayMultiplier=1.f; q->unit="°";
            }
        }
        ++revision;
        routingChanged();
        if(history) sc::pushPropertyAction<Mesh,Selection>(this,"change Mesh model or material",before,next,
            [](Mesh* m,const Selection& value){m->apply(value);});
    }
    void onReset(const ResetEvent& event) override {
        VectorControls<15>::onReset(event);
        historyClearRevision.fetch_add(1,std::memory_order_relaxed);
        restartAnimation();
        apply({});
    }
    json_t* dataToJson() override {
        auto* data=sc::ModuleBase::dataToJson();
        if(!selection.path.empty())
            json_object_set_new(data,"glb",json_pack("[sii]",selection.path.c_str(),selection.part,selection.material));
        if(!selection.reflections.empty()) {
            auto* values=json_array();
            for(float gain:selection.reflections) json_array_append_new(values,json_real(gain));
            json_object_set_new(data,"materialReflect",values);
        }
        if(selection.videoDelay)
            json_object_set_new(data,"videoDelay",json_integer(selection.videoDelay));
        if((scene && scene->hasAnimation()) || !loadError.empty() || selection.animation>=0 || selection.animMode!=ANIM_LOOP)
            json_object_set_new(data,"anim",json_pack("[ii]",selection.animation,selection.animMode));
        if(selection.videoMode!=GlbDraw::VIDEO_BASE)
            json_object_set_new(data,"videoMode",json_integer(selection.videoMode));
        if(selection.renderPass!=GlbDraw::PASS_BEAUTY)
            json_object_set_new(data,"renderPass",json_integer(selection.renderPass));
        if(selection.renderStyle!=GlbDraw::STYLE_SOLID)
            json_object_set_new(data,"renderStyle",json_integer(selection.renderStyle));
        if(selection.clockBeats!=0)
            json_object_set_new(data,"clockBeats",json_integer(selection.clockBeats));
        if(std::abs(selection.crossfade-.2f)>1e-4f)
            json_object_set_new(data,"crossfade",json_real(selection.crossfade));
        if(selection.sceneIndex>=0 && (!scene || scene->sceneNames.size()>1))
            json_object_set_new(data,"sceneIndex",json_integer(selection.sceneIndex));
        return data;
    }
    void dataFromJson(json_t* data) override {
        sc::ModuleBase::dataFromJson(data);
        const char* path=nullptr;
        Selection next;
        if(json_unpack(json_object_get(data,"glb"),"[sii]",&path,&next.part,&next.material)==0 && path)
            next.path=path;
        if(!next.path.empty()) {
            auto* values=json_object_get(data,"materialReflect");
            const size_t nValues=std::min<size_t>(json_array_size(values),513);
            for(size_t i=0;i<nValues;++i) {
                auto* item=json_array_get(values,i);
                next.reflections.push_back(json_is_number(item)?std::clamp(json_number_value(item),0.,2.):1.);
            }
        }
        next.videoDelay=json_integer_value(json_object_get(data,"videoDelay"))>0 ? 1 : 0;
        json_unpack(json_object_get(data,"anim"),"[ii]",&next.animation,&next.animMode);
        if(auto* j=json_object_get(data,"videoMode")) next.videoMode=int(json_integer_value(j));
        if(auto* j=json_object_get(data,"renderPass")) next.renderPass=int(json_integer_value(j));
        if(auto* j=json_object_get(data,"renderStyle")) next.renderStyle=int(json_integer_value(j));
        if(auto* j=json_object_get(data,"clockBeats")) next.clockBeats=int(json_integer_value(j));
        if(auto* j=json_object_get(data,"crossfade"); json_is_number(j)) next.crossfade=float(json_number_value(j));
        if(auto* j=json_object_get(data,"sceneIndex"); json_is_integer(j)) next.sceneIndex=std::max(-1,int(json_integer_value(j)));
        apply(next);
    }
    Mesh() : VectorControls({{{"Rotation X",-180,180,12},{"Rotation Y",-180,180,-28},
        {"Rotation Z",-180,180,0},{"Scale",0,2,.82f},{"Light angle",-180,180,-35},
        {"Reflection",0,2,.85f},
        {"Ring L X",-180,180,0},{"Ring L Y",-180,180,0},{"Ring L Z",-180,180,0},
        {"Ring R X",-180,180,0},{"Ring R Y",-180,180,0},{"Ring R Z",-180,180,0},
        {"Signal X",-180,180,0},{"Signal Y",-180,180,0},{"Signal Z",-180,180,0}}},
        true,false,false,{},4,3) {
        rightExpander.producerMessage=&expanderBuf[0];
        rightExpander.consumerMessage=&expanderBuf[1];
        configInput(VIDEO,"Video texture (alpha reveals the original paint)");
        configParam(ANIM_PHASE,0.f,1.f,0.f,"Animation phase","%",0.f,100.f);
        configParam(ANIM_PHASE_CV,-1.f,1.f,0.f,"Animation phase CV influence","%",0.f,100.f);
        configParam(ANIM_SPEED,-4.f,4.f,1.f,"Animation speed","×");
        configParam(ANIM_SPEED_CV,-1.f,1.f,0.f,"Animation speed CV influence","%",0.f,100.f);
        configInput(ANIM_PHASE_IN,"Animation phase CV");
        configInput(ANIM_SPEED_IN,"Animation speed CV");
        configInput(ANIM_TRIG_IN,"Animation trigger / reset");
        configOutput(0,"RGBA video");
        for (int i=0;i<15;i++) if (i!=3 && i!=5) getParamQuantity(i)->unit = "°";
    }
};

// Shared transient color+depth surface per GL context so multiple Mesh modules
// reuse one supersampled/thumbnail FBO+depth allocation instead of duplicating ~100 MiB each.
struct MeshDepthScratch {
    struct Surface {
        RenderTarget color;
        GLuint depth=0;
        uint64_t depthBytes=0;
        ~Surface() { release(); }
        void release() {
            if(depth && glfwGetCurrentContext()) glDeleteRenderbuffers(1,&depth);
            depth=0;
            stats.bytes-=depthBytes; depthBytes=0;
            color.release();
        }
        bool init(Size size,GLint format) {
            color.shared=true;
            if(!color.resize(size,format)) return false;
            glBindFramebuffer(GL_FRAMEBUFFER,color.fbo);
            GLint previous=0;
            glGetIntegerv(GL_RENDERBUFFER_BINDING,&previous);
            glGenRenderbuffers(1,&depth);
            glBindRenderbuffer(GL_RENDERBUFFER,depth);
            glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,size.width,size.height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
            glBindRenderbuffer(GL_RENDERBUFFER,previous);
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
                release();
                return false;
            }
            depthBytes=uint64_t(size.width)*size.height*4;
            stats.bytes+=depthBytes;
            return true;
        }
    };
    using Key=std::tuple<GLFWwindow*,int,int,GLint>;
    Key current{};
    std::shared_ptr<Surface> surface;
    void release() { surface.reset(); }
    Surface* get(Size size,GLint format) {
        static thread_local std::map<Key,std::weak_ptr<Surface>> pool;
        const Key key{glfwGetCurrentContext(),size.width,size.height,format};
        if(surface && key==current) return surface.get();
        surface.reset();
        current=key;
        if(auto found=pool.find(key); found!=pool.end()) surface=found->second.lock();
        if(!surface) {
            for(auto it=pool.begin();it!=pool.end();) {
                if(it->second.expired()) it=pool.erase(it);
                else ++it;
            }
            auto fresh=std::make_shared<Surface>();
            if(!fresh->init(size,format)) return nullptr;
            pool.emplace(key,fresh);
            surface=std::move(fresh);
        }
        return surface.get();
    }
};

// The three non-indexed meshes share the original logo origin and one VBO.
// Only accept the private layout emitted by tools/sigil.cjs (9 floats per vertex).
struct MeshEvaluator final : VideoEvaluator {
    struct SigilGpu {
        GLuint buffer=0;
        std::array<GLint,4> first{};
        ~SigilGpu() { if(buffer) glDeleteBuffers(1,&buffer); }
    };
    struct SigilUniforms {
        GLuint program=0;
        GLint videoMap=-1, textured=-1, fit=-1, angles=-1, light=-1, partAngles=-1;
        GLint renderPass=-1, videoMode=-1, idColor=-1;
    } sigilLoc;
    GlbDraw imported;
    glb::Pose animPose;
    std::shared_ptr<LinkedProgram> program;
    std::shared_ptr<SigilGpu> sigil;
    MeshDepthScratch supersampledScratch, thumbnailScratch;
    uint64_t lastRevision=0;
    Mesh& source;
    RenderTarget target, history;
    GLuint depth=0, depthTarget=0;
    Size depthSize{};
    uint64_t depthBytes=0;
    std::array<float,15> last{};
    Mesh::LiveMod lastMod{};
    float lastAnimSec=-1.f, lastPrevSec=-1.f, lastBlendAlpha=1.f;
    int lastActiveAnim=-1, lastPrevAnim=-1;
    uint64_t version=0;
    uint64_t lastVideo=0;
    uint64_t lastHistoryClear=0;
    int lastDelayMode=0;
    GraphOutput historySource{-1,-1};
    ProjectFormat historyFormat{};
    uint64_t seenClockRestart=0;
    double clockOrigin=0., previousClock=-1.;
    int64_t clockMaster=-1;
    int clockClip=-1;
    bool rendering=false;
    bool hasHistory=false;
    double lastTime=std::numeric_limits<double>::quiet_NaN();
    double publishedTime=std::numeric_limits<double>::quiet_NaN();
    double historyTime=std::numeric_limits<double>::quiet_NaN();
    Frame cachedFrame{}, publishedFrame{};
    bool acceptsVideoInput(int port) const override { return port==Mesh::VIDEO; }
    bool samplesOnly(int port,const GraphSnapshot&) const override {
        return port==Mesh::VIDEO && !source.isBypassed();
    }
    void releaseDepth() {
        if (depth) glDeleteRenderbuffers(1,&depth);
        depth=0; depthTarget=0; depthSize={};
        stats.bytes-=depthBytes; depthBytes=0;
    }
    void clearHistory() {
        hasHistory=false;
        history.release();
        historyTime=std::numeric_limits<double>::quiet_NaN();
    }
    Frame render(const RenderContext& context,int output) override {
        if (output!=0) return {};
        if (publishedTime==context.time) return publishedFrame;
        if (rendering) return {{},"Cable loop. Use Feedback for frame history."};
        if (context.offline && lastTime==context.time) return cachedFrame;
        rendering=true;
        struct Finish {
            bool& active;
            double& published;
            ~Finish() { active=false; published=std::numeric_limits<double>::quiet_NaN(); }
        } finish{rendering,publishedTime};
        auto result=evaluate(context,output);
        if (context.offline) {
            lastTime=context.time;
            cachedFrame=result;
        }
        return result;
    }

    explicit MeshEvaluator(Mesh& m) : source(m) {}
    ~MeshEvaluator() override {
        releaseDepth();
    }

    static std::shared_ptr<SigilGpu> loadSigilGpu() {
        static thread_local std::map<GLFWwindow*,std::weak_ptr<SigilGpu>> cache;
        GLFWwindow* ctx=glfwGetCurrentContext();
        if (auto found=cache.find(ctx); found!=cache.end()) {
            if (auto existing=found->second.lock()) return existing;
        }
        for (auto it=cache.begin();it!=cache.end();) {
            if (it->second.expired()) it=cache.erase(it);
            else ++it;
        }
        std::ifstream file(std::filesystem::u8path(asset::plugin(pluginInstance,"res/mesh/sigil.glb")),std::ios::binary);
        uint32_t header[5], chunk[2];
        if (!file.read(reinterpret_cast<char*>(header),sizeof(header)) || header[0]!=0x46546c67 ||
            header[1]!=2 || header[3]>4096 || header[4]!=0x4e4f534a) return {};
        std::string json(header[3],' ');
        if (!file.read(json.data(),json.size()) || json.find("Signal Cult Sigil 2")==std::string::npos ||
            !file.read(reinterpret_cast<char*>(chunk),sizeof(chunk)) || chunk[1]!=0x004e4942 ||
            !chunk[0] || chunk[0]>8388608 || chunk[0]%108 || header[2]!=28+header[3]+chunk[0]) return {};
        std::unique_ptr<json_t,decltype(&json_decref)> doc(
            json_loadb(json.data(),json.size(),0,nullptr),json_decref);
        if (!doc) return {};
        auto* accessors=json_object_get(doc.get(),"accessors");
        if (json_array_size(accessors)!=9) return {};
        auto fresh=std::make_shared<SigilGpu>();
        for (int i=0;i<3;i++) {
            auto* pos=json_array_get(accessors,3*i);
            auto count=json_integer_value(json_object_get(pos,"count"));
            if (count<=0 || count%3 || count>chunk[0]/36 ||
                json_integer_value(json_object_get(pos,"byteOffset"))!=36*fresh->first[i]) return {};
            fresh->first[i+1]=fresh->first[i]+int(count);
        }
        if (fresh->first.back()!=int(chunk[0]/36)) return {};
        std::vector<char> bytes(chunk[0]);
        if (!file.read(bytes.data(),bytes.size())) return {};
        glGenBuffers(1,&fresh->buffer);
        glBindBuffer(GL_ARRAY_BUFFER,fresh->buffer);
        glBufferData(GL_ARRAY_BUFFER,bytes.size(),bytes.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,0);
        if (!fresh->buffer) return {};
        cache[ctx]=fresh;
        return fresh;
    }

    static constexpr auto vertex=R"GLSL(#version 130
uniform vec3 angles;
uniform vec3 partAngles;
uniform vec2 fit;
out vec3 normalView, paint, pointView;
out vec3 localPoint, localNormal;
mat2 turn(float a) { return mat2(cos(a),sin(a),-sin(a),cos(a)); }
vec3 rotateAxes(vec3 p,vec3 angles) {
    p.yz=turn(angles.x)*p.yz;
    p.zx=turn(angles.y)*p.zx;
    p.xy=turn(angles.z)*p.xy;
    return p;
}
vec3 rotateObject(vec3 p) {
    return rotateAxes(rotateAxes(p,partAngles),angles);
}
void main() {
    localPoint=gl_Vertex.xyz;
    localNormal=gl_Normal;
    pointView=rotateObject(gl_Vertex.xyz);
    normalView=rotateObject(gl_Normal);
    paint=pow(max(gl_Color.rgb,vec3(0.)),vec3(1./2.2));
    gl_Position=vec4(pointView.xy*fit,-pointView.z*.5,1.-pointView.z*.19);
}
)GLSL";
    static constexpr auto fragment=R"GLSL(#version 130
in vec3 normalView, paint, pointView;
in vec3 localPoint, localNormal;
uniform sampler2D videoMap;
uniform bool textured;
uniform vec2 light;
uniform int renderPass, videoMode;
uniform vec3 idColor;
// Project in the original sigil coordinates so independently moving pieces
// keep their share of the same image. Blend the three planes at the bevel.
vec3 material(vec3 original) {
    if (!textured || videoMode==2 || videoMode==3) return original;
    vec2 size=vec2(textureSize(videoMap,0));
    vec2 fit=.5*min(size.x/.64814815,size.y)/size;
    vec3 w=abs(localNormal);
    w*=w;
    w/=max(dot(w,vec3(1.)),.00001);
    vec4 front=texture(videoMap,.5+localPoint.xy*fit);
    vec4 side=texture(videoMap,.5+localPoint.zy*fit);
    vec4 top=texture(videoMap,.5+localPoint.xz*fit);
    return w.z*mix(original,front.rgb,clamp(front.a,0.,1.))
         + w.x*mix(original,side.rgb,clamp(side.a,0.,1.))
         + w.y*mix(original,top.rgb,clamp(top.a,0.,1.));
}
void main() {
    vec3 n=normalize(normalView);
    if (renderPass==1) { gl_FragColor=vec4(vec3(clamp(.5+.45*pointView.z,0.,1.)),1.); return; }
    if (renderPass==2) { gl_FragColor=vec4(.5+.5*n,1.); return; }
    if (renderPass==3) { gl_FragColor=vec4(idColor,1.); return; }
    vec2 axis=vec2(cos(light.x),sin(light.x));
    vec3 key=normalize(vec3(-axis.y,axis.x,1.35));
    float diffuse=.28+.73*max(0.,dot(n,key))+.12*max(0.,dot(n,-key));
    vec3 base=material(paint);
    if (textured && videoMode==1) { gl_FragColor=vec4(base,1.); return; }
    vec3 spec=vec3(0.);
    if (textured && videoMode==2) {
        vec4 env=texture(videoMap,clamp(.5+.48*n.xy,0.,1.));
        spec+=env.rgb*clamp(env.a,0.,1.)*light.y*.7;
    }
    if (light.y>0.) {
        vec3 v=normalize(vec3(0.,0.,5.26)-pointView);
        vec3 r=reflect(-v,n);
        // Two studio strip lights and a broad fill reflected in the rounded edge.
        float u=dot(r.xy,axis);
        float width=min(.55,.36*fwidth(u));
        vec2 spread=sqrt(vec2(.0016,.0036)+width*width);
        vec2 delta=(vec2(u)-vec2(.46,-.72))/spread;
        float strips=dot(exp(-delta*delta),vec2(.04,.043)/spread);
        float rim=pow(1.-clamp(dot(n,v),0.,1.),3.);
        spec+=mix(vec3(1.),base,.26)*light.y*(strips*(.6+.4*rim)+.13*rim);
    }
    gl_FragColor=vec4(base*diffuse+spec,1.);
}
)GLSL";

    bool prepareSigil() {
        imported.clear();
        if (!program) program=LinkedProgram::acquire("mesh-sigil-v2",[]{return VideoProgram::link(vertex,fragment);});
        if (!program || !program->id) return false;
        if (sigilLoc.program!=program->id) {
            auto u=[&](const char* key){return glGetUniformLocation(program->id,key);};
            sigilLoc={program->id,u("videoMap"),u("textured"),u("fit"),u("angles"),u("light"),u("partAngles"),
                      u("renderPass"),u("videoMode"),u("idColor")};
        }
        if (!sigil) {
            glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
            sigil=loadSigilGpu();
            glPopClientAttrib();
        }
        return bool(sigil);
    }

    // Independent of the video graph and performance transforms. The widget caches
    // the blit, while the VBO, material textures and scratch tile are shared per GL context.
    void thumbnail(Vec viewport) {
        if (viewport.x<1.f || viewport.y<1.f) return;
        ScopedGlState state;
        glClearColor(.055f,.06f,.08f,1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (!source.loadError.empty()) return;
        const auto& scene=source.scene;
        if (scene ? !imported.prepare(scene) : !prepareSigil()) return;
        constexpr Size size{208,208};
        auto* tile=thumbnailScratch.get(size,GL_RGBA8);
        if (!tile) return;
        glBindFramebuffer(GL_FRAMEBUFFER,tile->color.fbo);
        glViewport(0,0,size.width,size.height);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClearDepth(1.);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        std::array<float,15> pose{0,0,0,.88f,-32,.75f};
        if (scene) {
            const int part=source.selection.part;
            const auto& b=part<0 ? scene->bounds : scene->parts.at(part).bounds;
            // Look down on flat XZ meshes such as floors.
            if (b.high[1]-b.low[1] < .35f*(b.high[2]-b.low[2])) pose[0]=33.f;
            imported.draw(size,0,part,-1,pose,source.selection.reflections);
        } else drawSigil(size,0,pose,{});
        glBindFramebuffer(GL_READ_FRAMEBUFFER,tile->color.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,state.drawFramebuffer);
        glBlitFramebuffer(0,0,size.width,size.height,0,0,int(viewport.x),int(viewport.y),GL_COLOR_BUFFER_BIT,GL_LINEAR);
    }

    Frame evaluate(const RenderContext& context,int output) {
        const auto clearRev=source.historyClearRevision.load(std::memory_order_relaxed);
        const int delayMode=source.selection.videoDelay>0 ? 1 : 0;
        if (clearRev!=lastHistoryClear || delayMode!=lastDelayMode) {
            lastHistoryClear=clearRev;
            lastDelayMode=delayMode;
            clearHistory();
        }
        if (output || source.isBypassed()) {
            clearHistory();
            return {};
        }
        if (!source.loadError.empty()) return {{},"GLB unavailable. Reload the model in Mesh."};
        const auto& scene=source.scene;
        const auto& selected=source.selection;
        const Mesh::LiveMod liveMod=source.currentLiveMod();
        const bool videoAppliesAll = selected.videoMode==GlbDraw::VIDEO_REFLECT || selected.videoMode==GlbDraw::VIDEO_DISPLACE;
        const bool skipVideo=scene && selected.material<0 && !videoAppliesAll;
        const bool delayed=delayMode>0 && !skipVideo;
        if (!delayed && hasHistory) clearHistory();
        if (delayed) {
            const auto& graph=context.offline ? context.offline->graph : LiveRoutes::current().graph;
            const auto* connected=graph.source({source.graphId(),Mesh::VIDEO});
            const auto endpoint=connected ? *connected : GraphOutput{-1,-1};
            if (!(historySource==endpoint) || !(historyFormat==context.format) || context.time<historyTime)
                clearHistory();
            historySource=endpoint;
            historyFormat=context.format;
        }
        const auto video=skipVideo ? Frame{} :
            (delayed ? (hasHistory ? Frame{history.texture,nullptr,0} : Frame{})
                     : readSampledVideo(GraphInput{source.graphId(),Mesh::VIDEO},context));
        if (video.error) return video;
        const bool textured=video.texture.id!=0;
        const Size size=context.format.canvas(textured ? video.texture.size : Size{1280,720});
        std::array<float,15> values;
        for (int i=0;i<15;i++) values[i]=source.value(i);
        const int effPart = (scene && liveMod.partOverride>=-1 && liveMod.partOverride<int(scene->parts.size()))
            ? liveMod.partOverride : selected.part;
        int activeAnim = -1;
        if (scene && scene->hasAnimation()) {
            const int candidate = (liveMod.clipOverride>=0 && size_t(liveMod.clipOverride)<scene->animations.size())
                ? liveMod.clipOverride : selected.animation;
            if (candidate>=0 && size_t(candidate)<scene->animations.size()) activeAnim = candidate;
        }
        float animSec = -1.f;
        int prevAnim = -1;
        float prevSec = -1.f, blendAlpha = 1.f;
        const auto restart=source.clockRestart.load(std::memory_order_relaxed);
        const bool synced=activeAnim>=0 && selected.clockBeats>0 && context.format.clock>=0.;
        const double clock=synced ? context.format.clock : -1.;
        if (!synced || clock<previousClock || clockMaster!=context.format.master)
            clockOrigin=0.;
        // The first synced frame follows the master. Later triggers and one-shot
        // clip changes start a fresh traversal at the current project pulse.
        if (synced && previousClock>=0. && (restart!=seenClockRestart ||
                (selected.animMode==Mesh::ANIM_ONE_SHOT && activeAnim!=clockClip)))
            clockOrigin=clock;
        previousClock=clock;
        clockMaster=context.format.master;
        clockClip=activeAnim;
        seenClockRestart=restart;
        if (!synced) source.lastClockedAnimSec.store(-1.f,std::memory_order_relaxed);
        if (activeAnim>=0) {
            const float dur = scene->animations[activeAnim].duration;
            if (synced && dur>1e-6f) {
                const double phase=(clock-clockOrigin)/selected.clockBeats + source.currentPhaseOffset();
                const double cycle=selected.animMode==Mesh::ANIM_PING_PONG ? 2. : 1.;
                const double head=selected.animMode==Mesh::ANIM_ONE_SHOT
                    ? std::clamp(phase,0.,1.) : clipHead(std::fmod(phase,cycle));
                animSec=float(head*dur);
                source.lastClockedAnimSec.store(animSec, std::memory_order_relaxed);
            } else {
                source.lastClockedAnimSec.store(-1.f, std::memory_order_relaxed);
                animSec = float(source.currentAnimTime());
            }
            const int pc = source.currentPrevClip();
            const float ba = source.currentBlendAlpha();
            if (pc>=0 && size_t(pc)<scene->animations.size() && ba<0.9999f) {
                prevAnim = pc;
                prevSec = source.currentPrevTime();
                blendAlpha = ba;
            }
        }
        // Unversioned live textures can change in place on every frame.
        const bool sameVideo=!delayed && (textured ? video.version && video.version==lastVideo : !lastVideo);
        if (version && lastRevision==source.revision && sameVideo && size==target.texture.size &&
            values==last && liveMod==lastMod && activeAnim==lastActiveAnim && animSec==lastAnimSec &&
            prevAnim==lastPrevAnim && prevSec==lastPrevSec && blendAlpha==lastBlendAlpha)
            return {target.texture,nullptr,version};
        version=0;
        lastRevision=source.revision;
        {
            ScopedGlState state;
            if (scene) {
                if(!imported.prepare(scene)) return {{},"Cannot upload GLB model or textures"};
            } else if (!prepareSigil())
                return {{},(program && program->id) ? "Cannot load the bundled Signal Cult GLB" : "Mesh shader unavailable"};
            const bool hasBlend=scene && selected.renderPass==GlbDraw::PASS_BEAUTY &&
                std::any_of(scene->batches.begin(),scene->batches.end(),
                [&](const auto& b){
                    return (effPart<0 || b.part==effPart) && scene->materials[b.material].blend;
                });
            const int factor=size.megapixels()<=2.1 ? 2 : 1;
            const bool separate=factor!=1 || hasBlend;
            const Size work{size.width*factor,size.height*factor};
            if (!target.resize(size,GL_RGBA16)) return {{},"Mesh target unavailable"};
            MeshDepthScratch::Surface* scratch=nullptr;
            if (separate) {
                releaseDepth();
                scratch=supersampledScratch.get(work,GL_RGBA16);
                if (!scratch) return {{},"Mesh antialias buffer unavailable"};
                glBindFramebuffer(GL_FRAMEBUFFER,scratch->color.fbo);
            } else {
                supersampledScratch.release();
                glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
                if (depthTarget!=target.fbo || depthSize!=work || !depth) {
                    GLint previous=0;
                    glGetIntegerv(GL_RENDERBUFFER_BINDING,&previous);
                    if (!depth) glGenRenderbuffers(1,&depth);
                    glBindRenderbuffer(GL_RENDERBUFFER,depth);
                    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,work.width,work.height);
                    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
                    glBindRenderbuffer(GL_RENDERBUFFER,previous);
                    if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
                        releaseDepth();
                        target.release();
                        return {{},"Mesh depth buffer unavailable"};
                    }
                    stats.bytes-=depthBytes;
                    depthBytes=uint64_t(work.width)*work.height*4;
                    stats.bytes+=depthBytes;
                    depthTarget=target.fbo;
                    depthSize=work;
                }
            }
            glViewport(0,0,work.width,work.height);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
            glDepthMask(GL_TRUE);
            glClearDepth(1.);
            glClearColor(0,0,0,0);
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            GlbDraw::DrawOptions opt;
            opt.videoMode=selected.videoMode;
            opt.renderPass=selected.renderPass;
            opt.renderStyle=selected.renderStyle;
            opt.displaceAmt=liveMod.displace;
            opt.emissiveGain=liveMod.emissive;
            opt.fov=liveMod.fov;
            opt.clipEnabled=liveMod.clipEnabled;
            opt.clipPlane=liveMod.clipPlane;
            opt.uvScroll={liveMod.uvScrollX,liveMod.uvScrollY};
            opt.explode=liveMod.explode;
            if(scene) {
                const glb::Pose* posePtr=nullptr;
                if(scene->dynamic()) {
                    if(prevAnim>=0 && blendAlpha<0.9999f)
                        glb::evaluateBlendedPose(*scene,prevAnim,prevSec,activeAnim,animSec,blendAlpha,animPose);
                    else
                        glb::evaluatePose(*scene,activeAnim,activeAnim>=0 ? animSec : 0.f,animPose);
                    if(liveMod.hasMorph && scene->hasMorphs()) {
                        for(auto& wg:animPose.morphWeights)
                            for(size_t k=0;k<std::min<size_t>(wg.size(),4);k++)
                                wg[k]=std::clamp(wg[k]+liveMod.morph[k],0.f,1.f);
                    }
                    posePtr=&animPose;
                }
                imported.draw(size,video.texture.id,effPart,selected.material,values,selected.reflections,posePtr,&opt);
            } else drawSigil(size,video.texture.id,values,opt);
            if (separate) {
                if (!context.program.initialize()) return {{},"Mesh resolve shader unavailable"};
                glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
                glViewport(0,0,size.width,size.height);
                glDisable(GL_DEPTH_TEST);
                context.program.draw(Pass::ScatterResolve,size,scratch->color.texture);
            }
        }
        last=values;
        lastMod=liveMod;
        lastActiveAnim=activeAnim;
        lastAnimSec=animSec;
        lastPrevAnim=prevAnim;
        lastPrevSec=prevSec;
        lastBlendAlpha=blendAlpha;
        lastVideo=textured ? video.version : 0;
        version=(delayed || (textured && !video.version)) ? 0 : contentVersion();
        Frame out{target.texture,nullptr,version};
        if (delayed && historyTime!=context.time) {
            publishedTime=context.time;
            publishedFrame=out;
            const auto ret=readSampledVideo(GraphInput{source.graphId(),Mesh::VIDEO},context);
            publishedTime=std::numeric_limits<double>::quiet_NaN();
            if (ret.error) {
                clearHistory();
                return ret;
            }
            historyTime=context.time;
            if (ret.texture.id) {
                ScopedGlState copyState;
                if (!context.program.initialize() || !history.resize(ret.texture.size,GL_RGBA16)) {
                    clearHistory();
                    return {{},"Mesh feedback buffer unavailable"};
                }
                glBindFramebuffer(GL_FRAMEBUFFER,history.fbo);
                glViewport(0,0,ret.texture.size.width,ret.texture.size.height);
                context.program.draw(Pass::MediaResize,ret.texture.size,ret.texture,{},0,1.f,1.f,0.f,0.f);
                hasHistory=true;
            } else {
                clearHistory();
                historyTime=context.time;
            }
        }
        return out;
    }

    void drawSigil(Size size,GLuint videoId,const std::array<float,15>& values,const GlbDraw::DrawOptions& opt) {
        ++stats.passes;
        glUseProgram(program->id);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,videoId);
        glUniform1i(sigilLoc.videoMap,0);
        glUniform1i(sigilLoc.textured,videoId!=0);
        glUniform1i(sigilLoc.renderPass,opt.renderPass);
        glUniform1i(sigilLoc.videoMode,opt.videoMode);
        constexpr float rad=.01745329252f;
        const float scale=values[3]*std::min(size.width,size.height);
        glUniform2f(sigilLoc.fit,scale/size.width,scale/size.height);
        glUniform3f(sigilLoc.angles,values[0]*rad,values[1]*rad,values[2]*rad);
        glUniform2f(sigilLoc.light,values[4]*rad,values[5]);
        if (opt.renderStyle==GlbDraw::STYLE_WIREFRAME) {
            glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
            glLineWidth(1.5f);
        } else if (opt.renderStyle==GlbDraw::STYLE_POINTS) {
            glPolygonMode(GL_FRONT_AND_BACK,GL_POINT);
            glPointSize(3.f);
        }
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glBindBuffer(GL_ARRAY_BUFFER,sigil->buffer);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3,GL_FLOAT,36,nullptr);
        glNormalPointer(GL_FLOAT,36,reinterpret_cast<void*>(12));
        glColorPointer(3,GL_FLOAT,36,reinterpret_cast<void*>(24));
        for (int i=0;i<3;i++) {
            const auto* a=values.data()+6+i*3;
            glUniform3f(sigilLoc.partAngles,a[0]*rad,a[1]*rad,a[2]*rad);
            if (opt.renderPass==GlbDraw::PASS_PART_ID) {
                const auto rgb=GlbDraw::idRgb(i);
                glUniform3fv(sigilLoc.idColor,1,rgb.data());
            }
            glDrawArrays(GL_TRIANGLES,sigil->first[i],sigil->first[i+1]-sigil->first[i]);
        }
        if (opt.renderStyle!=GlbDraw::STYLE_SOLID) {
            glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            glLineWidth(1.f);
            glPointSize(1.f);
        }
        glBindBuffer(GL_ARRAY_BUFFER,0);
        glPopClientAttrib();
    }
};

struct MeshPanel : VideoNode {
    std::unique_ptr<MeshEvaluator> evaluator;
    MeshEvaluator& renderer() {
        if (!evaluator) evaluator=std::make_unique<MeshEvaluator>(*static_cast<Mesh*>(module));
        return *evaluator;
    }
    struct ModelTile : widget::OpenGlWidget {
        MeshPanel& panel;
        explicit ModelTile(MeshPanel& owner) : panel(owner) {
            box=math::Rect({63,287},{50,50});
            dirtyOnSubpixelChange=false;
        }
        void step() override { FramebufferWidget::step(); }
        void drawFramebuffer() override { panel.renderer().thumbnail(getFramebufferSize()); }
    };
    ModelTile* tile=nullptr;
    inline static constexpr const char* labels[]={"ALL X","ALL Y","ALL Z","SCALE","LIGHT","REFLECT",
            "RING L X","RING L Y","RING L Z","RING R X","RING R Y","RING R Z","SIGNAL X","SIGNAL Y","SIGNAL Z"};
    Caption* captions[15]{};
    uint64_t displayed=~uint64_t(0);
    static void restoreLogo(Mesh* target) {
        if(!target) return;
        Mesh::Selection next;
        next.videoDelay=target->selection.videoDelay;
        next.videoMode=target->selection.videoMode;
        next.renderPass=target->selection.renderPass;
        next.renderStyle=target->selection.renderStyle;
        target->apply(next,true);
    }
    static void browse(int64_t id) {
        auto* filters=osdialog_filters_parse("GLB:glb");
        char* path=osdialog_file(OSDIALOG_OPEN,nullptr,nullptr,filters);
        osdialog_filters_free(filters);
        if(path) {
            std::string file=path;
            std::free(path);
            if(auto* m=sc::findModule<Mesh>(id)) {
                auto next=m->selection;
                if (m->loadError.empty() && next.path!=file) {
                    next.sceneIndex=-1; next.part=-1; next.material=-2; next.animation=-2;
                    next.reflections.clear();
                }
                next.path=file;
                m->apply(next,true,true);
            }
        }
    }
    static void populateVideoModeMenu(ui::Menu* menu,int64_t id) {
        menu->addChild(createMenuLabel("VIDEO input mode"));
        for(int mode=0;mode<4;++mode) {
            menu->addChild(createCheckMenuItem(Mesh::videoModeLabels[mode],"",[id,mode]{
                auto* target=sc::findModule<Mesh>(id);
                return target && target->selection.videoMode==mode;
            },[id,mode]{
                auto* target=sc::findModule<Mesh>(id);
                if(!target) return;
                auto next=target->selection;
                next.videoMode=mode;
                target->apply(next,true);
            }));
        }
    }
    static void populateSceneMenu(ui::Menu* menu,int64_t id) {
        auto* m=sc::findModule<Mesh>(id);
        if(!m || !m->scene) return;
        menu->addChild(createMenuLabel("GLB scene"));
        const auto& names=m->scene->sceneNames;
        for(int i=0;i<int(names.size());++i) {
            menu->addChild(createCheckMenuItem(names[i],"",[id,i]{
                auto* target=sc::findModule<Mesh>(id);
                return target && target->scene && target->scene->activeScene==i;
            },[id,i]{
                auto* target=sc::findModule<Mesh>(id);
                if(!target || !target->scene || target->scene->activeScene==i) return;
                auto next=target->selection;
                next.sceneIndex=i; next.part=-1; next.material=-2; next.animation=-2; next.reflections.clear();
                target->apply(next,true);
            }));
        }
    }
    static void populateModelInfoMenu(ui::Menu* menu,int64_t id) {
        auto* m=sc::findModule<Mesh>(id);
        if(!m || !m->scene) return;
        const auto& s=*m->scene;
        const size_t tris=s.indices.size()/3;
        int maxW=0,maxH=0;
        for(const auto& img:s.images) { maxW=std::max(maxW,img.width); maxH=std::max(maxH,img.height); }
        menu->addChild(createMenuLabel(string::f("Geometry: %zu tris · %zu verts",tris,s.vertices.size())));
        if(s.images.empty()) menu->addChild(createMenuLabel("Textures: none"));
        else menu->addChild(createMenuLabel(string::f("Textures: %zu (max %dx%d)",s.images.size(),maxW,maxH)));
        if(!s.generator.empty()) menu->addChild(createMenuLabel("Generator: "+s.generator));

        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel(string::f("Scenes (%zu)",s.sceneNames.size())));
        for(size_t i=0;i<s.sceneNames.size();++i) {
            const std::string tag=(int(i)==s.activeScene) ? "active" : "";
            menu->addChild(createMenuItem(s.sceneNames[i],tag,[id,i]{
                auto* target=sc::findModule<Mesh>(id);
                if(!target || !target->scene || target->scene->activeScene==int(i)) return;
                auto next=target->selection;
                next.sceneIndex=int(i); next.part=-1; next.material=-2; next.animation=-2; next.reflections.clear();
                target->apply(next,true);
            }));
        }

        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel(string::f("Objects / Parts (%zu)",s.parts.size())));
        for(size_t i=0;i<s.parts.size();++i)
            menu->addChild(createMenuLabel("  "+std::to_string(i+1)+". "+s.parts[i].name));

        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel(string::f("Materials (%zu)",s.materials.size())));
        for(const auto& mat:s.materials) {
            std::string flags;
            auto addFlag=[&](const char* f){ if(!flags.empty()) flags+=" · "; flags+=f; };
            if(mat.display) addFlag("SC_DISPLAY");
            if(mat.unlit) addFlag("Unlit");
            if(mat.blend) addFlag("Blend");
            else if(mat.cutoff>=0.f) addFlag("Mask");
            if(mat.normal.image>=0) addFlag("Norm");
            if(mat.mr.image>=0) addFlag("PBR");
            if(mat.emissive.image>=0 || mat.emissiveFactor[0]>0.f || mat.emissiveFactor[1]>0.f || mat.emissiveFactor[2]>0.f)
                addFlag("Emis");
            if(mat.ao.image>=0) addFlag("AO");
            menu->addChild(createMenuLabel("  "+mat.name+(flags.empty()?"":"  ["+flags+"]")));
        }

        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel(string::f("Animations (%zu)",s.animations.size())));
        if(s.animations.empty()) menu->addChild(createMenuLabel("  None"));
        for(const auto& anim:s.animations) {
            std::string tags;
            auto addTag=[&](const char* f){ if(!tags.empty()) tags+="+"; tags+=f; };
            if(anim.hasTrs) addTag("TRS");
            if(anim.hasSkin) addTag("Skin");
            if(anim.hasMorph) addTag("Morph");
            menu->addChild(createMenuLabel(string::f("  %s  (%.2f s%s%s)",
                anim.name.c_str(),anim.duration,tags.empty()?"":" · ",tags.c_str())));
        }

        if(!s.skins.empty()) {
            menu->addChild(new ui::MenuSeparator);
            menu->addChild(createMenuLabel(string::f("Skins (%zu)",s.skins.size())));
            for(size_t i=0;i<s.skins.size();++i)
                menu->addChild(createMenuLabel(string::f("  Skin %zu: %zu active joints",i+1,s.skins[i].joints.size())));
        }
        if(!s.morphNames.empty()) {
            menu->addChild(new ui::MenuSeparator);
            menu->addChild(createMenuLabel(string::f("Morph targets (%zu)",s.morphNames.size())));
            for(size_t i=0;i<s.morphNames.size();++i)
                menu->addChild(createMenuLabel(string::f("  #%zu %s",i+1,s.morphNames[i].c_str())));
        }
        if(!s.cameras.empty()) {
            menu->addChild(new ui::MenuSeparator);
            menu->addChild(createMenuLabel(string::f("Cameras (%zu)",s.cameras.size())));
            for(const auto& cam:s.cameras) {
                const std::string desc=cam.orthographic ? "Ortho" : string::f("Persp %.0f°",cam.fovDeg);
                menu->addChild(createMenuLabel("  "+cam.name+"  ("+desc+")"));
            }
        }
    }
    static void choose(int64_t id,bool parts) {
        auto* m=sc::findModule<Mesh>(id);
        if(!m) return;
        auto* menu=createMenu();
        if(!m->scene) {
            if(!parts) populateVideoModeMenu(menu,id);
            return;
        }
        if(parts && m->scene->sceneNames.size()>1) {
            populateSceneMenu(menu,id);
            menu->addChild(new ui::MenuSeparator);
        }
        menu->addChild(createMenuLabel(parts?"Visible object":"Target material for VIDEO"));
        auto& s=*m->scene;
        const int count=parts?int(s.parts.size()):int(s.materials.size());
        for(int i=-1;i<count;i++) {
            std::string title=i<0 ? (parts?"All objects":"Original textures") :
                (parts?s.parts[i].name:s.materials[i].name);
            if(!parts && i>=0 && !Mesh::usesMaterial(s,m->selection.part,i)) continue;
            menu->addChild(createCheckMenuItem(title,"",[id,i,parts]{
                auto* target=sc::findModule<Mesh>(id);
                return target && (parts?target->selection.part:target->selection.material)==i;
            },[id,i,parts]{
                auto* target=sc::findModule<Mesh>(id);
                if(!target || !target->scene) return;
                auto next=target->selection;
                if(parts) {
                    next.part=i;
                    if(i>=0 && next.material>=0 && !Mesh::usesMaterial(*target->scene,i,next.material))
                        next.material=Mesh::firstUsedMaterial(*target->scene,i);
                } else next.material=i;
                target->apply(next,true);
            }));
        }
        if(!parts) {
            menu->addChild(new ui::MenuSeparator);
            populateVideoModeMenu(menu,id);
        }
    }
    static void populateAnimationMenu(ui::Menu* menu,int64_t id) {
        auto* m=sc::findModule<Mesh>(id);
        if(!m || !m->scene || !m->scene->hasAnimation()) {
            menu->addChild(createMenuLabel("No GLB animations in model"));
            return;
        }
        menu->addChild(createMenuLabel("Animation clip"));
        menu->addChild(createCheckMenuItem("Off (rest pose)","",[id]{
            auto* target=sc::findModule<Mesh>(id);
            return target && target->selection.animation<0;
        },[id]{
            auto* target=sc::findModule<Mesh>(id);
            if(!target) return;
            auto next=target->selection;
            next.animation=-1;
            target->apply(next,true);
        }));
        const auto& anims=m->scene->animations;
        for(int i=0;i<int(anims.size());++i) {
            const std::string right=string::f("%.2f s",anims[i].duration);
            menu->addChild(createCheckMenuItem(anims[i].name,right,[id,i]{
                auto* target=sc::findModule<Mesh>(id);
                return target && target->selection.animation==i;
            },[id,i]{
                auto* target=sc::findModule<Mesh>(id);
                if(!target) return;
                auto next=target->selection;
                next.animation=i;
                target->apply(next,true);
            }));
        }
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel("Playback mode"));
        for(int mode=0;mode<3;++mode) {
            menu->addChild(createCheckMenuItem(Mesh::animModeLabels[mode],"",[id,mode]{
                auto* target=sc::findModule<Mesh>(id);
                return target && target->selection.animMode==mode;
            },[id,mode]{
                auto* target=sc::findModule<Mesh>(id);
                if(!target) return;
                auto next=target->selection;
                next.animMode=mode;
                target->apply(next,true);
            }));
        }
        menu->addChild(new ui::MenuSeparator);
        const std::string clockRight=m->selection.clockBeats>0
            ? std::to_string(m->selection.clockBeats)+(m->selection.clockBeats==1?" pulse":" pulses")
            : "Free";
        menu->addChild(createSubmenuItem("Clock sync (Format Master)",clockRight,[id](ui::Menu* sub){
            for(int beats:Mesh::clockOptions) {
                const std::string label=beats==0 ? "Free (SPEED)"
                    : std::to_string(beats)+(beats==1?" pulse":" pulses");
                sub->addChild(createCheckMenuItem(label,"",[id,beats]{
                    auto* target=sc::findModule<Mesh>(id);
                    return target && target->selection.clockBeats==beats;
                },[id,beats]{
                    auto* target=sc::findModule<Mesh>(id);
                    if(!target) return;
                    auto next=target->selection;
                    next.clockBeats=beats;
                    target->apply(next,true);
                }));
            }
        }));
        const std::string cfRight=m->selection.crossfade>0.f ? string::f("%.2f s",m->selection.crossfade) : "Off";
        menu->addChild(createSubmenuItem("Clip crossfade",cfRight,[id](ui::Menu* sub){
            for(float sec:Mesh::crossfadeOptions) {
                const std::string label=sec<=0.f ? "Off" : string::f("%.2f s",sec);
                sub->addChild(createCheckMenuItem(label,"",[id,sec]{
                    auto* target=sc::findModule<Mesh>(id);
                    return target && std::abs(target->selection.crossfade-sec)<1e-3f;
                },[id,sec]{
                    auto* target=sc::findModule<Mesh>(id);
                    if(!target) return;
                    auto next=target->selection;
                    next.crossfade=sec;
                    target->apply(next,true);
                }));
            }
        }));
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuItem("Restart animation","",[id]{
            if(auto* target=sc::findModule<Mesh>(id)) target->restartAnimation();
        }));
    }
    static void chooseAnimation(int64_t id) {
        auto* menu=createMenu();
        populateAnimationMenu(menu,id);
    }
    void appendContextMenu(ui::Menu* menu) override {
        VideoNode::appendContextMenu(menu);
        if(!module) return;
        const auto id=module->id;
        auto* mesh=static_cast<Mesh*>(module);
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuItem("Load GLB…","",[id]{browse(id);}));
        if(mesh->scene) {
            if(mesh->scene->sceneNames.size()>1) {
                const std::string cur=mesh->scene->sceneNames[mesh->scene->activeScene];
                menu->addChild(createSubmenuItem("GLB scene",cur,[id](ui::Menu* sub){
                    populateSceneMenu(sub,id);
                }));
            }
            const std::string infoSummary=string::f("%zu objs · %zu anims",
                mesh->scene->parts.size(),mesh->scene->animations.size());
            menu->addChild(createSubmenuItem("Model info",infoSummary,[id](ui::Menu* sub){
                populateModelInfoMenu(sub,id);
            }));
        }
        if(mesh->scene && mesh->scene->hasAnimation()) {
            const int clip=mesh->selection.animation;
            const std::string right=clip>=0 && size_t(clip)<mesh->scene->animations.size()
                ? mesh->scene->animations[clip].name : "Off";
            menu->addChild(createSubmenuItem("Animation",right,[id](ui::Menu* sub){
                populateAnimationMenu(sub,id);
            }));
        }
        menu->addChild(createSubmenuItem("VIDEO input mode",Mesh::videoModeLabels[mesh->selection.videoMode],
            [id](ui::Menu* sub){ populateVideoModeMenu(sub,id); }));
        menu->addChild(createSubmenuItem("Render pass",Mesh::renderPassLabels[mesh->selection.renderPass],
            [id](ui::Menu* sub){
                for(int pass=0;pass<4;++pass) {
                    sub->addChild(createCheckMenuItem(Mesh::renderPassLabels[pass],"",[id,pass]{
                        auto* target=sc::findModule<Mesh>(id);
                        return target && target->selection.renderPass==pass;
                    },[id,pass]{
                        auto* target=sc::findModule<Mesh>(id);
                        if(!target) return;
                        auto next=target->selection;
                        next.renderPass=pass;
                        target->apply(next,true);
                    }));
                }
            }));
        menu->addChild(createSubmenuItem("Render style",Mesh::renderStyleLabels[mesh->selection.renderStyle],
            [id](ui::Menu* sub){
                for(int st=0;st<3;++st) {
                    sub->addChild(createCheckMenuItem(Mesh::renderStyleLabels[st],"",[id,st]{
                        auto* target=sc::findModule<Mesh>(id);
                        return target && target->selection.renderStyle==st;
                    },[id,st]{
                        auto* target=sc::findModule<Mesh>(id);
                        if(!target) return;
                        auto next=target->selection;
                        next.renderStyle=st;
                        target->apply(next,true);
                    }));
                }
            }));
        if(mesh->scene) {
            menu->addChild(createSubmenuItem("Material reflections","",[id](ui::Menu* list){
                auto* m=sc::findModule<Mesh>(id);
                if(!m || !m->scene) return;
                const auto revision=m->revision;
                list->addChild(createMenuLabel("Multiplier for REFLECT"));
                for(size_t i=0;i<m->scene->materials.size();++i) {
                    if(!Mesh::usesMaterial(*m->scene,-1,int(i))) continue;
                    const auto name=m->scene->materials[i].name;
                    const auto percent=std::to_string(int(std::round(100*m->selection.reflection(i))))+"%";
                    list->addChild(createSubmenuItem(name,percent,[id,i,revision](ui::Menu* choices){
                        for(int p:{0,5,10,25,50,75,100,125,150,175,200}) {
                            choices->addChild(createCheckMenuItem(std::to_string(p)+"%","",[id,i,p]{
                                auto* target=sc::findModule<Mesh>(id);
                                return target && target->selection.reflection(i)==p/100.f;
                            },[id,i,p,revision]{
                                auto* target=sc::findModule<Mesh>(id);
                                if(!target || target->revision!=revision) return;
                                auto next=target->selection;
                                if(next.reflections.size()<=i) next.reflections.resize(i+1,1.f);
                                next.reflections[i]=p/100.f;
                                target->apply(next,true);
                            }));
                        }
                    }));
                }
                list->addChild(createMenuItem("Reset all to 100%","",[id,revision]{
                    auto* target=sc::findModule<Mesh>(id);
                    if(!target || target->revision!=revision) return;
                    auto next=target->selection;
                    next.reflections.clear();
                    target->apply(next,true);
                }));
            }));
        }
        menu->addChild(createCheckMenuItem("Video delay (1 frame · feedback)","",[id]{
            auto* target=sc::findModule<Mesh>(id);
            return target && target->selection.videoDelay>0;
        },[id]{
            auto* target=sc::findModule<Mesh>(id);
            if(!target) return;
            auto next=target->selection;
            next.videoDelay=next.videoDelay>0 ? 0 : 1;
            target->apply(next,true);
        }));
        if(mesh->selection.videoDelay>0) {
            menu->addChild(createMenuItem("Clear feedback history","",[id]{
                if(auto* target=sc::findModule<Mesh>(id))
                    target->historyClearRevision.fetch_add(1,std::memory_order_relaxed);
            }));
        }
        menu->addChild(createMenuItem("Restore Signal Cult logo","",[id]{
            restoreLogo(sc::findModule<Mesh>(id));
        }));
    }
    void step() override {
        auto* m=static_cast<Mesh*>(module);
        if(m && m->revision!=displayed) {
            if (tile) tile->setDirty();
            for(int i=6;i<15;i++) captions[i]->text=m->scene?Mesh::importedLabels[i-6]:labels[i];
            displayed=m->revision;
        }
        VideoNode::step();
    }
    explicit MeshPanel(Mesh* m) : VideoNode(m,36,"Mesh") {
        for (int col=0;col<3;col++) {
            addChild(new Section({{inset+180.f*col,48},{156,102}},Section::Controls,3));
            addChild(new Section({{inset+180.f*col,158},{156,68}},Section::Controls,2));
            addChild(new Section({{inset+180.f*col,236},{156,38}},Section::Controls,1));
        }
        for (int i=0;i<15;i++) {
            float x=180*(i<6 ? i%3 : (i-6)/3);
            float y=i<6 ? 175+34*(i/3) : 65+34*(i%3);
            addInput(createInputCentered<CvPort>({x+31,y},m,i));
            auto knobs = sc::ui::addCvKnobPair(*this,{x+149.f,y},m,i,15+i,
                [m,i]{return m?m->visual(i):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
            registerCvRow(getInput(i), x+149.f, knobs);
            captions[i]=new Caption({x+49,y},labels[i],NVG_ALIGN_LEFT);
            addChild(captions[i]);
        }
        // Animation control row: PHASE + CV, SPEED + CV, RST trigger + Clip selector.
        addInput(createInputCentered<CvPort>({31,255},m,Mesh::ANIM_PHASE_IN));
        auto knobs = sc::ui::addCvKnobPair(*this,{149.f,255},m,Mesh::ANIM_PHASE,Mesh::ANIM_PHASE_CV,
            [m]{return m?m->animVisual(false):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
        registerCvRow(getInput(Mesh::ANIM_PHASE_IN), 149.f, knobs);
        addChild(new Caption({49,255},"PHASE",NVG_ALIGN_LEFT));

        addInput(createInputCentered<CvPort>({211,255},m,Mesh::ANIM_SPEED_IN));
        auto speedKnobs = sc::ui::addCvKnobPair(*this,{329.f,255},m,Mesh::ANIM_SPEED,Mesh::ANIM_SPEED_CV,
            [m]{return m?m->animVisual(true):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
        registerCvRow(getInput(Mesh::ANIM_SPEED_IN), 329.f, speedKnobs);
        addChild(new Caption({229,255},"SPEED",NVG_ALIGN_LEFT));

        addInput(createInputCentered<CvPort>({391,255},m,Mesh::ANIM_TRIG_IN));
        addChild(new Caption({406,255},"RST",NVG_ALIGN_LEFT));
        selectionButton(*this,{430,243},{92,24},[this]()->std::string{
            auto* target=static_cast<Mesh*>(module);
            if(!target || !target->scene || !target->scene->hasAnimation()) return "No anim";
            const int live=target->currentLiveClip();
            const int i=(live>=0 && size_t(live)<target->scene->animations.size()) ? live : target->selection.animation;
            if(i<0 || size_t(i)>=target->scene->animations.size()) return "Anim: Off";
            return target->scene->animations[i].name;
        },[this]{if(module) chooseAnimation(module->id);})->symbol("animation");

        addChild(new Section({{62,286},{52,52}},Section::Glass));
        if (m) addChild(tile=new ModelTile(*this));
        selectionButton(*this,{120,286},{24,24},[]{return "Load GLB";},
            [this]{if(module) browse(module->id);})->symbol("folder_open",true);
        selectionButton(*this,{150,286},{142,24},[this]()->std::string{
            auto* target=static_cast<Mesh*>(module);
            if(!target || !target->scene) return "Signal Cult";
            const int live=target->currentLivePart();
            const int i=(live>=-1 && live<int(target->scene->parts.size())) ? live : target->selection.part;
            if(i>=0) return target->scene->parts[i].name;
            if(target->scene->sceneNames.size()>1)
                return target->scene->sceneNames[target->scene->activeScene];
            return "All objects";
        },[this]{if(module) choose(module->id,true);})->symbol("category");
        selectionButton(*this,{298,286},{150,24},[this]()->std::string{
            auto* target=static_cast<Mesh*>(module);
            if(!target || !target->scene) return "Video: Logo";
            int i=target->selection.material;
            if(i<0) {
                if(target->selection.videoMode==GlbDraw::VIDEO_REFLECT) return "Reflect: All";
                if(target->selection.videoMode==GlbDraw::VIDEO_DISPLACE) return "Displace: All";
                return "Original textures";
            }
            const char* prefix=target->selection.videoMode==GlbDraw::VIDEO_EMISSIVE ? "Screen: "
                : target->selection.videoMode==GlbDraw::VIDEO_REFLECT ? "Reflect: "
                : target->selection.videoMode==GlbDraw::VIDEO_DISPLACE ? "Displace: "
                : "Video: ";
            return std::string(prefix)+target->scene->materials[i].name;
        },[this]{if(module) choose(module->id,false);})->symbol("palette");
        selectionButton(*this,{454,286},{24,24},[]{return "Model resources";},[id=m?m->id:-1]{
            if(id<0) return;
            auto* menu=createMenu();
            menu->addChild(createMenuItem("Restore Signal Cult logo","",[id]{
                restoreLogo(sc::findModule<Mesh>(id));
            }));
        })->symbol("more_horiz",true);
        struct ModelStatus : widget::TransparentWidget {
            Mesh* target=nullptr;
            sc::ui::PanelIcon info{pluginInstance,"info"};
            void draw(const DrawArgs& args) override {
                const auto color=sc::surfacePalette().mutedInk;
                info.draw(args.vg,{12,11.5f},14,color);
                std::string name="Signal Cult  /  Built-in logo";
                if(target && !target->loadError.empty()) name=target->loadError;
                else if(target && !target->selection.path.empty()) name=target->displayPath;
                nvgSave(args.vg);
                nvgIntersectScissor(args.vg,22,0,336,23);
                drawText(args.vg,{22,11.5f},name,9.5f,NVG_ALIGN_LEFT,color);
                nvgRestore(args.vg);
            }
        };
        auto* status=new ModelStatus;
        status->box={{120,315},{358,23}};
        status->target=m;
        addChild(status);
        inputSection(1);
        videoIn(Mesh::VIDEO,0,"VIDEO");
        videoOut();
    }
    bool samplesOnly(int port,const GraphSnapshot&) const override {
        return module && !module->isBypassed() && port==Mesh::VIDEO;
    }
    Frame render(const RenderContext& context,int output) override {
        if (output==0 && evaluator && evaluator->publishedTime==context.time)
            return evaluator->publishedFrame;
        return VideoNode::render(context,output);
    }
    Frame renderNode(const RenderContext& context,int output) override {
        return renderer().render(context,output);
    }
    void onContextDestroy(const ContextDestroyEvent& event) override {
        evaluator.reset();
        VideoNode::onContextDestroy(event);
    }
};
} // namespace video
