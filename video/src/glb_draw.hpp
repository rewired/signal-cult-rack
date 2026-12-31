#pragma once
#include "glb.hpp"

namespace video {
struct GlbDraw {
    enum VideoMode { VIDEO_BASE = 0, VIDEO_EMISSIVE = 1, VIDEO_REFLECT = 2, VIDEO_DISPLACE = 3 };
    enum RenderPass { PASS_BEAUTY = 0, PASS_DEPTH = 1, PASS_NORMAL = 2, PASS_PART_ID = 3 };
    enum RenderStyle { STYLE_SOLID = 0, STYLE_WIREFRAME = 1, STYLE_POINTS = 2 };

    struct DrawOptions {
        int videoMode = VIDEO_BASE;
        int renderPass = PASS_BEAUTY;
        int renderStyle = STYLE_SOLID;
        float displaceAmt = .25f;
        float emissiveGain = 1.f;
        float fov = .10f;
        float clipPlane = 1.f;
        bool clipEnabled = false;
        std::array<float,2> uvScroll{0.f,0.f};
        float explode = 0.f;
    };

    struct GpuScene {
        std::shared_ptr<const glb::Scene> scene;
        GLuint vbo=0, skinVbo=0, ebo=0;
        std::vector<GLuint> textures;
        using TextureKey=std::pair<int,std::array<int,2>>;
        std::map<TextureKey,size_t> textureIds;
        ~GpuScene() {
            if (!glfwGetCurrentContext()) return;
            if(ebo) glDeleteBuffers(1,&ebo);
            if(skinVbo) glDeleteBuffers(1,&skinVbo);
            if(vbo) glDeleteBuffers(1,&vbo);
            if(!textures.empty()) glDeleteTextures(GLsizei(textures.size()),textures.data());
        }
    };
    struct Uniforms {
        GLuint program=0;
        GLint aJoints=-1, aWeights=-1;
        GLint hasNodeMat=-1, hasSkin=-1, nodeMat=-1, nodeNormalMat=-1, jointRows=-1;
        GLint origin=-1, angles=-1, move=-1, stretch=-1, localAngles=-1, pivot=-1, fit=-1, zoom=-1;
        GLint displaceAmt=-1, explode=-1, fov=-1, uvScroll=-1;
        GLint videoMap=-1, albedoMap=-1, normalMap=-1, emissiveMap=-1, mrMap=-1, aoMap=-1;
        GLint keyDir=-1, reflectGain=-1, factor=-1, emissiveFactor=-1, emissiveGain=-1, pbr=-1, normalScale=-1, cutoff=-1;
        GLint uvMat=-1, uvOff=-1, uvSet=-1, hasTex=-1;
        GLint hasUV=-1, mapped=-1, videoMode=-1, renderPass=-1, idColor=-1, clipEnabled=-1, clipPlane=-1;
        GLint blended=-1, unlit=-1, display=-1;
    } loc;
    std::shared_ptr<LinkedProgram> shader;
    std::shared_ptr<GpuScene> gpu;
    glb::Pose fallbackPose;
    // Per-instance morphed vertex buffer, only allocated when scene->hasMorphs().
    GLuint morphVbo=0;
    const glb::Scene* morphOwner=nullptr;
    std::vector<glb::Vertex> morphVerts;
    bool keepMorphPose=false;
    std::vector<std::vector<float>> lastMorphWeights;
    ~GlbDraw() { clearMorph(); }
    void clearMorph() {
        if(morphVbo && glfwGetCurrentContext()) glDeleteBuffers(1,&morphVbo);
        morphVbo=0;
        morphOwner=nullptr;
        std::vector<glb::Vertex>().swap(morphVerts);
        lastMorphWeights.clear();
    }
    void clear() {
        clearMorph();
        gpu.reset();
    }

