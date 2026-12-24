// Isolated Rack regression host. Build with the vector-probe target and
// PROBE_SOURCE=video/tests/mesh_rack.cpp, then run mesh_rack.ps1.
#define SC_VECTOR_PROBE
#include "../src/plugin.cpp"
#include "glb_fixture.hpp"

namespace video {
namespace {
void requireMesh(bool test,const char* why) {
    if (!test) throw std::runtime_error(why);
}

std::vector<uint8_t> pixels(const Frame& f) {
    requireMesh(f.texture.id && !f.error,f.error ? f.error : "Missing frame");
    std::vector<uint8_t> data(4*f.texture.size.width*f.texture.size.height);
    glBindTexture(GL_TEXTURE_2D,f.texture.id);
    glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
    return data;
}

void checkDraw(std::ostream& log) {
    auto scene=std::make_shared<glb::Scene>();
    scene->parts.resize(1);
    // Material order puts near red before far blue. Turn the model around
    // and both the draw order and the dominant pixel channel must reverse.
    for (int i=0;i<2;++i) {
        glb::Material mat;
        mat.unlit=mat.blend=mat.doubleSided=true;
        mat.factorSrgb={float(1-i),0,float(i),.5f};
        scene->materials.push_back(mat);
        for (auto point: {glb::Vec3{-1,-1,0},glb::Vec3{1,-1,0},glb::Vec3{0,1,0}}) {
            point[2]=i ? -.25f : .25f;
            scene->parts[0].bounds.add(point);
            scene->bounds.add(point);
            scene->indices.push_back(uint32_t(scene->vertices.size()));
            scene->vertices.push_back({point,{0,0,1},{0,0},{.25f,.5f},{1,1,1,1}});
        }
        scene->batches.push_back({0,i,3*i,3,true,-1,-1,uint32_t(3*i),3});
    }
    RenderTarget rt;
    requireMesh(rt.resize({64,64},GL_RGBA8),"Test target");
    GlbDraw draw;
    requireMesh(draw.prepare(scene),"GPU upload");
    std::array<float,15> values{};
    values[3]=.9f;
    GlbDraw::DrawOptions opt;
    auto sample=[&](GLuint video=0) {
        glBindFramebuffer(GL_FRAMEBUFFER,rt.fbo);
        glViewport(0,0,64,64);
        glClearColor(0,0,0,0);
        glClear(GL_COLOR_BUFFER_BIT);
        draw.draw({64,64},video,-1,-1,values,{},nullptr,&opt);
        std::array<uint8_t,4> px{};
        glReadPixels(32,32,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
        return px;
    };
    auto red=sample();
    values[1]=180;
    auto blue=sample();
    requireMesh(red[0]>red[2] && blue[2]>blue[0],"Transparency order");
    values[1]=0;
    glPushAttrib(GL_POLYGON_BIT|GL_LINE_BIT|GL_POINT_BIT);
    glFrontFace(GL_CW);
    glCullFace(GL_FRONT);
    glPointSize(2.f);
    opt.renderStyle=GlbDraw::STYLE_POINTS;
    sample();
    GLint front=0,cull=0;
    GLfloat point=0;
    glGetIntegerv(GL_FRONT_FACE,&front);
    glGetIntegerv(GL_CULL_FACE_MODE,&cull);
    glGetFloatv(GL_POINT_SIZE,&point);
    glPopAttrib();
    requireMesh(front==GL_CW && cull==GL_FRONT && point==2.f,"GL raster state");
    log<<"PASS transparent order and GL state"<<std::endl;

    auto uv=std::make_shared<glb::Scene>(*scene);
    uv->batches.resize(1);
    auto& mat=uv->materials[0];
    mat.blend=false;
    mat.color.image=mat.emissive.image=0;
    mat.color.texcoord=1;
    mat.color.offset={.5f,0};
    mat.emissive.wrap={GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE};
    uv->images.push_back({2,1,{0,0,0,255,255,255,255,255}});
    requireMesh(draw.prepare(uv) && draw.gpu->textures.size()==2,"Separate samplers");
    for (auto& [key,i]:draw.gpu->textureIds) {
        GLint wrap=0;
        glBindTexture(GL_TEXTURE_2D,draw.gpu->textures[i]);
        glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&wrap);
        requireMesh(wrap==key.second[0],"Wrong texture wrap");
    }
    opt.renderStyle=GlbDraw::STYLE_SOLID;
    opt.renderPass=GlbDraw::PASS_DEPTH;
    opt.videoMode=GlbDraw::VIDEO_DISPLACE;
    opt.displaceAmt=.5f;
    auto baseline=sample();
    auto shifted=sample(draw.gpu->textures.front());
    requireMesh(shifted[0]>baseline[0]+30,"UV1 plus texture offset displacement");
    log<<"PASS UV1 displacement and distinct wrap modes"<<std::endl;

    auto skin=std::make_shared<glb::Scene>(*scene);
    skin->batches.resize(1);
    skin->materials[0].blend=false;
    skin->batches[0].skin=0;
    skin->skinVertices.resize(6);
    skin->nodes.resize(1);
    skin->nodes[0].scale={2,1,1};
    skin->skins.push_back({{0},{glb::Node{}.localMatrix}});
    for (auto& vert:skin->vertices) vert.normal={.70710678f,0,.70710678f};
    opt.renderPass=GlbDraw::PASS_NORMAL;
    requireMesh(draw.prepare(skin),"Skin upload");
    auto n=sample();
    requireMesh(std::abs(int(n[0])-185)<=2 && std::abs(int(n[2])-242)<=2,"Skin normal matrix");
    auto morph=std::make_shared<glb::Scene>(*scene);
    for(auto& material:morph->materials) material.blend=false;
    for(uint32_t start:{0u,3u}) {
        glb::MorphGroup group;
        group.vertexStart=start;
        group.vertexCount=3;
        group.targets.resize(1);
        group.targets[0].posDelta.assign(3,glb::Vec3{1,0,0});
        morph->morphGroups.push_back(group);
    }
    requireMesh(draw.prepare(morph),"Morph upload");
    glb::Pose pose;
    pose.morphWeights={{1},{1}};
    const GLuint buffer=draw.activeVertexBuffer(*morph,&pose);
    requireMesh(buffer!=draw.gpu->vbo && draw.morphVerts.size()==3,"Morph scratch storage");
    const float sentinel=123.f;
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glBufferSubData(GL_ARRAY_BUFFER,0,sizeof(float),&sentinel);
    pose.morphWeights[1][0]=.5f;
    draw.activeVertexBuffer(*morph,&pose);
    glb::Vertex verts[6];
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glGetBufferSubData(GL_ARRAY_BUFFER,0,sizeof(verts),verts);
    requireMesh(verts[0].point[0]==sentinel && verts[3].point[0]==-.5f,"Partial morph upload");
    pose.morphWeights={{0},{0}};
    requireMesh(draw.activeVertexBuffer(*morph,&pose)==draw.gpu->vbo,"Zero morph pose");
    pose.morphWeights[1][0]=1;
    draw.activeVertexBuffer(*morph,&pose);
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glGetBufferSubData(GL_ARRAY_BUFFER,0,sizeof(verts),verts);
    requireMesh(verts[0].point[0]==-1 && verts[3].point[0]==0,"Reactivated morph pose");
    log<<"PASS incremental morph upload and zero pose"<<std::endl;
    requireMesh(glGetError()==GL_NO_ERROR,"OpenGL error");
    log<<"PASS non-uniform skin normals"<<std::endl;
}

void checkPlayback(VideoProgram& program,MeshCV* exp,std::ostream& log) {
    auto model=std::make_unique<Mesh>();
    auto& m=*model;
    m.replayId=888;
    auto* missing=json_pack("{s:[sii],s:[ii],s:i}","glb",asset::user("absent.glb").c_str(),1,1,"anim",3,0,"sceneIndex",2);
    m.dataFromJson(missing);
    auto* saved=m.dataToJson();
    requireMesh(!m.loadError.empty() && json_integer_value(json_object_get(saved,"sceneIndex"))==2 &&
        json_integer_value(json_array_get(json_object_get(saved,"anim"),0))==3,"Missing model lost selection");
    json_decref(missing);
    json_decref(saved);
    Mesh::Selection sel;
    sel.path=glb_fixture::animated(std::filesystem::u8path(asset::user("animated.glb")));
    sel.animation=0;
    sel.clockBeats=1;
    sel.animMode=Mesh::ANIM_ONE_SHOT;
    m.apply(sel);
    requireMesh(m.scene && m.scene->animations.size()==65,"Animated fixture");
    auto copy=std::make_unique<Mesh>();
    copy->replayId=889;
    saved=m.dataToJson();
    copy->dataFromJson(saved);
    json_decref(saved);
    auto tick=[](Mesh& mesh,int n) {
        for(int i=0;i<n;++i) mesh.process({48000.f,1.f/48000,i});
    };
    MeshEvaluator live(m),replay(*copy);
    ReplayRoutes routes;
    RenderContext ctx(program,APP->window->getFrameTime());
    ctx.format.master=0;
    ctx.format.size={96,96};
    for (double clock:{.75,1.25,1.75,2.}) {
        ctx.time+=1;
        ctx.format.clock=clock;
        for(auto* mesh:{&m,copy.get()}) {
            if(clock==1.75) {
                if(mesh==&m) mesh->restartAnimation();
                else {
                    mesh->inputs[Mesh::ANIM_TRIG_IN].channels=1;
                    mesh->inputs[Mesh::ANIM_TRIG_IN].setVoltage(10.f);
                }
            }
            tick(*mesh,10);
            mesh->inputs[Mesh::ANIM_TRIG_IN].setVoltage(0.f);
        }
        auto offline=ctx;
        offline.offline=&routes;
        const auto frame=pixels(live.render(ctx,0));
        requireMesh(frame==pixels(replay.render(offline,0)),"Live / replay mismatch");
        int count=0;
        for(size_t k=3;k<frame.size();k+=4) count+=frame[k]!=0;
        requireMesh(count>500,"Default morph outside view");
        const double expected=clock==.75 ? .75 : clock==1.25 ? 1. : clock-1.75;
        requireMesh(std::abs(m.lastClockedAnimSec.load()-expected)<1e-5,"Clocked one-shot or restart");
    }
    sel.clockBeats=0;
    sel.animMode=Mesh::ANIM_LOOP;
    m.apply(sel);
    m.rightExpander.module=exp;
    auto* msg=static_cast<MeshExpanderMessage*>(m.rightExpander.consumerMessage);
    msg->active=true;
    msg->magic=MeshExpanderMessage::kMagic;
    msg->hasClipCv=true;
    msg->clipNorm=1.f;
    tick(m,72000);
    requireMesh(m.currentLiveClip()==64 && std::abs(m.currentAnimTime()-1.5)<1e-4,"CV clip duration");
    m.rightExpander.module=nullptr;
    tick(m,2);
    requireMesh(m.currentLiveClip()==0,"Detached expander");
    auto side=std::make_unique<MeshCV>();
    side->model=exp->model;
    m.model=APP->engine->getModule(1)->model;
    m.rightExpander.module=side.get();
    side->leftExpander.module=&m;
    side->params[MeshCV::MORPH].setValue(1);
    side->params[MeshCV::MORPH_CV].setValue(-1);
    auto& input=side->inputs[MeshCV::MORPH_IN];
    input.channels=4;
    for(int k=0;k<4;++k) input.setVoltage(k*2.5f,k);
    side->process({48000.f,1.f/48000,0});
    std::swap(m.rightExpander.producerMessage,m.rightExpander.consumerMessage);
    tick(m,1);
    for(int k=0;k<4;++k)
        requireMesh(m.currentLiveMod().morph[k]==1.f-k*.25f,"Polyphonic negative influence");
    m.rightExpander.module=side->leftExpander.module=nullptr;
    tick(m,1);
    requireMesh(m.currentLiveMod().morph[0]==0,"Stale morph after disconnect");
    log<<"PASS four morph channels and negative influence"<<std::endl;
    log<<"PASS missing asset, morph bounds, 65 clips, sync, restart and live/replay pixels"<<std::endl;
    struct Feed:VideoEvaluator {
        RenderTarget rt;
        Frame render(const RenderContext&,int) override { return {rt.texture,nullptr,1}; }
    } feed;
    requireMesh(feed.rt.resize({96,96},GL_RGBA8),"Feedback target");
    glBindFramebuffer(GL_FRAMEBUFFER,feed.rt.fbo);
    glClearColor(1,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT);
    sel.videoDelay=1;
    sel.videoMode=GlbDraw::VIDEO_EMISSIVE;
    sel.material=0;
    sel.animation=-1;
    m.apply(sel);
    tick(m,1);
    ctx.offline=&routes;
    routes.nodes[901]=routes.nodes[902]=&feed;
    const GraphInput port{m.graphId(),Mesh::VIDEO};
    routes.graph.connect(port,{901,0});
    auto next=[&]() { ctx.time+=1; return pixels(live.render(ctx,0)); };
    const auto fresh=next();
    const auto delayed=next();
    requireMesh(delayed!=fresh,"Missing delayed image");
    routes.graph.disconnect(port);
    routes.graph.connect(port,{902,0});
    requireMesh(next()==fresh && next()==delayed,"Feedback route replacement");
    ctx.format.rate=FrameRate{24};
    requireMesh(next()==fresh && next()==delayed,"Feedback format change");
    ctx.time-=4;
    requireMesh(next()==fresh && next()==delayed,"Feedback rewind");
    m.apply(sel,false,true);
    tick(m,1);
    requireMesh(next()==fresh && next()==delayed,"Feedback model reload");
    log<<"PASS feedback source, format, rewind and reload"<<std::endl;
}
}

void MonitorPanel::checkVectors() {
    if (!module || module->id!=5) return;
    static int frame=0;
    if (++frame<20) return;
    static std::ofstream log(asset::user("mesh-test.txt"));
    try {
        auto* m=dynamic_cast<Mesh*>(APP->engine->getModule(1));
        auto* exp=dynamic_cast<MeshCV*>(APP->engine->getModule(2));
        requireMesh(m && exp,"Mesh CV fixture");
        if (frame==20) {
            requireMesh(m->expanderConnected.load() && m->currentLiveMod().explode==.75f,"Mesh CV link");
            APP->engine->bypassModule(exp,true);
            return;
        }
        if(frame<25) return;
        if(frame==25) {
            requireMesh(!m->expanderConnected.load() && m->currentLiveMod().explode==0,"Bypass stale value");
            APP->engine->bypassModule(exp,false);
            return;
        }
        if(frame<30) return;
        requireMesh(m->currentLiveMod().explode==.75f,"Mesh CV resume");
        log<<"PASS Mesh CV bypass and resume"<<std::endl;
        ScopedGlState guard;
        checkDraw(log);
        checkPlayback(preview->program,exp,log);
        log<<"PASS"<<std::endl;
    } catch (const std::exception& e) { log<<"FAIL "<<e.what()<<std::endl; }
    APP->window->close();
}
} // namespace video
