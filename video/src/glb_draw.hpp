#pragma once
#include "glb.hpp"

namespace video {
struct GlbDraw {
    GLuint shader=0, vbo=0, ebo=0;
    struct Uniforms {
        GLint origin=-1, angles=-1, move=-1, stretch=-1, localAngles=-1, pivot=-1, fit=-1, zoom=-1;
        GLint videoMap=-1, albedoMap=-1, normalMap=-1, emissiveMap=-1, mrMap=-1, aoMap=-1;
        GLint light=-1, factor=-1, emissiveFactor=-1, pbr=-1, normalScale=-1, cutoff=-1;
        GLint uvTransform=-1, uvRot=-1, uvSet=-1, hasTex=-1;
        GLint hasUV=-1, mapped=-1, blended=-1, unlit=-1, display=-1;
    } loc;
    std::vector<GLuint> textures;
    std::shared_ptr<const glb::Scene> loaded;
    ~GlbDraw() {
        clear();
        if(shader) glDeleteProgram(shader);
    }
    void clear() {
        if(ebo) glDeleteBuffers(1,&ebo);
        ebo=0;
        if(vbo) glDeleteBuffers(1,&vbo);
        vbo=0;
        if(!textures.empty()) glDeleteTextures(GLsizei(textures.size()),textures.data());
        textures.clear();
        loaded.reset();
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
    tint=gl_Color;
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
uniform vec4 uvTransform[5];
uniform float uvRot[5];
uniform int uvSet[5];
uniform int hasTex[5];
uniform bool mapped, hasUV, blended, unlit, display;
uniform vec4 factor;
uniform vec3 emissiveFactor, pbr;
uniform float normalScale, cutoff;
uniform vec2 light;
vec2 slotUV(int slot) {
    vec2 p=uvSet[slot]==1 ? uv1 : uv0;
    float r=uvRot[slot];
    float c=cos(r), s=sin(r);
    vec2 q=p*uvTransform[slot].zw;
    return vec2(q.x*c+q.y*s,-q.x*s+q.y*c)+uvTransform[slot].xy;
}
void main() {
    vec3 n=normalize(normal);
    if(!gl_FrontFacing) n=-n;
    if(hasTex[1]!=0) {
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
    vec3 color=paint.rgb*pow(max(factor.rgb*tint.rgb,vec3(0.)),vec3(1./2.2));
    vec3 em=(hasTex[2]!=0 ? texture(emissiveMap,slotUV(2)).rgb : vec3(1.))*pow(max(emissiveFactor,vec3(0.)),vec3(1./2.2));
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
        vec3 key=normalize(vec3(-sin(light.x),cos(light.x),1.4));
        vec3 eye=normalize(vec3(0.,0.,10.)-point);
        float diffuse=(.57*occ+.48*max(0.,dot(n,key)))*mix(1.,.45,metal);
        float shininess=exp2(mix(7.5,2.5,rough));
        float specPower=mix(.32,.06,rough)*pow(max(0.,dot(n,normalize(eye+key))),shininess);
        vec3 specTint=mix(vec3(1.),color,metal);
        lit=color*diffuse+light.y*specTint*specPower+em;
    }
    if(blended) {
        float a=clamp(alpha,0.,1.);
        gl_FragColor=vec4(lit*a,a);
    } else {
        gl_FragColor=vec4(lit,1.);
    }
}
)GLSL";