    static constexpr auto vs=R"GLSL(#version 130
in vec4 aJoints;
in vec4 aWeights;
uniform bool hasNodeMat, hasSkin, mapped, hasUV;
uniform int videoMode;
uniform sampler2D videoMap;
uniform mat4 nodeMat;
uniform mat3 nodeNormalMat;
uniform vec4 jointRows[192];
uniform vec3 origin, angles, move, stretch, localAngles, pivot;
uniform vec2 fit, uvScroll;
uniform vec4 uvMat[5];
uniform vec2 uvOff[5];
uniform int uvSet[5];
uniform float zoom, displaceAmt, explode, fov;
out vec3 point, normal;
out vec2 uv0, uv1, fallbackUV;
out vec4 tint;
mat2 turn(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
vec3 rotateAxes(vec3 p, vec3 a) {
    p.yz=turn(a.x)*p.yz;
    p.zx=turn(a.y)*p.zx;
    p.xy=turn(a.z)*p.xy;
    return p;
}
void main() {
    vec3 basePos=gl_Vertex.xyz;
    vec3 baseNorm=gl_Normal;
    if(hasSkin) {
        ivec4 ji=ivec4(clamp(aJoints,0.,63.));
        vec4 w=aWeights;
        float wSum=w.x+w.y+w.z+w.w;
        w=wSum>1e-5 ? w/wSum : vec4(1.,0.,0.,0.);
        int j0=ji.x*3, j1=ji.y*3, j2=ji.z*3, j3=ji.w*3;
        vec4 r0=jointRows[j0]*w.x+jointRows[j1]*w.y+jointRows[j2]*w.z+jointRows[j3]*w.w;
        vec4 r1=jointRows[j0+1]*w.x+jointRows[j1+1]*w.y+jointRows[j2+1]*w.z+jointRows[j3+1]*w.w;
        vec4 r2=jointRows[j0+2]*w.x+jointRows[j1+2]*w.y+jointRows[j2+2]*w.z+jointRows[j3+2]*w.w;
        vec4 p4=vec4(basePos,1.);
        basePos=vec3(dot(r0,p4),dot(r1,p4),dot(r2,p4));
        // Cofactors of the blended linear transform give its inverse transpose
        // up to a scalar. Avoid inverse() (unavailable on GLSL 1.30).
        vec3 a=cross(r1.xyz,r2.xyz), b=cross(r2.xyz,r0.xyz), c=cross(r0.xyz,r1.xyz);
        float det=dot(r0.xyz,a);
        vec3 transformed=vec3(dot(a,baseNorm),dot(b,baseNorm),dot(c,baseNorm));
        if(dot(transformed,transformed)>1e-20) baseNorm=det<0. ? -transformed : transformed;
    } else if(hasNodeMat) {
        basePos=(nodeMat*vec4(basePos,1.)).xyz;
        baseNorm=nodeNormalMat*baseNorm;
    }
    vec3 local=(basePos-origin)*zoom;
    vec3 unitNorm=normalize(length(baseNorm)>1e-6 ? baseNorm : vec3(0.,0.,1.));
    uv0=gl_MultiTexCoord0.xy;
    uv1=gl_MultiTexCoord1.xy;
    fallbackUV=local.xy;
    if(mapped && videoMode==3 && displaceAmt!=0.) {
        vec2 p=uvSet[0]==1 ? uv1 : uv0;
        vec2 materialUV=vec2(dot(p,uvMat[0].xy),dot(p,uvMat[0].zw))+uvOff[0];
        vec2 duv=hasUV ? fract(materialUV) : clamp(.5+.5*fallbackUV+uvScroll,0.,1.);
        if(hasUV) duv.y=1.-duv.y;
        vec4 s=textureLod(videoMap,duv,0.);
        float luma=dot(s.rgb,vec3(.2126,.7152,.0722));
        local+=unitNorm*((luma-.5)*2.*displaceAmt*clamp(s.a,0.,1.));
    }
    if(explode!=0.) local+=unitNorm*explode;
    point=rotateAxes(rotateAxes((local-pivot)*stretch,localAngles)+pivot+move,angles);
    normal=rotateAxes(rotateAxes(baseNorm/stretch,localAngles),angles);
    tint=vec4(pow(max(gl_Color.rgb,vec3(0.)),vec3(1./2.2)),gl_Color.a);
    gl_Position=vec4(point.xy*fit,-point.z*.05,max(.25,1.-point.z*fov));
}
)GLSL";

