#pragma once

// Experimental adapter for Theia Output on Rack 2.6.6 GL2.
// Only replay the display's image fill, synchronously on Rack's UI thread.
namespace theia_lab {
struct Picture { GLuint texture; int width, height; };
struct DisplayPass {
    inline static thread_local int image = 0;
    NVGcontext* vg;
    NVGparams* params;
    decltype(NVGparams::renderFill) original;
    decltype(NVGparams::renderTriangles) triangles;
    explicit DisplayPass(NVGcontext* context) : vg(context), params(nvgInternalParams(vg)),
        original(params->renderFill), triangles(params->renderTriangles) {
        image = 0;
        nvgSave(vg);
        nvgResetTransform(vg);
        nvgResetScissor(vg);
        params->renderFill = [](void*, NVGpaint* paint, NVGcompositeOperationState,
            NVGscissor*, float, const float*, const NVGpath*, int) {
            if (paint->image > 0) image = paint->image;
        };
        // Suppress placeholder text during initialization.
        params->renderTriangles = [](void*, NVGpaint*, NVGcompositeOperationState,
            NVGscissor*, const NVGvertex*, int, float) {};
    }
    ~DisplayPass() {
        params->renderFill = original;
        params->renderTriangles = triangles;
        nvgRestore(vg);
    }
};
inline bool readDisplay(rack::app::ModuleWidget* output, Picture& out) {
    auto* vg=APP->window->vg;
    if (!vg || !output) return false;
    rack::widget::Widget* screen=nullptr;
    for (auto* child:output->children) {
        const auto size=child->box.size;
        if (size.x > .8f*output->box.size.x && std::abs(size.y-size.x*9.f/16.f)<1.f) {
            if (screen) return false;
            screen=child;
        }
    }
    if (!screen) return false;
    auto* params=nvgInternalParams(vg);
    if (!params || !params->renderFill || !params->renderTriangles || !params->renderGetTextureSize) return false;
    int id=0;
    {
        DisplayPass pass(vg);
        rack::widget::Widget::DrawArgs args{};
        args.vg=vg;
        args.clipBox.size=screen->box.size;
        screen->drawLayer(args,1);
        id=pass.image;
    }
    if (!id) return false;
    if (!params->renderGetTextureSize(params->userPtr,id,&out.width,&out.height) ||
        out.width<=0 || out.height<=0) return false;
    out.texture=nvglImageHandleGL2(vg,id);
    return out.texture && glIsTexture(out.texture);
}
}

namespace theia_lab {
// Observe the image allocated by the adjacent Source during its own load.
// No persistent callback, no layout casts, no ownership of Theia textures.
struct SourceLoad {
    NVGparams* params;
    decltype(NVGparams::renderGetTextureSize) previous;
    inline static thread_local SourceLoad* current=nullptr;
    int image=0;
    explicit SourceLoad(NVGparams* p):params(p),previous(p->renderGetTextureSize) {
        current=this;
        params->renderGetTextureSize=[](void* u,int id,int* w,int* h) {
            auto* self=current;
            int ok=self->previous(u,id,w,h);
            if(ok && w && h && *w==1280 && *h==720) self->image=id;
            return ok;
        };
    }
    ~SourceLoad(){params->renderGetTextureSize=previous;current=nullptr;}
};
}

