#pragma once
#include <fstream>
#include <filesystem>
#include "glb_draw.hpp"

namespace video {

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
    struct Selection {
        std::string path;
        int part=-1, material=-1;
        std::vector<float> reflections{};
        int videoDelay=0;
        int animation=-2, animMode=ANIM_LOOP;
        float reflection(size_t i) const {
            return i<reflections.size()?reflections[i]:1.f;
        }
        bool operator==(const Selection& other) const {
            return path==other.path && part==other.part && material==other.material &&
                   reflections==other.reflections && videoDelay==other.videoDelay &&
                   animation==other.animation && animMode==other.animMode;
        }
    };
    Selection selection;
    std::shared_ptr<const glb::Scene> scene;
    std::string loadError;
    std::string displayPath;
    uint64_t revision=0;
    std::atomic<uint64_t> historyClearRevision{0};
    std::atomic<float> animDuration{0.f};
    std::atomic<int> animModeAtomic{ANIM_LOOP};
    std::atomic<uint64_t> animResetSerial{0};
    std::atomic<bool> animPhaseConn{false}, animSpeedConn{false};
    TimedValue<float> animPhaseVolt{0.f}, animSpeedVolt{0.f};
    TimedValue<double> animTime{0.0};
    sc::SchmittGate animTrigGate;
    uint64_t lastAnimReset=0;
    double animClock=0.0;
    static inline constexpr const char* importedLabels[]={
        "PART X","PART Y","PART Z","MOVE X","MOVE Y","MOVE Z","SIZE X","SIZE Y","SIZE Z"};
    static inline constexpr const char* animModeLabels[]={"Loop","Ping-Pong","One-shot"};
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
    double currentAnimTime() const {
        return animTime.load(std::memory_order_relaxed);
    }
    void process(const ProcessArgs& args) override {
        VectorControls<15>::process(args);
        const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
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
        const bool trigEdge = animTrigGate.process(inputs[ANIM_TRIG_IN].getNormalVoltage(0.f));
        const float dur = animDuration.load(std::memory_order_relaxed);
        const int mode = animModeAtomic.load(std::memory_order_relaxed);
        const uint64_t resetSerial = animResetSerial.load(std::memory_order_relaxed);
        if (resetSerial != lastAnimReset || trigEdge) {
            lastAnimReset = resetSerial;
            animClock = (mode == ANIM_ONE_SHOT && speed < 0.f) ? double(dur) : 0.0;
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
        if (capture) {
            animPhaseVolt.sampleAt(args.frame);
            animSpeedVolt.sampleAt(args.frame);
            animTime.sampleAt(args.frame);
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
        try {
            if(next.path.empty()) model.reset();
            else if(reload || next.path!=before.path || !model) model=glb::load(next.path,reload);
        } catch(const std::exception& e) {
            if(history) { osdialog_message(OSDIALOG_WARNING,OSDIALOG_OK,e.what());return; }
            error=e.what();
            model.reset();
        }
        if(model) {
            if(next.reflections.size()>model->materials.size()) next.reflections.resize(model->materials.size());
            if(next.part<0 || next.part>=int(model->parts.size())) next.part=-1;
            if(next.material==-2) next.material=firstUsedMaterial(*model,next.part);
            if(next.material<0 || next.material>=int(model->materials.size())) next.material=-1;
            if(next.animation==-2) next.animation=model->animations.empty() ? -1 : 0;
            if(next.animation<0 || next.animation>=int(model->animations.size())) next.animation=-1;
        } else {
            next.animation=-1;
        }
        if(!reload && next==before && model==scene && error==loadError) return;
        const bool animChanged = model!=scene || next.animation!=before.animation;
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
        const float dur=(scene && selection.animation>=0) ? scene->animations[selection.animation].duration : 0.f;
        animDuration.store(dur,std::memory_order_relaxed);
        animModeAtomic.store(selection.animMode,std::memory_order_relaxed);
        if (animChanged) restartAnimation();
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
        if((scene && scene->hasAnimation()) || selection.animation>=0 || selection.animMode!=ANIM_LOOP)
            json_object_set_new(data,"anim",json_pack("[ii]",selection.animation,selection.animMode));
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
            for(size_t i=0;i<json_array_size(values);++i) {
                auto* item=json_array_get(values,i);
                next.reflections.push_back(json_is_number(item)?std::clamp(json_number_value(item),0.,2.):1.);
            }
        }
        next.videoDelay=json_integer_value(json_object_get(data,"videoDelay"))>0 ? 1 : 0;
        json_unpack(json_object_get(data,"anim"),"[ii]",&next.animation,&next.animMode);
        apply(next);
    }
    Mesh() : VectorControls({{{"Rotation X",-180,180,12},{"Rotation Y",-180,180,-28},
        {"Rotation Z",-180,180,0},{"Scale",0,2,.82f},{"Light angle",-180,180,-35},
        {"Reflection",0,2,.85f},
        {"Ring L X",-180,180,0},{"Ring L Y",-180,180,0},{"Ring L Z",-180,180,0},
        {"Ring R X",-180,180,0},{"Ring R Y",-180,180,0},{"Ring R Z",-180,180,0},
        {"Signal X",-180,180,0},{"Signal Y",-180,180,0},{"Signal Z",-180,180,0}}},
        true,false,false,{},4,3) {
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
            if(depth) glDeleteRenderbuffers(1,&depth);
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
    float lastAnimSec=-1.f;
    uint64_t version=0;
    uint64_t lastVideo=0;
    uint64_t lastHistoryClear=0;
    int lastDelayMode=0;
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
// Project in the original sigil coordinates so independently moving pieces
// keep their share of the same image. Blend the three planes at the bevel.
vec3 material(vec3 original) {
    if (!textured) return original;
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
    vec2 axis=vec2(cos(light.x),sin(light.x));
    vec3 key=normalize(vec3(-axis.y,axis.x,1.35));
    float diffuse=.28+.73*max(0.,dot(n,key))+.12*max(0.,dot(n,-key));
    vec3 base=material(paint);
    vec3 spec=vec3(0.);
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
        spec=mix(vec3(1.),base,.26)*light.y*(strips*(.6+.4*rim)+.13*rim);
    }
    gl_FragColor=vec4(base*diffuse+spec,1.);
}
)GLSL";

