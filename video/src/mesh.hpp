#pragma once
#include <fstream>
#include <filesystem>

namespace video {

struct Mesh : VectorControls<15> {
    Mesh() : VectorControls({{{"Rotation X",-180,180,12},{"Rotation Y",-180,180,-28},
        {"Rotation Z",-180,180,0},{"Scale",0,2,.82f},{"Light angle",-180,180,-35},
        {"Reflection",0,2,.85f},
        {"Ring L X",-180,180,0},{"Ring L Y",-180,180,0},{"Ring L Z",-180,180,0},
        {"Ring R X",-180,180,0},{"Ring R Y",-180,180,0},{"Ring R Z",-180,180,0},
        {"Signal X",-180,180,0},{"Signal Y",-180,180,0},{"Signal Z",-180,180,0}}}, false,false,false) {
        configOutput(0,"RGBA video");
        for (int i=0;i<15;i++) if (i!=3 && i!=5) getParamQuantity(i)->unit = "°";
    }
};

// The three non-indexed meshes share the original logo origin and one VBO.
// Only accept the private layout emitted by tools/sigil.cjs (9 floats per vertex).
struct MeshEvaluator final : VideoEvaluator {
    Mesh& source;
    RenderTarget target, supersampled;
    GLuint program=0, buffer=0, depth=0;
    std::array<GLint,4> first{};
    std::array<float,15> last{};
    uint64_t version=0;

    explicit MeshEvaluator(Mesh& m) : source(m) {}
    ~MeshEvaluator() override {
        if (depth) glDeleteRenderbuffers(1,&depth);
        if (buffer) glDeleteBuffers(1,&buffer);
        if (program) glDeleteProgram(program);
    }

    bool load() {
        std::ifstream file(std::filesystem::u8path(asset::plugin(pluginInstance,"res/mesh/sigil.glb")),std::ios::binary);
        uint32_t header[5], chunk[2];
        if (!file.read(reinterpret_cast<char*>(header),sizeof(header)) || header[0]!=0x46546c67 ||
            header[1]!=2 || header[3]>4096 || header[4]!=0x4e4f534a) return false;
        std::string json(header[3],' ');
        if (!file.read(json.data(),json.size()) || json.find("Signal Cult Sigil 2")==std::string::npos ||
            !file.read(reinterpret_cast<char*>(chunk),sizeof(chunk)) || chunk[1]!=0x004e4942 ||
            !chunk[0] || chunk[0]>8388608 || chunk[0]%108 || header[2]!=28+header[3]+chunk[0]) return false;
        std::unique_ptr<json_t,decltype(&json_decref)> doc(
            json_loadb(json.data(),json.size(),0,nullptr),json_decref);
        if (!doc) return false;
        auto* accessors=json_object_get(doc.get(),"accessors");
        if (json_array_size(accessors)!=9) return false;
        for (int i=0;i<3;i++) {
            auto* pos=json_array_get(accessors,3*i);
            auto count=json_integer_value(json_object_get(pos,"count"));
            if (count<=0 || count%3 || count>chunk[0]/36 ||
                json_integer_value(json_object_get(pos,"byteOffset"))!=36*first[i]) return false;
            first[i+1]=first[i]+int(count);
        }
        if (first.back()!=int(chunk[0]/36)) return false;
        std::vector<char> bytes(chunk[0]);
        if (!file.read(bytes.data(),bytes.size())) return false;
        glGenBuffers(1,&buffer);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,bytes.size(),bytes.data(),GL_STATIC_DRAW);
        return buffer!=0;
    }

    static constexpr auto vertex=R"GLSL(#version 130
uniform vec3 angles;
uniform vec3 partAngles;
uniform vec2 fit;
out vec3 normalView, paint, pointView;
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
    pointView=rotateObject(gl_Vertex.xyz);
    normalView=rotateObject(gl_Normal);
    paint=gl_Color.rgb;
    gl_Position=vec4(pointView.xy*fit,-pointView.z*.5,1.-pointView.z*.19);
}
)GLSL";
    static constexpr auto fragment=R"GLSL(#version 130