    static constexpr auto fs=R"GLSL(#version 130
in vec3 point, normal;
in vec2 uv0, uv1, fallbackUV;
in vec4 tint;
uniform sampler2D videoMap, albedoMap, normalMap, emissiveMap, mrMap, aoMap;
uniform vec4 uvMat[5];
uniform vec2 uvOff[5];
uniform int uvSet[5];
uniform int hasTex[5];
uniform bool mapped, hasUV, blended, unlit, display, clipEnabled;
uniform int videoMode, renderPass;
uniform vec4 factor;
uniform vec3 emissiveFactor, pbr, keyDir, idColor;
uniform float normalScale, cutoff, reflectGain, emissiveGain, clipPlane;
vec2 slotUV(int slot) {
    vec2 p=uvSet[slot]==1 ? uv1 : uv0;
    vec4 m=uvMat[slot];
    return vec2(dot(p,m.xy),dot(p,m.zw))+uvOff[slot];
}
void main() {
    if(clipEnabled && point.z>clipPlane) discard;
    float nLen=length(normal);
    vec3 n=nLen>1e-6 ? normal/nLen : vec3(0.,0.,1.);
    if(!gl_FrontFacing) n=-n;
    if(hasTex[1]!=0 && normalScale!=0.) {
        vec2 nuv=slotUV(1);
        vec3 dx=dFdx(point),dy=dFdy(point);
        vec2 du=dFdx(nuv),dv=dFdy(nuv);
        vec3 a=cross(dy,n),b=cross(n,dx);
        vec3 t=a*du.x+b*dv.x, bit=a*du.y+b*dv.y;
        float len=max(dot(t,t),dot(bit,bit));
        vec3 bump=texture(normalMap,nuv).xyz*2.-1.;
        // glTF normal maps use OpenGL +Y (up = -V), while derivative bit points along +V.
        if(len>1e-20) n=normalize(n*bump.z+(t*bump.x-bit*bump.y)*normalScale*inversesqrt(len));
    }
    vec2 cuv=slotUV(0);
    vec4 paint=hasTex[0]!=0 ? texture(albedoMap,cuv) : vec4(1.);
    float alpha=paint.a*factor.a*tint.a;
    if(cutoff>=0. && alpha<cutoff) discard;
    if(renderPass==1) {
        float d=clamp(.5+.35*point.z,0.,1.);
        gl_FragColor=vec4(vec3(d),1.);
        return;
    }
    if(renderPass==2) {
        gl_FragColor=vec4(.5+.5*n,1.);
        return;
    }
    if(renderPass==3) {
        gl_FragColor=vec4(idColor,1.);
        return;
    }
    vec3 color=paint.rgb*factor.rgb*tint.rgb;
    vec3 em=(hasTex[2]!=0 ? texture(emissiveMap,slotUV(2)).rgb : vec3(1.))*emissiveFactor*emissiveGain;
    float videoAlpha=0.;
    bool treatEmissive=display || videoMode==1;
    if(mapped && (videoMode==0 || videoMode==1)) {
        // Embedded images are uploaded top row first. Rack video uses bottom-left UVs.
        vec2 videoUV=hasUV ? fract(cuv) : .5+.5*fallbackUV;
        if(hasUV) videoUV.y=1.-videoUV.y;
        vec4 feed=texture(videoMap,videoUV);
        videoAlpha=clamp(feed.a,0.,1.);
        if(treatEmissive) {
            color*=1.-videoAlpha;
            em+=feed.rgb*videoAlpha*emissiveGain;
        } else {
            color=mix(color,feed.rgb,videoAlpha);
        }
    }
    vec3 lit;
    if(unlit) {
        lit=color+em;
    } else {
        vec2 mrSample=hasTex[3]!=0 ? texture(mrMap,slotUV(3)).gb : vec2(1.);
        float rough=clamp(pbr.y*mrSample.x,.04,1.);
        float metal=clamp(pbr.x*mrSample.y,0.,1.);
        if(mapped && videoMode==0 && !treatEmissive) metal*=1.-videoAlpha;
        float occ=hasTex[4]!=0 ? mix(1.,texture(aoMap,slotUV(4)).r,pbr.z) : 1.;
        float diffuse=(.57*occ+.48*max(0.,dot(n,keyDir)))*mix(1.,.72,metal);
        lit=color*diffuse+em;
        if(mapped && videoMode==2) {
            vec2 matcapUV=clamp(.5+.48*n.xy,0.,1.);
            vec4 env=texture(videoMap,matcapUV);
            float envAmt=clamp(env.a,0.,1.)*reflectGain*mix(.95,.25,rough)*mix(.55,1.,metal);
            lit=mix(lit,lit+env.rgb*mix(vec3(1.),color,metal),clamp(envAmt,0.,1.));
        }
        if(reflectGain>0.) {
            vec3 eyeVec=vec3(0.,0.,10.)-point;
            vec3 eye=dot(eyeVec,eyeVec)>1.e-12 ? normalize(eyeVec) : vec3(0.,0.,1.);
            vec3 halfVec=eye+keyDir;
            vec3 halfDir=dot(halfVec,halfVec)>1.e-12 ? normalize(halfVec) : keyDir;
            float shininess=exp2(mix(7.5,2.5,rough));
            float specPower=mix(.32,.06,rough)*mix(1.,1.85,metal)*pow(max(0.,dot(n,halfDir)),shininess);
            float metalRim=.18*metal*pow(1.-clamp(dot(n,eye),0.,1.),2.5);
            lit+=reflectGain*mix(vec3(1.),color,metal)*(specPower+metalRim);
        }
    }
    if(blended) {
        float a=clamp(alpha,0.,1.);
        gl_FragColor=vec4(lit*a,a);
    } else {
        gl_FragColor=vec4(lit,1.);
    }
}
)GLSL";

