#pragma once
#include "glb.hpp"

namespace video {
struct GlbDraw {
    struct GpuScene {
        std::shared_ptr<const glb::Scene> scene;
        GLuint vbo=0, ebo=0;
        std::vector<GLuint> textures;
        std::vector<std::array<int,2>> textureWrap;
        ~GpuScene() {
            if(ebo) glDeleteBuffers(1,&ebo);
            if(vbo) glDeleteBuffers(1,&vbo);
            if(!textures.empty()) glDeleteTextures(GLsizei(textures.size()),textures.data());
        }
    };
    struct Uniforms {
        GLuint program=0;
        GLint origin=-1, angles=-1, move=-1, stretch=-1, localAngles=-1, pivot=-1, fit=-1, zoom=-1;
        GLint videoMap=-1, albedoMap=-1, normalMap=-1, emissiveMap=-1, mrMap=-1, aoMap=-1;
        GLint keyDir=-1, reflectGain=-1, factor=-1, emissiveFactor=-1, pbr=-1, normalScale=-1, cutoff=-1;
        GLint uvMat=-1, uvOff=-1, uvSet=-1, hasTex=-1;
        GLint hasUV=-1, mapped=-1, blended=-1, unlit=-1, display=-1;
    } loc;
    std::shared_ptr<LinkedProgram> shader;
    std::shared_ptr<GpuScene> gpu;
    void clear() {
        gpu.reset();
    }