    bool prepare(const std::shared_ptr<const glb::Scene>& scene) {
        if(loaded==scene) return true;
        clear();
        if(!shader) {
            shader=VideoProgram::link(vs,fs);
            if(shader) {
                auto u=[&](const char* key){return glGetUniformLocation(shader,key);};
                loc={u("origin"),u("angles"),u("move"),u("stretch"),u("localAngles"),u("pivot"),u("fit"),u("zoom"),
                     u("videoMap"),u("albedoMap"),u("normalMap"),u("emissiveMap"),u("mrMap"),u("aoMap"),
                     u("light"),u("factor"),u("emissiveFactor"),u("pbr"),u("normalScale"),u("cutoff"),
                     u("uvTransform"),u("uvRot"),u("uvSet"),u("hasTex"),
                     u("hasUV"),u("mapped"),u("blended"),u("unlit"),u("display")};
            }
        }
        if(!shader) return false;
        GLint maxTexture=0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxTexture);
        for(const auto& image:scene->images)
            if(image.width>maxTexture || image.height>maxTexture) return false;
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT|GL_CLIENT_PIXEL_STORE_BIT);
        glGenBuffers(1,&vbo);
        glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,scene->vertices.size()*sizeof(glb::Vertex),scene->vertices.data(),GL_STATIC_DRAW);
        glGenBuffers(1,&ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,scene->indices.size()*sizeof(uint32_t),scene->indices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glActiveTexture(GL_TEXTURE1);
        textures.resize(scene->images.size());
        if(!textures.empty()) glGenTextures(GLsizei(textures.size()),textures.data());
        bool ok=vbo!=0 && ebo!=0;
        for(size_t i=0;i<textures.size();i++) {
            const auto& image=scene->images[i];
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
            GLint width=0;
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            if(width!=image.width) {ok=false;break;}
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        glPopClientAttrib();
        if(!ok) {clear();return false;}
        loaded=scene;
        return true;
    }

    void draw(Size size,GLuint video,int solo,int material,const std::array<float,15>& v,
              const std::vector<float>& reflections) {
        const auto& bounds=solo<0 ? loaded->bounds : loaded->parts.at(solo).bounds;
        glUseProgram(shader);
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
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,video);
        glUniform1i(loc.videoMap,0);
        glUniform1i(loc.albedoMap,1);
        glUniform1i(loc.normalMap,2);
        glUniform1i(loc.emissiveMap,3);
        glUniform1i(loc.mrMap,4);
        glUniform1i(loc.aoMap,5);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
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
        auto bindSlot=[&](GLenum unit,const glb::TexSlot& slot) {
            glActiveTexture(unit);
            glBindTexture(GL_TEXTURE_2D,slot.image<0 ? 0 : textures[slot.image]);
            if(slot.image>=0) {
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,slot.wrap[0]);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,slot.wrap[1]);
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
                auto center=loaded->parts[batch.part].bounds.center();
                for(int i=0;i<3;i++) center[i]=(center[i]-centerOrigin[i])/radius;
                glUniform3fv(loc.pivot,1,center.data());
                const float gain=size_t(batch.material)<reflections.size()?reflections[batch.material]:1.f;
                glUniform2f(loc.light,v[4]*rad,v[5]*gain);
                glUniform4fv(loc.factor,1,mat.factor.data());
                glUniform3fv(loc.emissiveFactor,1,mat.emissiveFactor.data());
                glUniform3f(loc.pbr,mat.metallic,mat.roughness,mat.aoStrength);
                glUniform1f(loc.normalScale,mat.strength);
                glUniform1f(loc.cutoff,mat.cutoff);
                glUniform1i(loc.hasUV,batch.uv);
                glUniform1i(loc.mapped,video && batch.material==material);
                glUniform1i(loc.unlit,mat.unlit);
                glUniform1i(loc.display,mat.display);
                const glb::TexSlot* slots[5]={&mat.color,&mat.normal,&mat.emissive,&mat.mr,&mat.ao};
                float xform[20], rot[5];
                GLint set[5], has[5];
                for(int i=0;i<5;i++) {
                    xform[4*i]=slots[i]->offset[0];
                    xform[4*i+1]=slots[i]->offset[1];
                    xform[4*i+2]=slots[i]->scale[0];
                    xform[4*i+3]=slots[i]->scale[1];
                    rot[i]=slots[i]->rotation;
                    set[i]=slots[i]->texcoord;
                    has[i]=slots[i]->image>=0;
                    bindSlot(GL_TEXTURE1+i,*slots[i]);
                }
                glUniform4fv(loc.uvTransform,5,xform);
                glUniform1fv(loc.uvRot,5,rot);
                glUniform1iv(loc.uvSet,5,set);
                glUniform1iv(loc.hasTex,5,has);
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
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glClientActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
        glPopClientAttrib();
    }
};
}