    bool ensureProgram() {
        if(!shader) shader=LinkedProgram::acquire("mesh-glb-v3",[]{return VideoProgram::link(vs,fs);});
        if(!shader || !shader->id) return false;
        if(loc.program!=shader->id) {
            auto u=[&](const char* key){return glGetUniformLocation(shader->id,key);};
            loc={shader->id,
                 glGetAttribLocation(shader->id,"aJoints"),glGetAttribLocation(shader->id,"aWeights"),
                 u("hasNodeMat"),u("hasSkin"),u("nodeMat"),u("nodeNormalMat"),u("jointRows"),
                 u("origin"),u("angles"),u("move"),u("stretch"),u("localAngles"),u("pivot"),u("fit"),u("zoom"),
                 u("displaceAmt"),u("explode"),u("fov"),u("uvScroll"),
                 u("videoMap"),u("albedoMap"),u("normalMap"),u("emissiveMap"),u("mrMap"),u("aoMap"),
                 u("keyDir"),u("reflectGain"),u("factor"),u("emissiveFactor"),u("emissiveGain"),u("pbr"),u("normalScale"),u("cutoff"),
                 u("uvMat"),u("uvOff"),u("uvSet"),u("hasTex"),
                 u("hasUV"),u("mapped"),u("videoMode"),u("renderPass"),u("idColor"),u("clipEnabled"),u("clipPlane"),
                 u("blended"),u("unlit"),u("display")};
        }
        return true;
    }

