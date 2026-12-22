#pragma once
#include "glb.hpp"

namespace video {
struct GlbDraw {
    GLuint shader=0, vbo=0;
    struct Uniforms {
        GLint origin=-1, angles=-1, move=-1, stretch=-1, localAngles=-1, pivot=-1, fit=-1, zoom=-1;
        GLint videoMap=-1, albedoMap=-1, normalMap=-1, light=-1, factor=-1, normalScale=-1, cutoff=-1;
        GLint hasColor=-1, hasNormal=-1, hasUV=-1, mapped=-1, blended=-1;
    } loc;
    std::vector<GLuint> textures;
    std::shared_ptr<const glb::Scene> loaded;
    ~GlbDraw() {
        clear();
        if(shader) glDeleteProgram(shader);
    }
    void clear() {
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
out vec2 uv, fallbackUV;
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
    uv=gl_MultiTexCoord0.xy;
    gl_Position=vec4(point.xy*fit,-point.z*.05,max(.25,1.-point.z*.10));
}
)GLSL";

    static constexpr auto fs=R"GLSL(#version 130
in vec3 point, normal;
in vec2 uv, fallbackUV;
in vec4 tint;
uniform sampler2D videoMap, albedoMap, normalMap;
uniform bool hasColor, hasNormal, mapped, hasUV, blended;
uniform vec4 factor;
uniform float normalScale, cutoff;
uniform vec2 light;
void main() {
    vec3 n=normalize(normal);
    if(!gl_FrontFacing) n=-n;
    if(hasNormal) {
        vec3 dx=dFdx(point),dy=dFdy(point);
        vec2 du=dFdx(uv),dv=dFdy(uv);
        vec3 a=cross(dy,n),b=cross(n,dx);
        vec3 t=a*du.x+b*dv.x, bit=a*du.y+b*dv.y;
        float len=max(dot(t,t),dot(bit,bit));
        vec3 bump=texture(normalMap,uv).xyz*2.-1.;
        // glTF normal maps use OpenGL +Y (up = -V), while derivative bit points along +V.
        if(len>1e-20) n=normalize(n*bump.z+(t*bump.x-bit*bump.y)*normalScale*inversesqrt(len));
    }
    vec4 paint=hasColor ? texture(albedoMap,uv) : vec4(1.);
    float alpha=paint.a*factor.a*tint.a;
    if(cutoff>=0. && alpha<cutoff) discard;
    vec3 color=paint.rgb*pow(max(factor.rgb*tint.rgb,vec3(0.)),vec3(1./2.2));
    if(mapped) {
        // Embedded images are uploaded top row first. Rack video uses bottom-left UVs.
        vec2 videoUV=hasUV ? fract(uv) : .5+.5*fallbackUV;
        if(hasUV) videoUV.y=1.-videoUV.y;
        vec4 feed=texture(videoMap,videoUV);
        color=mix(color,feed.rgb,clamp(feed.a,0.,1.));
    }
    vec3 key=normalize(vec3(-sin(light.x),cos(light.x),1.4));
    vec3 eye=normalize(vec3(0.,0.,10.)-point);
    float diffuse=.57+.48*max(0.,dot(n,key));
    float spec=.15*pow(max(0.,dot(n,normalize(eye+key))),36.);
    vec3 lit=color*diffuse+light.y*spec;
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
                     u("videoMap"),u("albedoMap"),u("normalMap"),u("light"),u("factor"),u("normalScale"),u("cutoff"),
                     u("hasColor"),u("hasNormal"),u("hasUV"),u("mapped"),u("blended")};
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
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glActiveTexture(GL_TEXTURE1);
        textures.resize(scene->images.size());
        if(!textures.empty()) glGenTextures(GLsizei(textures.size()),textures.data());
        bool ok=vbo!=0;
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
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glClientActiveTexture(GL_TEXTURE0);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        using Vertex=glb::Vertex;
        glVertexPointer(3,GL_FLOAT,sizeof(Vertex),nullptr);
        glNormalPointer(GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,normal)));
        glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,uv)));
        glColorPointer(4,GL_FLOAT,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,color)));
        auto bindTexture=[&](GLenum unit,int id,const std::array<int,2>& wrap) {
            glActiveTexture(unit);
            glBindTexture(GL_TEXTURE_2D,id<0 ? 0 : textures[id]);
            if(id>=0) {
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap[0]);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap[1]);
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
                glUniform1f(loc.normalScale,mat.strength);
                glUniform1f(loc.cutoff,mat.cutoff);
                glUniform1i(loc.hasColor,mat.color>=0);
                glUniform1i(loc.hasNormal,mat.normal>=0);
                glUniform1i(loc.hasUV,batch.uv);
                glUniform1i(loc.mapped,video && batch.material==material);
                bindTexture(GL_TEXTURE1,mat.color,mat.colorWrap);
                bindTexture(GL_TEXTURE2,mat.normal,mat.normalWrap);
                glDrawArrays(GL_TRIANGLES,batch.first,batch.count);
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
        glPopClientAttrib();
    }
};
}