    static constexpr auto vs=R"GLSL(#version 130
uniform vec3 origin, angles, move, stretch, localAngles, pivot;
uniform vec2 fit;
uniform float zoom;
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
    vec3 local=(gl_Vertex.xyz-origin)*zoom;
    fallbackUV=local.xy;
    point=rotateAxes(rotateAxes((local-pivot)*stretch,localAngles)+pivot+move,angles);
    normal=rotateAxes(rotateAxes(gl_Normal/stretch,localAngles),angles);
    tint=vec4(pow(max(gl_Color.rgb,vec3(0.)),vec3(1./2.2)),gl_Color.a);
    uv0=gl_MultiTexCoord0.xy;
    uv1=gl_MultiTexCoord1.xy;
    gl_Position=vec4(point.xy*fit,-point.z*.05,max(.25,1.-point.z*.10));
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
uniform bool mapped, hasUV, blended, unlit, display;
uniform vec4 factor;
uniform vec3 emissiveFactor, pbr, keyDir;
uniform float normalScale, cutoff, reflectGain;
vec2 slotUV(int slot) {
    vec2 p=uvSet[slot]==1 ? uv1 : uv0;
    vec4 m=uvMat[slot];
    return vec2(dot(p,m.xy),dot(p,m.zw))+uvOff[slot];
}
void main() {
    vec3 n=normalize(normal);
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
    vec3 color=paint.rgb*factor.rgb*tint.rgb;
    vec3 em=(hasTex[2]!=0 ? texture(emissiveMap,slotUV(2)).rgb : vec3(1.))*emissiveFactor;
    if(mapped) {
        // Embedded images are uploaded top row first. Rack video uses bottom-left UVs.
        vec2 videoUV=hasUV ? fract(cuv) : .5+.5*fallbackUV;
        if(hasUV) videoUV.y=1.-videoUV.y;
        vec4 feed=texture(videoMap,videoUV);
        float fa=clamp(feed.a,0.,1.);
        if(display) {
            color*=1.-fa;
            em+=feed.rgb*fa;
        } else {
            color=mix(color,feed.rgb,fa);
        }
    }
    vec3 lit;
    if(unlit) {
        lit=color+em;
    } else {
        vec2 mrSample=hasTex[3]!=0 ? texture(mrMap,slotUV(3)).gb : vec2(1.);
        float rough=clamp(pbr.y*mrSample.x,.04,1.);
        float metal=clamp(pbr.x*mrSample.y,0.,1.);
        float occ=hasTex[4]!=0 ? mix(1.,texture(aoMap,slotUV(4)).r,pbr.z) : 1.;
        float diffuse=(.57*occ+.48*max(0.,dot(n,keyDir)))*mix(1.,.45,metal);
        lit=color*diffuse+em;
        if(reflectGain>0.) {
            vec3 eye=normalize(vec3(0.,0.,10.)-point);
            float shininess=exp2(mix(7.5,2.5,rough));
            float specPower=mix(.32,.06,rough)*pow(max(0.,dot(n,normalize(eye+keyDir))),shininess);
            lit+=reflectGain*mix(vec3(1.),color,metal)*specPower;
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
        if(!shader) shader=LinkedProgram::acquire("mesh-glb",[]{return VideoProgram::link(vs,fs);});
        if(!shader || !shader->id) return false;
        if(loc.program!=shader->id) {
            auto u=[&](const char* key){return glGetUniformLocation(shader->id,key);};
            loc={shader->id,
                 u("origin"),u("angles"),u("move"),u("stretch"),u("localAngles"),u("pivot"),u("fit"),u("zoom"),
                 u("videoMap"),u("albedoMap"),u("normalMap"),u("emissiveMap"),u("mrMap"),u("aoMap"),
                 u("keyDir"),u("reflectGain"),u("factor"),u("emissiveFactor"),u("pbr"),u("normalScale"),u("cutoff"),
                 u("uvMat"),u("uvOff"),u("uvSet"),u("hasTex"),
                 u("hasUV"),u("mapped"),u("blended"),u("unlit"),u("display")};
        }
        return true;
    }

    bool prepare(const std::shared_ptr<const glb::Scene>& scene) {
        if(gpu && gpu->scene==scene) return true;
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
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT|GL_CLIENT_PIXEL_STORE_BIT);
        glGenBuffers(1,&fresh->vbo);
        glBindBuffer(GL_ARRAY_BUFFER,fresh->vbo);
        glBufferData(GL_ARRAY_BUFFER,scene->vertices.size()*sizeof(glb::Vertex),scene->vertices.data(),GL_STATIC_DRAW);
        glGenBuffers(1,&fresh->ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,fresh->ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,scene->indices.size()*sizeof(uint32_t),scene->indices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glActiveTexture(GL_TEXTURE1);
        fresh->textures.resize(scene->images.size());
        fresh->textureWrap.assign(scene->images.size(),{GL_REPEAT,GL_REPEAT});
        if(!fresh->textures.empty()) glGenTextures(GLsizei(fresh->textures.size()),fresh->textures.data());
        bool ok=fresh->vbo!=0 && fresh->ebo!=0;
        for(size_t i=0;i<fresh->textures.size();i++) {
            const auto& image=scene->images[i];
            glBindTexture(GL_TEXTURE_2D,fresh->textures[i]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
            GLint width=0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            if(width!=image.width) {ok=false;break;}
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        glPopClientAttrib();
        if(!ok) return false;
        cache[key]=fresh;
        gpu=std::move(fresh);
        return true;
    }

    static float toSrgb(float v) {
        return v>0.f ? std::pow(v,1.f/2.2f) : 0.f;
    }

    void draw(Size size,GLuint video,int solo,int material,const std::array<float,15>& v,
              const std::vector<float>& reflections) {
        const auto& loaded=gpu->scene;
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
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glBindBuffer(GL_ARRAY_BUFFER,gpu->vbo);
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
        glFrontFace(GL_CCW);
        glCullFace(GL_BACK);
        std::array<GLuint,5> boundTex{~0u,~0u,~0u,~0u,~0u};
        int lastMaterial=-1, lastPart=-1, lastUv=-1, lastCull=-1;
        auto bindSlot=[&](int i,const glb::TexSlot& slot) {
            const GLuint texId=slot.image<0 ? 0 : gpu->textures[slot.image];
            if(boundTex[i]!=texId) {
                glActiveTexture(GL_TEXTURE1+i);
                glBindTexture(GL_TEXTURE_2D,texId);
                boundTex[i]=texId;
            }
            if(slot.image>=0 && gpu->textureWrap[slot.image]!=slot.wrap) {
                glActiveTexture(GL_TEXTURE1+i);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,slot.wrap[0]);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,slot.wrap[1]);
                gpu->textureWrap[slot.image]=slot.wrap;
            }
        };
        bool hasBlended=false;
        auto drawPass=[&](bool blendPass) {
            glUniform1i(loc.blended,blendPass);
            for(const auto& batch:loaded->batches) {
                if(solo>=0 && batch.part!=solo) continue;
                const auto& mat=loaded->materials[batch.material];
                if(mat.blend!=blendPass) {
                    if(mat.blend) hasBlended=true;
                    continue;
                }
                if(batch.material!=lastMaterial) {
                    lastMaterial=batch.material;
                    const int cull=!mat.doubleSided;
                    if(cull!=lastCull) {
                        if(cull) glEnable(GL_CULL_FACE);
                        else glDisable(GL_CULL_FACE);
                        lastCull=cull;
                    }
                    const float gain=size_t(batch.material)<reflections.size()?reflections[batch.material]:1.f;
                    glUniform1f(loc.reflectGain,std::max(0.f,v[5]*gain));
                    glUniform4f(loc.factor,toSrgb(mat.factor[0]),toSrgb(mat.factor[1]),toSrgb(mat.factor[2]),mat.factor[3]);
                    glUniform3f(loc.emissiveFactor,toSrgb(mat.emissiveFactor[0]),toSrgb(mat.emissiveFactor[1]),toSrgb(mat.emissiveFactor[2]));
                    glUniform3f(loc.pbr,mat.metallic,mat.roughness,mat.aoStrength);
                    glUniform1f(loc.normalScale,mat.strength);
                    glUniform1f(loc.cutoff,mat.cutoff);
                    glUniform1i(loc.mapped,video && batch.material==material);
                    glUniform1i(loc.unlit,mat.unlit);
                    glUniform1i(loc.display,mat.display);
                    const glb::TexSlot* slots[5]={&mat.color,&mat.normal,&mat.emissive,&mat.mr,&mat.ao};
                    float mat4[20], off2[10];
                    GLint set[5], has[5];
                    for(int i=0;i<5;i++) {
                        const float c=std::cos(slots[i]->rotation), s=std::sin(slots[i]->rotation);
                        const float sx=slots[i]->scale[0], sy=slots[i]->scale[1];
                        mat4[4*i]=sx*c; mat4[4*i+1]=sy*s; mat4[4*i+2]=-sx*s; mat4[4*i+3]=sy*c;
                        off2[2*i]=slots[i]->offset[0]; off2[2*i+1]=slots[i]->offset[1];
                        set[i]=slots[i]->texcoord;
                        has[i]=slots[i]->image>=0;
                        bindSlot(i,*slots[i]);
                    }
                    glUniform4fv(loc.uvMat,5,mat4);
                    glUniform2fv(loc.uvOff,5,off2);
                    glUniform1iv(loc.uvSet,5,set);
                    glUniform1iv(loc.hasTex,5,has);
                }
                if(batch.part!=lastPart) {
                    lastPart=batch.part;
                    auto center=loaded->parts[batch.part].bounds.center();
                    for(int i=0;i<3;i++) center[i]=(center[i]-centerOrigin[i])/radius;
                    glUniform3fv(loc.pivot,1,center.data());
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
        if(hasBlended) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            drawPass(true);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
        glDisable(GL_CULL_FACE);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glClientActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        glPopClientAttrib();
    }
};
}