in vec3 normalView, paint, pointView;
uniform vec2 light;
void main() {
    vec3 n=normalize(normalView);
    vec3 v=normalize(vec3(0.,0.,5.26)-pointView);
    vec3 r=reflect(-v,n);
    vec2 axis=vec2(cos(light.x),sin(light.x));
    vec3 key=normalize(vec3(-axis.y,axis.x,1.35));
    float diffuse=.28+.73*max(0.,dot(n,key))+.12*max(0.,dot(n,-key));
    // Two studio strip lights and a broad fill reflected in the rounded edge.
    float u=dot(r.xy,axis);
    float width=min(.55,.36*fwidth(u));
    vec2 spread=sqrt(vec2(.0016,.0036)+width*width);
    vec2 delta=(vec2(u)-vec2(.46,-.72))/spread;
    float strips=dot(exp(-delta*delta),vec2(.04,.043)/spread);
    float rim=pow(1.-clamp(dot(n,v),0.,1.),3.);
    vec3 base=pow(paint,vec3(1./2.2));
    vec3 spec=mix(vec3(1.),base,.26)*light.y*(strips*(.6+.4*rim)+.13*rim);
    gl_FragColor=vec4(base*diffuse+spec,1.);
}
)GLSL";

    Frame render(const RenderContext& context,int output) override {
        if (output || source.isBypassed()) return {};
        const Size size=context.format.canvas({1280,720});
        std::array<float,15> values;
        for (int i=0;i<15;i++) values[i]=source.value(i);
        if (version && size==target.texture.size && values==last) return {target.texture,nullptr,version};
        version=0;
        ScopedGlState state;
        if (!program) program=VideoProgram::link(vertex,fragment);
        if (!program) return {{},"Mesh shader unavailable"};
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        if (!buffer && !load()) {
            glPopClientAttrib();
            return {{},"Cannot load the bundled Signal Cult GLB"};
        }
        glPopClientAttrib();
        const int factor=size.megapixels()<=2.1 ? 2 : 1;
        const Size work{size.width*factor,size.height*factor};
        auto& surface=factor==1 ? target : supersampled;
        const bool resize=work!=surface.texture.size || size!=target.texture.size;
        if (factor==1) supersampled.release();
        if (!target.resize(size,GL_RGBA16)) return {{},"Mesh target unavailable"};
        if (!surface.resize(work,GL_RGBA16)) return {{},"Mesh antialias buffer unavailable"};
        glBindFramebuffer(GL_FRAMEBUFFER,surface.fbo);
        if (resize || !depth) {
            GLint previous;
            glGetIntegerv(GL_RENDERBUFFER_BINDING,&previous);
            if (!depth) glGenRenderbuffers(1,&depth);
            glBindRenderbuffer(GL_RENDERBUFFER,depth);
            glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,work.width,work.height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
            glBindRenderbuffer(GL_RENDERBUFFER,previous);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
                surface.release();
                return {{},"Mesh depth buffer unavailable"};
            }
        }
        glViewport(0,0,work.width,work.height);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClearDepth(1.);
        glClearColor(0,0,0,0);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glUseProgram(program);
        constexpr float rad=.01745329252f;
        const float scale=values[3]*std::min(size.width,size.height);
        glUniform2f(glGetUniformLocation(program,"fit"),scale/size.width,scale/size.height);
        glUniform3f(glGetUniformLocation(program,"angles"),values[0]*rad,values[1]*rad,values[2]*rad);
        glUniform2f(glGetUniformLocation(program,"light"),values[4]*rad,values[5]);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3,GL_FLOAT,36,nullptr);
        glNormalPointer(GL_FLOAT,36,reinterpret_cast<void*>(12));
        glColorPointer(3,GL_FLOAT,36,reinterpret_cast<void*>(24));
        const auto rotation=glGetUniformLocation(program,"partAngles");
        for (int i=0;i<3;i++) {
            const auto* a=values.data()+6+i*3;
            glUniform3f(rotation,a[0]*rad,a[1]*rad,a[2]*rad);
            glDrawArrays(GL_TRIANGLES,first[i],first[i+1]-first[i]);
        }
        glPopClientAttrib();
        if (factor!=1) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target.fbo);
            glBlitFramebuffer(0,0,work.width,work.height,0,0,size.width,size.height,GL_COLOR_BUFFER_BIT,GL_LINEAR);
        }
        last=values;
        version=contentVersion();
        return {target.texture,nullptr,version};
    }
};

struct MeshPanel : VideoNode {
    std::unique_ptr<MeshEvaluator> evaluator;
    explicit MeshPanel(Mesh* m) : VideoNode(m,36,"Mesh") {
        static constexpr const char* labels[]={"ALL X","ALL Y","ALL Z","SCALE","LIGHT","REFLECT",
            "RING L X","RING L Y","RING L Z","RING R X","RING R Y","RING R Z","SIGNAL X","SIGNAL Y","SIGNAL Z"};
        for (int col=0;col<3;col++) {
            addChild(new Section({{inset+180.f*col,56},{156,114}},Section::Controls,3));
            addChild(new Section({{inset+180.f*col,185},{156,76}},Section::Controls,2));
        }
        for (int i=0;i<15;i++) {
            float x=180*(i<6 ? i%3 : (i-6)/3);
            float y=i<6 ? 204+38*(i/3) : 75+38*(i%3);
            addInput(createInputCentered<CvPort>({x+31,y},m,i));
            sc::ui::addCvKnobPair(*this,{x+62,y},m,i,15+i,
                [m,i]{return m?m->visual(i):sc::ui::CvKnobVisualState{};},VectorPanel::accent);
            addChild(new Caption({x+84,y},labels[i],NVG_ALIGN_LEFT));
        }
        videoOut();
    }
    Frame renderNode(const RenderContext& context,int output) override {
        if (!evaluator) evaluator=std::make_unique<MeshEvaluator>(*static_cast<Mesh*>(module));
        return evaluator->render(context,output);
    }
    void onContextDestroy(const ContextDestroyEvent& event) override {
        evaluator.reset();
        VideoNode::onContextDestroy(event);
    }
};
} // namespace video