    bool prepare(const std::shared_ptr<const glb::Scene>& scene) {
        if(gpu && gpu->scene==scene) return true;
        clearMorph();
        gpu.reset();
        if(!ensureProgram()) return false;
        using Key=std::pair<GLFWwindow*,const glb::Scene*>;
        static thread_local std::map<Key,std::weak_ptr<GpuScene>> cache;
        const Key key{glfwGetCurrentContext(),scene.get()};
        if(auto found=cache.find(key); found!=cache.end()) {
            if(auto existing=found->second.lock()) {
                gpu=std::move(existing);
                return true;
            }
        }
        for(auto it=cache.begin();it!=cache.end();) {
            if(it->second.expired()) it=cache.erase(it);
            else ++it;
        }
        GLint maxTexture=0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxTexture);
        for(const auto& image:scene->images)
            if(image.width>maxTexture || image.height>maxTexture) return false;
        auto fresh=std::make_shared<GpuScene>();
        fresh->scene=scene;
        // Sampler state belongs to the texture object on legacy OpenGL.
        // Share uploads only for identical (image, wrap S, wrap T) tuples.
        size_t pixels=0;
        for (const auto& mat:scene->materials)
            for (const auto* slot:{&mat.color,&mat.normal,&mat.emissive,&mat.mr,&mat.ao}) {
                if (slot->image<0) continue;
                if (fresh->textureIds.emplace(GpuScene::TextureKey{slot->image,slot->wrap},
                                              fresh->textureIds.size()).second) {
                    const auto& image=scene->images[slot->image];
                    pixels+=size_t(image.width)*image.height;
                    if (pixels>64u*1024*1024) return false;
                }
            }
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT|GL_CLIENT_PIXEL_STORE_BIT);
        glGenBuffers(1,&fresh->vbo);
        glBindBuffer(GL_ARRAY_BUFFER,fresh->vbo);
        glBufferData(GL_ARRAY_BUFFER,scene->vertices.size()*sizeof(glb::Vertex),scene->vertices.data(),GL_STATIC_DRAW);
        bool ok=fresh->vbo!=0;
        if(ok && !scene->skinVertices.empty()) {
            glGenBuffers(1,&fresh->skinVbo);
            glBindBuffer(GL_ARRAY_BUFFER,fresh->skinVbo);
            glBufferData(GL_ARRAY_BUFFER,scene->skinVertices.size()*sizeof(glb::SkinVertex),
                scene->skinVertices.data(),GL_STATIC_DRAW);
            ok=fresh->skinVbo!=0;
        }
        glBindBuffer(GL_ARRAY_BUFFER,0);
        glGenBuffers(1,&fresh->ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,fresh->ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,scene->indices.size()*sizeof(uint32_t),scene->indices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        GLint prevPbo=0;
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&prevPbo);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glActiveTexture(GL_TEXTURE1);
        fresh->textures.resize(fresh->textureIds.size());
        if(!fresh->textures.empty()) glGenTextures(GLsizei(fresh->textures.size()),fresh->textures.data());
        ok=ok && fresh->ebo!=0;
        for(const auto& [key,i]:fresh->textureIds) {
            if (!ok || !fresh->textures[i]) {ok=false;break;}
            const auto& image=scene->images[key.first];
            glBindTexture(GL_TEXTURE_2D,fresh->textures[i]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,key.second[0]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,key.second[1]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
            GLint width=0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            if(width!=image.width) {ok=false;break;}
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(prevPbo));
        glPopClientAttrib();
        if(!ok) return false;
        cache[key]=fresh;
        gpu=std::move(fresh);
        return true;
    }

    GLuint activeVertexBuffer(const glb::Scene& scene,const glb::Pose* pose) {
        if(!scene.hasMorphs() || !pose || pose->morphWeights.size()!=scene.morphGroups.size())
            return gpu->vbo;
        bool anyNonZero=false;
        for(const auto& wg:pose->morphWeights)
            for(float w:wg) if(std::abs(w)>1e-5f) { anyNonZero=true; break; }
        if(!anyNonZero) return gpu->vbo;
        if(morphOwner!=&scene || !morphVbo) {
            clearMorph();
            morphOwner=&scene;
            // Depth sorting needs random access to the posed vertices even after a solo change.
            keepMorphPose=std::count_if(scene.batches.begin(),scene.batches.end(),[&](const auto& b) {
                return scene.materials[b.material].blend;
            })>1;
            if (keepMorphPose) morphVerts=scene.vertices;
            glGenBuffers(1,&morphVbo);
            glBindBuffer(GL_ARRAY_BUFFER,morphVbo);
            glBufferData(GL_ARRAY_BUFFER,scene.vertices.size()*sizeof(glb::Vertex),scene.vertices.data(),GL_STREAM_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER,0);
            lastMorphWeights=pose->morphWeights;
            for (auto& weights:lastMorphWeights) std::fill(weights.begin(),weights.end(),0.f);
        }
        if(lastMorphWeights!=pose->morphWeights) {
            glBindBuffer(GL_ARRAY_BUFFER,morphVbo);
            for(size_t gi=0;gi<scene.morphGroups.size();gi++) {
                const auto& mg=scene.morphGroups[gi];
                const auto& w=pose->morphWeights[gi];
                if (lastMorphWeights[gi]==w) continue;
                if (!keepMorphPose) morphVerts.resize(mg.vertexCount);
                auto* dst=morphVerts.data()+(keepMorphPose ? mg.vertexStart : 0);
                lastMorphWeights[gi]=w;
                for(uint32_t vi=0;vi<mg.vertexCount;vi++) {
                    const uint32_t dstIdx=mg.vertexStart+vi;
                    glb::Vertex v=scene.vertices[dstIdx];
                    bool normChanged=false;
                    for(size_t ti=0;ti<mg.targets.size() && ti<w.size();ti++) {
                        const float wt=w[ti];
                        if(std::abs(wt)<=1e-6f) continue;
                        if (!mg.targets[ti].posDelta.empty()) {
                            const auto& dp=mg.targets[ti].posDelta[vi];
                            for (int k=0;k<3;++k) v.point[k]+=dp[k]*wt;
                        }
                        if(!mg.targets[ti].normDelta.empty()) {
                            const auto& dn=mg.targets[ti].normDelta[vi];
                            v.normal[0]+=dn[0]*wt; v.normal[1]+=dn[1]*wt; v.normal[2]+=dn[2]*wt;
                            normChanged=true;
                        }
                    }
                    if(normChanged) {
                        const float len=std::hypot(v.normal[0],v.normal[1],v.normal[2]);
                        if(len>1e-6f) { v.normal[0]/=len; v.normal[1]/=len; v.normal[2]/=len; }
                    }
                    dst[vi]=v;
                }
                glBufferSubData(GL_ARRAY_BUFFER,GLintptr(mg.vertexStart*sizeof(glb::Vertex)),
                    GLsizeiptr(mg.vertexCount*sizeof(glb::Vertex)),dst);
            }
            glBindBuffer(GL_ARRAY_BUFFER,0);
        }
        return morphVbo;
    }

    static std::array<float,3> idRgb(int index) {
        // Golden-ratio hue stepping gives clearly separated IDs for Islands / Key.
        const float h=std::fmod(0.13f+0.61803398875f*float(index+1),1.f);
        const float s=0.78f, v=0.92f;
        const float c=v*s, x=c*(1.f-std::abs(std::fmod(h*6.f,2.f)-1.f)), m=v-c;
        float r=0,g=0,b=0;
        const int seg=int(h*6.f)%6;
        if(seg==0){r=c;g=x;} else if(seg==1){r=x;g=c;} else if(seg==2){g=c;b=x;}
        else if(seg==3){g=x;b=c;} else if(seg==4){r=x;b=c;} else {r=c;b=x;}
        return {r+m,g+m,b+m};
    }

    struct TransparentBatch { const glb::Batch* batch; float depth; };
    std::vector<TransparentBatch> transparent;

    // Average camera-space Z after morph, skin/node, part and global transforms.
    // More negative Z is farther away in the Mesh projection.
    float batchDepth(const glb::Batch& batch,const glb::Pose* pose,const std::vector<glb::Vertex>& verts,
                     const glb::Vec3& origin,float radius,const std::array<float,15>& v) const {
        const auto& scene=*gpu->scene;
        glb::Vec3 center{};
        for (size_t i=batch.vertexStart;i<size_t(batch.vertexStart)+batch.vertexCount;++i) {
            const auto& p=verts[i].point;
            if (pose && batch.skin>=0) {
                const auto& skin=scene.skinVertices[i];
                const auto& rows=pose->skinRows[batch.skin];
                const float sum=skin.weights[0]+skin.weights[1]+skin.weights[2]+skin.weights[3];
                for(int j=0;j<4;++j) if(skin.weights[j])
                    for(int k=0;k<3;++k) {
                        const float* r=rows.data()+12*skin.joints[j]+4*k;
                        center[k]+=(r[0]*p[0]+r[1]*p[1]+r[2]*p[2]+r[3])*skin.weights[j]/sum;
                    }
            } else if (pose && batch.node>=0) {
                const auto& m=pose->world[batch.node];
                for(int k=0;k<3;++k) center[k]+=m[k]*p[0]+m[k+4]*p[1]+m[k+8]*p[2]+m[k+12];
            } else for(int k=0;k<3;++k) center[k]+=p[k];
        }
        auto rotate=[&](int a,int b,float degrees) {
            float angle=degrees*.01745329252f, c=std::cos(angle), s=std::sin(angle);
            float x=center[a], y=center[b];
            center[a]=c*x-s*y;
            center[b]=s*x+c*y;
        };
        auto pivot=scene.parts[batch.part].bounds.center();
        for(int k=0;k<3;++k)
            center[k]=(center[k]/batch.vertexCount-pivot[k])*std::exp2(v[12+k]/90)/radius;
        rotate(1,2,v[6]); rotate(2,0,v[7]); rotate(0,1,v[8]);
        for(int k=0;k<3;++k) center[k]+=(pivot[k]-origin[k])/radius+v[9+k]/90;
        rotate(1,2,v[0]); rotate(2,0,v[1]);
        return std::isfinite(center[2]) ? center[2] : 0.f;
    }

    void draw(Size size,GLuint video,int solo,int material,const std::array<float,15>& v,
              const std::vector<float>& reflections,const glb::Pose* pose=nullptr,
              const DrawOptions* optPtr=nullptr) {
        const DrawOptions defaultOpt{};
        const DrawOptions& opt=optPtr ? *optPtr : defaultOpt;
        const auto& loaded=gpu->scene;
        if(loaded->dynamic() && !pose) {
            glb::evaluatePose(*loaded,-1,0.f,fallbackPose);
            pose=&fallbackPose;
        }
        const bool allowBlendPass=opt.renderPass==PASS_BEAUTY;
        transparent.clear();
        if (allowBlendPass) for (const auto& batch:loaded->batches)
            if ((solo<0 || solo==batch.part) && loaded->materials[batch.material].blend)
                transparent.push_back({&batch,0.f});
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glPushAttrib(GL_POLYGON_BIT|GL_LINE_BIT|GL_POINT_BIT);
        const GLuint vbo=activeVertexBuffer(*loaded,pose);
        const auto& bounds=solo<0 ? loaded->bounds : loaded->parts.at(solo).bounds;
        ++stats.passes;
        glUseProgram(shader->id);
        const auto centerOrigin=bounds.center();
        const float radius=bounds.radius();
        glUniform3fv(loc.origin,1,centerOrigin.data());
        glUniform1f(loc.zoom,1.f/radius);
        const float width=bounds.high[0]-bounds.low[0],height=bounds.high[1]-bounds.low[1];
        const float extent=std::max({width/size.width,height/size.height,
            radius/std::min(size.width,size.height),1e-12f});
        const float fit=2.f*v[3]*radius/extent;
        glUniform2f(loc.fit,fit/size.width,fit/size.height);
        constexpr float rad=.01745329252f;
        glUniform3f(loc.angles,v[0]*rad,v[1]*rad,v[2]*rad);
        glUniform3f(loc.localAngles,v[6]*rad,v[7]*rad,v[8]*rad);
        glUniform3f(loc.move,v[9]/90,v[10]/90,v[11]/90);
        glUniform3f(loc.stretch,std::exp2(v[12]/90),std::exp2(v[13]/90),std::exp2(v[14]/90));
        glUniform1f(loc.displaceAmt,opt.displaceAmt);
        glUniform1f(loc.explode,opt.explode);
        glUniform1f(loc.fov,std::clamp(opt.fov,0.f,.45f));
        glUniform2f(loc.uvScroll,opt.uvScroll[0],opt.uvScroll[1]);
        glUniform1f(loc.emissiveGain,std::max(0.f,opt.emissiveGain));
        glUniform1i(loc.videoMode,opt.videoMode);
        glUniform1i(loc.renderPass,opt.renderPass);
        glUniform1i(loc.clipEnabled,opt.clipEnabled ? 1 : 0);
        glUniform1f(loc.clipPlane,opt.clipPlane);
        const float lx=-std::sin(v[4]*rad), ly=std::cos(v[4]*rad), lz=1.4f;
        const float lInv=1.f/std::sqrt(lx*lx+ly*ly+lz*lz);
        glUniform3f(loc.keyDir,lx*lInv,ly*lInv,lz*lInv);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,video);
        glUniform1i(loc.videoMap,0);
        glUniform1i(loc.albedoMap,1);
        glUniform1i(loc.normalMap,2);
        glUniform1i(loc.emissiveMap,3);
        glUniform1i(loc.mrMap,4);
        glUniform1i(loc.aoMap,5);
        glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,gpu->ebo);
        using Vertex=glb::Vertex;
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3,GL_FLOAT,sizeof(Vertex),nullptr);
        glNormalPointer(GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,normal)));
        glColorPointer(4,GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,color)));
        glClientActiveTexture(GL_TEXTURE0);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,uv)));
        glClientActiveTexture(GL_TEXTURE1);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,uv1)));
        const bool bindSkin=gpu->skinVbo!=0 && loc.aJoints>=0 && loc.aWeights>=0;
        if(bindSkin) {
            glBindBuffer(GL_ARRAY_BUFFER,gpu->skinVbo);
            glEnableVertexAttribArray(loc.aJoints);
            glVertexAttribPointer(loc.aJoints,4,GL_UNSIGNED_BYTE,GL_FALSE,sizeof(glb::SkinVertex),nullptr);
            glEnableVertexAttribArray(loc.aWeights);
            glVertexAttribPointer(loc.aWeights,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(glb::SkinVertex),
                reinterpret_cast<void*>(offsetof(glb::SkinVertex,weights)));
        }
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        if(opt.renderStyle==STYLE_WIREFRAME) {
            glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
            glLineWidth(1.5f);
        } else if(opt.renderStyle==STYLE_POINTS) {
            glPolygonMode(GL_FRONT_AND_BACK,GL_POINT);
            glPointSize(3.f);
        }
        glFrontFace(GL_CCW);
        glCullFace(GL_BACK);
        std::array<GLuint,5> boundTex{~0u,~0u,~0u,~0u,~0u};
        int lastMaterial=-1, lastPart=-1, lastUv=-1, lastCull=-1, lastSkin=-2, lastNode=-2, lastFront=GL_CCW;
        glUniform1i(loc.hasSkin,0);
        glUniform1i(loc.hasNodeMat,0);
        auto bindSlot=[&](int i,const glb::TexSlot& slot) {
            const GLuint texId=slot.image<0 ? 0 : gpu->textures[gpu->textureIds.at({slot.image,slot.wrap})];
            if(boundTex[i]!=texId) {
                glActiveTexture(GL_TEXTURE1+i);
                glBindTexture(GL_TEXTURE_2D,texId);
                boundTex[i]=texId;
            }
        };
        const bool allVideoTarget=video!=0 && (opt.videoMode==VIDEO_REFLECT || opt.videoMode==VIDEO_DISPLACE) && material<0;
        if (transparent.size()>1) {
            const auto& verts=vbo==morphVbo ? morphVerts : loaded->vertices;
            for (auto& entry:transparent)
                entry.depth=batchDepth(*entry.batch,pose,verts,centerOrigin,radius,v);
            std::stable_sort(transparent.begin(),transparent.end(),[](auto& a,auto& b){return a.depth<b.depth;});
        }
        auto drawPass=[&](bool blendPass) {
            glUniform1i(loc.blended,blendPass);
            const size_t count=blendPass ? transparent.size() : loaded->batches.size();
            for(size_t bi=0;bi<count;++bi) {
                const auto& batch=blendPass ? *transparent[bi].batch : loaded->batches[bi];
                if(solo>=0 && batch.part!=solo) continue;
                const auto& mat=loaded->materials[batch.material];
                if(allowBlendPass && mat.blend!=blendPass) continue;
                if(batch.material!=lastMaterial) {
                    lastMaterial=batch.material;
                    const int cull=(opt.renderStyle==STYLE_SOLID && !opt.clipEnabled && !mat.doubleSided) ? 1 : 0;
                    if(cull!=lastCull) {
                        if(cull) glEnable(GL_CULL_FACE);
                        else glDisable(GL_CULL_FACE);
                        lastCull=cull;
                    }
                    const float gain=size_t(batch.material)<reflections.size()?reflections[batch.material]:1.f;
                    glUniform1f(loc.reflectGain,std::max(0.f,v[5]*gain));
                    glUniform4fv(loc.factor,1,mat.factorSrgb.data());
                    glUniform3fv(loc.emissiveFactor,1,mat.emissiveSrgb.data());
                    glUniform3f(loc.pbr,mat.metallic,mat.roughness,mat.aoStrength);
                    glUniform1f(loc.normalScale,mat.strength);
                    glUniform1f(loc.cutoff,mat.cutoff);
                    glUniform1i(loc.mapped,video && (allVideoTarget || batch.material==material));
                    glUniform1i(loc.unlit,mat.unlit);
                    glUniform1i(loc.display,mat.display);
                    const glb::TexSlot* slots[5]={&mat.color,&mat.normal,&mat.emissive,&mat.mr,&mat.ao};
                    float mat4[20], off2[10];
                    GLint set[5], has[5];
                    for(int i=0;i<5;i++) {
                        for(int k=0;k<4;k++) mat4[4*i+k]=slots[i]->uvMat[k];
                        off2[2*i]=slots[i]->offset[0]+opt.uvScroll[0];
                        off2[2*i+1]=slots[i]->offset[1]+opt.uvScroll[1];
                        set[i]=slots[i]->texcoord;
                        has[i]=slots[i]->image>=0;
                        bindSlot(i,*slots[i]);
                    }
                    glUniform4fv(loc.uvMat,5,mat4);
                    glUniform2fv(loc.uvOff,5,off2);
                    glUniform1iv(loc.uvSet,5,set);
                    glUniform1iv(loc.hasTex,5,has);
                }
                if(batch.skin!=lastSkin || batch.node!=lastNode) {
                    lastSkin=batch.skin;
                    lastNode=batch.node;
                    int front=GL_CCW;
                    if(batch.skin>=0 && pose && size_t(batch.skin)<pose->skinRows.size() && bindSkin) {
                        const auto& rows=pose->skinRows[batch.skin];
                        glUniform1i(loc.hasSkin,1);
                        glUniform1i(loc.hasNodeMat,0);
                        glUniform4fv(loc.jointRows,GLsizei(rows.size()/4),rows.data());
                    } else if(batch.node>=0 && pose && size_t(batch.node)<pose->world.size()) {
                        glUniform1i(loc.hasSkin,0);
                        glUniform1i(loc.hasNodeMat,1);
                        glUniformMatrix4fv(loc.nodeMat,1,GL_FALSE,pose->world[batch.node].data());
                        glUniformMatrix3fv(loc.nodeNormalMat,1,GL_FALSE,pose->normalMat[batch.node].data());
                        if(pose->worldDet[batch.node]<0.f) front=GL_CW;
                    } else {
                        glUniform1i(loc.hasSkin,0);
                        glUniform1i(loc.hasNodeMat,0);
                    }
                    if(front!=lastFront) {
                        glFrontFace(front);
                        lastFront=front;
                    }
                }
                if(batch.part!=lastPart || opt.renderPass==PASS_PART_ID) {
                    if(batch.part!=lastPart) {
                        lastPart=batch.part;
                        auto center=loaded->parts[batch.part].bounds.center();
                        for(int i=0;i<3;i++) center[i]=(center[i]-centerOrigin[i])/radius;
                        glUniform3fv(loc.pivot,1,center.data());
                    }
                    if(opt.renderPass==PASS_PART_ID) {
                        const int idKey=loaded->parts.size()>1 ? batch.part : batch.material;
                        const auto rgb=idRgb(idKey);
                        glUniform3fv(loc.idColor,1,rgb.data());
                    }
                }
                if(int(batch.uv)!=lastUv) {
                    lastUv=int(batch.uv);
                    glUniform1i(loc.hasUV,batch.uv);
                }
                glDrawElements(GL_TRIANGLES,batch.count,GL_UNSIGNED_INT,
                    reinterpret_cast<const void*>(size_t(batch.first)*sizeof(uint32_t)));
            }
        };
        drawPass(false);
        if(!transparent.empty()) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            drawPass(true);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
        glPopAttrib();
        if(bindSkin) {
            glDisableVertexAttribArray(loc.aJoints);
            glDisableVertexAttribArray(loc.aWeights);
        }
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glClientActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_ARRAY_BUFFER,0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        glPopClientAttrib();
    }
};
}