#include "splice-face.hpp"
namespace video {
struct Splice : StyledModule {
    Splice(){
        config(0,1,1,0);
        configInput(0,"Video to Theia Source on the right");
        configOutput(0,"Video from Theia Output on the left");
    }
};
struct SpliceState : SampledState {
    static constexpr int outputCount = 1;
    bool accepts(int port) const {return port == 0;}
    VideoProgram program;
    GLuint fbo=0;
    int image=0;
    int64_t bound=-1;
    const char* status="WAITING";
    void release(){
        if(fbo)glDeleteFramebuffers(1,&fbo);
        fbo=0;image=0;bound=-1;program.release();
    }
    ~SpliceState() {release();}
    void releaseState() override {release();}
    void send(GLuint tex, Frame frame) {
        if(!fbo)glGenFramebuffers(1,&fbo);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE){
            glViewport(0,0,1280,720);
            program.draw(Pass::MediaResize,Size{1280,720},frame.texture,{},0,1.f,-1.f);
            status="LIVE";
        }else status="FBO ERROR";
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
    }
    std::function<Frame()> capture;
    Frame renderNode(const RenderContext& context,int) override {
        if (!module || module->isBypassed()) return {};
        if (context.offline || CaptureClock::sample>=0 || !capture)
            return {{}, "Theia preview only"};
        auto source=capture();
        if (source.error) return source;
        Size size=source.texture.size;
        auto& dst=targets[0];
        if (!dst.resize(size,GL_RGBA16)) return {{}, "Bridge texture allocation failed"};
        glBindFramebuffer(GL_FRAMEBUFFER,dst.fbo);
        glViewport(0,0,size.width,size.height);
        context.program.draw(Pass::MediaResize,size,source.texture,{},0,1.f,1.f);
        return {dst.texture,nullptr};
    }
};
struct SplicePanel : EvaluationPanel<VideoNode, SpliceState> {
    explicit SplicePanel(Splice* m) : EvaluationPanel(m,14,"Bridge",nullptr,1) {
        renderer.capture=[this]{return captureDisplay();};
        // Keep the partner credit on the right half of the split panel.
        brand->box.size.x = 105.f;
        auto* face=new SpliceFace;
        face->send=[this](){return std::string(renderer.status);};
        face->receive=[this](){
            auto* src=leftOutput();
            return std::string(!src?"NO OUTPUT":src->module->isBypassed()?"BYPASS":waitingFor==src->module->id?"NO IMAGE":"LINKED");
        };
        addChildAbove(face,getPanel());
        addInput(createInputCentered<VideoPort>(Vec(52,109),m,0));
        addOutput(createOutputCentered<VideoPort>(Vec(52,271),m,0));
    }
    void draw(const DrawArgs& args) override {ModuleWidget::draw(args);}
    int64_t waitingFor=-1;
    // Match Rack identities and geometry. Check each direction's capabilities
    // independently so that a new Theia version can still work on either side.
    ModuleWidget* neighbor(const char* slug, bool right) {
        if (!module || !APP->scene) return nullptr;
        for (auto* w:APP->scene->rack->getModules()) {
            if (!w->module || !w->model || !w->model->plugin ||
                w->model->slug!=slug || w->model->plugin->slug!="Theia") continue;
            const float gap=right ? w->box.pos.x-box.pos.x-box.size.x
                                  : box.pos.x-w->box.pos.x-w->box.size.x;
            if (std::abs(box.pos.y-w->box.pos.y)<.5f && gap>=-.5f && gap<=15.5f)
                return w;
        }
        return nullptr;
    }
    ModuleWidget* rightSource(){return neighbor("Image",true);}
    ModuleWidget* leftOutput(){return neighbor("Output",false);}
    void step() override {
        VideoNode::step();
        if(!module || !APP->scene || !APP->window || !APP->window->vg ||
            glfwGetCurrentContext()!=APP->window->win || CaptureClock::sample>=0)return;
        renderer.status="NO SOURCE";
        auto* src=rightSource();
        if(!src || src->module->isBypassed() || module->isBypassed()){
            renderer.image=0;renderer.bound=-1;renderer.status="NO SOURCE";return;
        }
        if (!module->inputs[0].isConnected()){renderer.status="NO VIDEO";return;}
        auto* vg=APP->window->vg;
        auto* params=nvgInternalParams(vg);
        if(!params || !params->renderGetTextureSize){
            renderer.image=0;renderer.bound=-1;renderer.status="NO TEXTURE";return;
        }
        auto marker=asset::plugin(pluginInstance,"res/SC-Live.png");
        json_t* data=src->module->dataToJson();
        const char* name=json_string_value(json_object_get(data,"path"));
        if(!name){
            json_decref(data);
            renderer.image=0;renderer.bound=-1;renderer.status="NO PATH";return;
        }
        bool available=!*name || marker==name;
        bool assigned=name && marker==name;
        json_decref(data);
        if(!available){renderer.image=0;renderer.bound=-1;renderer.status="SOURCE BUSY";return;}
        ScopedGlState state;
        if(!renderer.program.initialize()){renderer.status="SHADER ERROR";return;}
        RenderContext ctx{renderer.program,APP->window->getFrameTime()};
        Frame frame=readSampledVideo(renderer.getInput(0),ctx);
        if(!frame.texture.id){renderer.status="NO VIDEO";return;}
        int w=0,h=0;
        if(!assigned || renderer.bound!=src->module->id || !renderer.image ||
            !params->renderGetTextureSize(params->userPtr,renderer.image,&w,&h) || w!=1280 || h!=720){
            if(theia_lab::SourceLoad::current)return;
            json_t* path=json_pack("{s:s}","path",marker.c_str());
            src->module->dataFromJson(path);
            json_decref(path);
            theia_lab::SourceLoad load(params);
            src->step();
            renderer.image=load.image;
            renderer.bound=src->module->id;
            if(!renderer.image){renderer.status="LOAD FAILED";return;}
        }
        GLuint tex=nvglImageHandleGL2(vg,renderer.image);
        if(!tex || !glIsTexture(tex) || tex==frame.texture.id){renderer.status="NO TEXTURE";return;}
        renderer.send(tex,frame);
    }
    Frame captureDisplay() {
        auto* src=leftOutput();
        if (!src || src->module->isBypassed())
            return {{}, "Place Theia Output directly left of Bridge"};
        theia_lab::Picture p{};
        waitingFor=src->module->id;
        if (!APP->window || glfwGetCurrentContext()!=APP->window->win ||
            !theia_lab::readDisplay(src,p))
            return {{}, "Waiting for Theia display"};
        waitingFor=-1;
        return {Texture{p.texture,{p.width,p.height}},nullptr};
    }
};
}