    bool prepareSigil() {
        imported.clear();
        if (!program) program=LinkedProgram::acquire("mesh-sigil",[]{return VideoProgram::link(vertex,fragment);});
        if (!program || !program->id) return false;
        if (sigilLoc.program!=program->id) {
            auto u=[&](const char* key){return glGetUniformLocation(program->id,key);};
            sigilLoc={program->id,u("videoMap"),u("textured"),u("fit"),u("angles"),u("light"),u("partAngles")};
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
        } else drawSigil(size,0,pose);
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
        const bool skipVideo=scene && selected.material<0;
        const bool delayed=delayMode>0 && !skipVideo;
        if (!delayed && hasHistory) clearHistory();
        const auto video=skipVideo ? Frame{} :
            (delayed ? (hasHistory ? Frame{history.texture,nullptr,0} : Frame{})
                     : readSampledVideo(GraphInput{source.graphId(),Mesh::VIDEO},context));
        if (video.error) return video;
        const bool textured=video.texture.id!=0;
        const Size size=context.format.canvas(textured ? video.texture.size : Size{1280,720});
        std::array<float,15> values;
        for (int i=0;i<15;i++) values[i]=source.value(i);
        const int activeAnim=(scene && selected.animation>=0 && size_t(selected.animation)<scene->animations.size())
            ? selected.animation : -1;
        const float animSec=activeAnim>=0 ? float(source.currentAnimTime()) : -1.f;
        // Unversioned live textures can change in place on every frame.
        const bool sameVideo=!delayed && (textured ? video.version && video.version==lastVideo : !lastVideo);
        if (version && lastRevision==source.revision && sameVideo && size==target.texture.size &&
            values==last && animSec==lastAnimSec)
            return {target.texture,nullptr,version};
        version=0;
        lastRevision=source.revision;
        {
            ScopedGlState state;
            if (scene) {
                if(!imported.prepare(scene)) return {{},"Cannot upload GLB model or textures"};
            } else if (!prepareSigil())
                return {{},(program && program->id) ? "Cannot load the bundled Signal Cult GLB" : "Mesh shader unavailable"};
            const bool hasBlend=scene && std::any_of(scene->batches.begin(),scene->batches.end(),
                [&](const auto& b){
                    return (selected.part<0 || b.part==selected.part) && scene->materials[b.material].blend;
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
            if(scene) {
                const glb::Pose* posePtr=nullptr;
                if(scene->dynamic()) {
                    glb::evaluatePose(*scene,activeAnim,activeAnim>=0 ? animSec : 0.f,animPose);
                    posePtr=&animPose;
                }
                imported.draw(size,video.texture.id,selected.part,selected.material,values,selected.reflections,posePtr);
            } else drawSigil(size,video.texture.id,values);
            if (separate) {
                if (!context.program.initialize()) return {{},"Mesh resolve shader unavailable"};
                glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
                glViewport(0,0,size.width,size.height);
                glDisable(GL_DEPTH_TEST);
                context.program.draw(Pass::ScatterResolve,size,scratch->color.texture);
            }
        }
        last=values;
        lastAnimSec=animSec;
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

    void drawSigil(Size size,GLuint videoId,const std::array<float,15>& values) {
        ++stats.passes;
        glUseProgram(program->id);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,videoId);
        glUniform1i(sigilLoc.videoMap,0);
        glUniform1i(sigilLoc.textured,videoId!=0);
        constexpr float rad=.01745329252f;
        const float scale=values[3]*std::min(size.width,size.height);
        glUniform2f(sigilLoc.fit,scale/size.width,scale/size.height);
        glUniform3f(sigilLoc.angles,values[0]*rad,values[1]*rad,values[2]*rad);
        glUniform2f(sigilLoc.light,values[4]*rad,values[5]);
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
            glDrawArrays(GL_TRIANGLES,sigil->first[i],sigil->first[i+1]-sigil->first[i]);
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
                next.path=file; next.part=-1; next.material=-2; next.animation=-2; next.reflections.clear();
                m->apply(next,true,true);
            }
        }
    }
    static void choose(int64_t id,bool parts) {
        auto* m=sc::findModule<Mesh>(id);
        if(!m || !m->scene) return;
        auto* menu=createMenu();
        menu->addChild(createMenuLabel(parts?"Visible object":"Replace base color with VIDEO"));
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
        if(mesh->scene && mesh->scene->hasAnimation()) {
            const int clip=mesh->selection.animation;
            const std::string right=clip>=0 && size_t(clip)<mesh->scene->animations.size()
                ? mesh->scene->animations[clip].name : "Off";
            menu->addChild(createSubmenuItem("Animation",right,[id](ui::Menu* sub){
                populateAnimationMenu(sub,id);
            }));
        }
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
            sc::ui::addCvKnobPair(*this,{x+62,y},m,i,15+i,
                [m,i]{return m?m->visual(i):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
            captions[i]=new Caption({x+84,y},labels[i],NVG_ALIGN_LEFT);
            addChild(captions[i]);
        }
        // Animation control row: PHASE + CV, SPEED + CV, RST trigger + Clip selector.
        addInput(createInputCentered<CvPort>({31,255},m,Mesh::ANIM_PHASE_IN));
        sc::ui::addCvKnobPair(*this,{62,255},m,Mesh::ANIM_PHASE,Mesh::ANIM_PHASE_CV,
            [m]{return m?m->animVisual(false):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
        addChild(new Caption({84,255},"PHASE",NVG_ALIGN_LEFT));

        addInput(createInputCentered<CvPort>({211,255},m,Mesh::ANIM_SPEED_IN));
        sc::ui::addCvKnobPair(*this,{242,255},m,Mesh::ANIM_SPEED,Mesh::ANIM_SPEED_CV,
            [m]{return m?m->animVisual(true):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
        addChild(new Caption({264,255},"SPEED",NVG_ALIGN_LEFT));

        addInput(createInputCentered<CvPort>({391,255},m,Mesh::ANIM_TRIG_IN));
        addChild(new Caption({406,255},"RST",NVG_ALIGN_LEFT));
        selectionButton(*this,{430,243},{92,24},[this]()->std::string{
            auto* target=static_cast<Mesh*>(module);
            if(!target || !target->scene || !target->scene->hasAnimation()) return "No anim";
            const int i=target->selection.animation;
            if(i<0 || size_t(i)>=target->scene->animations.size()) return "Anim: Off";
            return target->scene->animations[i].name;
        },[this]{if(module) chooseAnimation(module->id);});

        addChild(new Section({{62,286},{52,52}},Section::Glass));
        if (m) addChild(tile=new ModelTile(*this));
        selectionButton(*this,{120,286},{82,24},[]{return "Load GLB";},
            [this]{if(module) browse(module->id);})->menuIndicator=false;
        selectionButton(*this,{208,286},{120,24},[this]()->std::string{
            auto* target=static_cast<Mesh*>(module);
            if(!target || !target->scene) return "Signal Cult";
            int i=target->selection.part;
            return i<0?"All objects":target->scene->parts[i].name;
        },[this]{if(module) choose(module->id,true);});
        selectionButton(*this,{334,286},{144,24},[this]()->std::string{
            auto* target=static_cast<Mesh*>(module);
            if(!target || !target->scene) return "Video: Logo";
            int i=target->selection.material;
            return i<0?"Original textures":"Video: "+target->scene->materials[i].name;
        },[this]{if(module) choose(module->id,false);});
        selectionButton(*this,{120,315},{358,23},[this]()->std::string{
            auto* target=static_cast<Mesh*>(module);
            if(!target || target->selection.path.empty()) return "Signal Cult  /  Built-in logo";
            if(!target->loadError.empty()) return target->loadError;
            return target->displayPath;
        },[this]{if(module) restoreLogo(static_cast<Mesh*>(module));})->menuIndicator=false;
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
