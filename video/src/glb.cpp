#include "glb.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <tuple>
#define CGLTF_IMPLEMENTATION
#include "../vendor/cgltf.h"
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include "../vendor/mesh_stb_image.h"

namespace video::glb {
static void require(bool valid,const char* why) {
    if (!valid) throw std::runtime_error(why);
}
Vec3 Bounds::center() const {
    Vec3 c{};
    for(int i=0;i<3;i++) c[i]=(high[i]+low[i])*.5f;
    return c;
}
float Bounds::radius() const {
    float r=0;
    for(int i=0;i<3;i++) r=std::max(r,(high[i]-low[i])*.5f);
    return std::max(r,1e-8f);
}
void Bounds::add(Vec3 p) {
    for(int i=0;i<3;i++) {
        require(std::abs(p[i])<1e25f,"Invalid GLB position");
        low[i]=std::min(low[i],p[i]);
        high[i]=std::max(high[i],p[i]);
    }
}
static Vec3 sub(Vec3 a,Vec3 b) {
    return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};
}
static Vec3 cross(Vec3 a,Vec3 b) {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
static Vec3 unit(Vec3 n) {
    float s=std::hypot(n[0],n[1],n[2]);
    if (!(std::isfinite(s) && s>0)) return {0,0,1};
    return {n[0]/s,n[1]/s,n[2]/s};
}
static float finiteOr(float v,float fallback) {
    return std::isfinite(v) ? v : fallback;
}
static float toSrgb(float v) {
    return v>0.f ? std::pow(v,1.f/2.2f) : 0.f;
}
static Mat4 mat4Identity() {
    return {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
}
static Mat4 mat4Mul(const Mat4& a,const Mat4& b) {
    Mat4 r{};
    for(int c=0;c<4;c++) {
        for(int row=0;row<4;row++) {
            r[c*4+row]=a[0*4+row]*b[c*4+0]+a[1*4+row]*b[c*4+1]+
                       a[2*4+row]*b[c*4+2]+a[3*4+row]*b[c*4+3];
        }
    }
    return r;
}
static Vec4 quatNormalize(Vec4 q) {
    const float len=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
    if (!(std::isfinite(len) && len>1e-12f)) return {0.f,0.f,0.f,1.f};
    const float inv=1.f/len;
    return {q[0]*inv,q[1]*inv,q[2]*inv,q[3]*inv};
}
static Vec4 quatSlerp(Vec4 a,Vec4 b,float t) {
    a=quatNormalize(a);
    b=quatNormalize(b);
    float dot=a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3];
    if (dot<0.f) {
        dot=-dot;
        for(float& v:b) v=-v;
    }
    if (dot>0.9995f) {
        return quatNormalize({
            a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t,
            a[2]+(b[2]-a[2])*t, a[3]+(b[3]-a[3])*t});
    }
    const float theta0=std::acos(std::clamp(dot,-1.f,1.f));
    const float sin0=std::sin(theta0);
    const float s0=std::sin((1.f-t)*theta0)/sin0;
    const float s1=std::sin(t*theta0)/sin0;
    return quatNormalize({
        s0*a[0]+s1*b[0], s0*a[1]+s1*b[1],
        s0*a[2]+s1*b[2], s0*a[3]+s1*b[3]});
}
static Mat4 mat4FromTrs(const Vec3& t,const Vec4& rot,const Vec3& s) {
    const Vec4 q=quatNormalize(rot);
    const float x=q[0],y=q[1],z=q[2],w=q[3];
    const float xx=x*x,yy=y*y,zz=z*z,xy=x*y,xz=x*z,yz=y*z,wx=w*x,wy=w*y,wz=w*z;
    return {
        (1.f-2.f*(yy+zz))*s[0], (2.f*(xy+wz))*s[0],     (2.f*(xz-wy))*s[0],     0.f,
        (2.f*(xy-wz))*s[1],     (1.f-2.f*(xx+zz))*s[1], (2.f*(yz+wx))*s[1],     0.f,
        (2.f*(xz+wy))*s[2],     (2.f*(yz-wx))*s[2],     (1.f-2.f*(xx+yy))*s[2], 0.f,
        t[0],                   t[1],                   t[2],                   1.f
    };
}
static Vec3 mat4TransformPoint(const Mat4& m,const Vec3& q) {
    return {
        m[0]*q[0]+m[4]*q[1]+m[8]*q[2]+m[12],
        m[1]*q[0]+m[5]*q[1]+m[9]*q[2]+m[13],
        m[2]*q[0]+m[6]*q[1]+m[10]*q[2]+m[14]
    };
}
static void computeNormalMat(const Mat4& m,std::array<float,9>& out,float& outDet) {
    const Vec3 x{m[0],m[1],m[2]},y{m[4],m[5],m[6]},z{m[8],m[9],m[10]};
    const Vec3 a=cross(y,z),b=cross(z,x),c=cross(x,y);
    outDet=x[0]*a[0]+x[1]*a[1]+x[2]*a[2];
    const float sign=outDet<0.f?-1.f:1.f;
    out={
        sign*a[0],sign*a[1],sign*a[2],
        sign*b[0],sign*b[1],sign*b[2],
        sign*c[0],sign*c[1],sign*c[2]
    };
}
static int wrapMode(cgltf_int mode) {
    return mode==cgltf_wrap_mode_clamp_to_edge || mode==cgltf_wrap_mode_mirrored_repeat
        ? int(mode) : int(cgltf_wrap_mode_repeat);
}
static std::array<int,2> samplerWrap(const cgltf_texture_view& view) {
    if (!view.texture || !view.texture->sampler) return {cgltf_wrap_mode_repeat,cgltf_wrap_mode_repeat};
    return {wrapMode(view.texture->sampler->wrap_s),wrapMode(view.texture->sampler->wrap_t)};
}
static void checkAccessor(const cgltf_accessor* a) {
    if (!a) return;
    require(!a->is_sparse && a->buffer_view && a->count && a->count<=6000000 && a->stride<=256 &&
            a->offset<=a->buffer_view->size,"Unsupported GLB accessor");
}

struct Importer {
    size_t morphBytes=0;
    // Expand only one accessor at a time. Sparse values are tightly packed even
    // when the optional base data comes from an interleaved buffer view.
    void morphDelta(const cgltf_accessor* attr,const std::vector<size_t>& emitted,
                    std::vector<Vec3>& dst) {
        if (!attr) return;
        constexpr size_t budget=512u*1024*1024;
        require(emitted.size()<=(budget-morphBytes)/sizeof(Vec3),"GLB morph memory limit exceeded");
        morphBytes+=emitted.size()*sizeof(Vec3);
        dst.resize(emitted.size());
        cgltf_accessor base=*attr;
        base.is_sparse=0;
        std::vector<Vec3> expanded;
        if (attr->is_sparse) {
            const auto& sp=attr->sparse;
            require(sp.count<=attr->count && sp.indices_buffer_view && sp.values_buffer_view,
                    "Invalid sparse morph target");
            expanded.resize(attr->count);
            if (base.buffer_view)
                for (size_t i=0;i<base.count;++i)
                    require(cgltf_accessor_read_float(&base,i,expanded[i].data(),3),"Invalid morph base");
            cgltf_accessor idx{};
            idx.type=cgltf_type_scalar;
            idx.component_type=sp.indices_component_type;
            idx.stride=cgltf_component_size(idx.component_type);
            idx.buffer_view=sp.indices_buffer_view;
            idx.offset=sp.indices_byte_offset;
            idx.count=sp.count;
            base.buffer_view=sp.values_buffer_view;
            base.offset=sp.values_byte_offset;
            base.stride=cgltf_calc_size(base.type,base.component_type);
            base.count=sp.count;
            for (const auto* a : {&idx,&base})
                require(a->stride && a->offset<=a->buffer_view->size &&
                        a->count<=(a->buffer_view->size-a->offset)/a->stride,"Invalid sparse morph data");
            size_t previous=0;
            for (size_t i=0;i<sp.count;++i) {
                size_t k=cgltf_accessor_read_index(&idx,i);
                require(k<expanded.size() && (!i || k>previous) &&
                        cgltf_accessor_read_float(&base,i,expanded[k].data(),3),"Invalid sparse morph index");
                previous=k;
            }
        }
        for (size_t i=0;i<emitted.size();++i) {
            const size_t k=emitted[i];
            require(k<attr->count,"Invalid morph vertex");
            if (!expanded.empty()) dst[i]=expanded[k];
            else if (base.buffer_view)
                require(cgltf_accessor_read_float(&base,k,dst[i].data(),3),"Invalid morph target");
            for (auto& f:dst[i]) f=finiteOr(f,0.f);
        }
    }

    std::shared_ptr<Scene> scene=std::make_shared<Scene>();
    std::map<const cgltf_image*,int> ids;
    std::map<const cgltf_node*,int> nodeIds;
    std::vector<int> matRemap;
    int defaultMatId=-1;
    std::vector<uint32_t> remap, remapStamp;
    uint32_t stamp=0;
    size_t pixels=0;
    bool keepNodes=false;

    int image(const cgltf_texture_view& view) {
        if (!view.texture) return -1;
        auto* img=view.texture->image;
        require(img && img->buffer_view && !img->uri,"Use embedded PNG or JPEG images");
        if (ids.count(img)) return ids.at(img);
        auto* data=cgltf_buffer_view_data(img->buffer_view);
        int size=int(img->buffer_view->size), w=0,h=0,c=0;
        require(data && stbi_info_from_memory(data,size,&w,&h,&c) && w>0 && h>0 && w<=8192 && h<=8192,
                "Invalid or unsupported GLB image");
        pixels+=size_t(w)*h;
        require(pixels<=64u*1024*1024,"GLB texture memory limit exceeded");
        std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> rgba(
            stbi_load_from_memory(data,size,&w,&h,&c,4),stbi_image_free);
        require(bool(rgba),"GLB image decode failed");
        int id=int(scene->images.size());
        scene->images.push_back({w,h,{rgba.get(),rgba.get()+size_t(w)*h*4}});
        ids[img]=id;
        return id;
    }
    TexSlot texSlot(const cgltf_texture_view& view) {
        TexSlot slot;
        if (!view.texture) return slot;
        slot.texcoord=int(view.has_transform && view.transform.has_texcoord ? view.transform.texcoord : view.texcoord);
        require(slot.texcoord==0 || slot.texcoord==1,"Use UV set 0 or 1");
        slot.image=image(view);
        slot.wrap=samplerWrap(view);
        if (view.has_transform) {
            slot.offset={finiteOr(view.transform.offset[0],0.f),finiteOr(view.transform.offset[1],0.f)};
            slot.scale={finiteOr(view.transform.scale[0],1.f),finiteOr(view.transform.scale[1],1.f)};
            slot.rotation=finiteOr(view.transform.rotation,0.f);
            const float c=std::cos(slot.rotation), s=std::sin(slot.rotation);
            slot.uvMat={slot.scale[0]*c,slot.scale[1]*s,-slot.scale[0]*s,slot.scale[1]*c};
        }
        return slot;
    }
    void material(const cgltf_material& m) {
        Material result;
        result.name=m.name && *m.name ? m.name : "Material "+std::to_string(scene->materials.size()+1);
        result.display=result.name.rfind("SC_DISPLAY_",0)==0;
        auto& mr=m.pbr_metallic_roughness;
        auto& sg=m.pbr_specular_glossiness;
        const bool spec=m.has_pbr_specular_glossiness;
        auto& color=spec?sg.diffuse_texture:mr.base_color_texture;
        if (spec || m.has_pbr_metallic_roughness) {
            const float* src=spec?sg.diffuse_factor:mr.base_color_factor;
            for(int i=0;i<4;i++) result.factor[i]=finiteOr(src[i],1.f);
        }
        if (m.has_pbr_metallic_roughness && !spec) {
            result.mr=texSlot(mr.metallic_roughness_texture);
            const float mf=std::clamp(finiteOr(mr.metallic_factor,1.f),0.f,1.f);
            const float rf=std::clamp(finiteOr(mr.roughness_factor,1.f),0.f,1.f);
            if (result.mr.image<0 && !mr.has_explicit_factors) {
                result.metallic=0.f;
                result.roughness=.65f;
            } else {
                result.metallic=mf;
                result.roughness=rf;
            }
        } else if (spec) {
            result.metallic=0.f;
            result.roughness=std::clamp(1.f-finiteOr(sg.glossiness_factor,1.f),0.f,1.f);
        }
        result.color=texSlot(color);
        result.normal=texSlot(m.normal_texture);
        result.emissive=texSlot(m.emissive_texture);
        result.ao=texSlot(m.occlusion_texture);
        result.strength=finiteOr(m.normal_texture.scale,1.f);
        result.aoStrength=std::clamp(finiteOr(m.occlusion_texture.scale,1.f),0.f,1.f);
        const float emStrength=m.has_emissive_strength ? std::max(0.f,finiteOr(m.emissive_strength.emissive_strength,1.f)) : 1.f;
        for(int i=0;i<3;i++) result.emissiveFactor[i]=std::max(0.f,finiteOr(m.emissive_factor[i],0.f))*emStrength;
        for(int i=0;i<3;i++) {
            result.factorSrgb[i]=toSrgb(result.factor[i]);
            result.emissiveSrgb[i]=toSrgb(result.emissiveFactor[i]);
        }
        result.factorSrgb[3]=result.factor[3];
        result.unlit=m.unlit!=0;
        result.doubleSided=m.double_sided!=0;
        if (m.alpha_mode==cgltf_alpha_mode_mask)
            result.cutoff=finiteOr(m.alpha_cutoff,.5f);
        else if (m.alpha_mode==cgltf_alpha_mode_blend)
            result.blend=true;
        scene->materials.push_back(result);
    }

    int registerNode(const cgltf_node& n,int part,int depth) {
        if (auto it=nodeIds.find(&n); it!=nodeIds.end()) return it->second;
        require(depth<128,"Unsupported node depth");
        int parentId=-1;
        if (n.parent) parentId=registerNode(*n.parent,part,depth+1);
        Node node;
        node.parent=parentId;
        node.part=part;
        if (n.has_matrix) {
            node.hasMatrix=true;
            for(int i=0;i<16;i++) node.localMatrix[i]=finiteOr(n.matrix[i],(i%5==0)?1.f:0.f);
        } else {
            if (n.has_translation) for(int i=0;i<3;i++) node.translation[i]=finiteOr(n.translation[i],0.f);
            if (n.has_rotation) node.rotation=quatNormalize({
                finiteOr(n.rotation[0],0.f),finiteOr(n.rotation[1],0.f),
                finiteOr(n.rotation[2],0.f),finiteOr(n.rotation[3],1.f)});
            if (n.has_scale) for(int i=0;i<3;i++) node.scale[i]=finiteOr(n.scale[i],1.f);
            node.localMatrix=mat4FromTrs(node.translation,node.rotation,node.scale);
        }
        node.restWorld=parentId<0 ? node.localMatrix : mat4Mul(scene->nodes[parentId].restWorld,node.localMatrix);
        int id=int(scene->nodes.size());
        scene->nodes.push_back(node);
        nodeIds[&n]=id;
        return id;
    }

    struct SkinMap {
        int skinId=-1;
        std::vector<int> jointRemap;
        std::vector<Mat4> restJoints;
    };
    std::map<const cgltf_skin*,SkinMap> skinMaps;

    const SkinMap& prepareSkin(const cgltf_data& doc,const cgltf_skin& s) {
        if (auto it=skinMaps.find(&s); it!=skinMaps.end()) return it->second;
        require(s.joints_count>0 && s.joints_count<=256,"Unsupported GLB skin joint count");
        std::vector<Mat4> rawInv(s.joints_count,mat4Identity());
        if (s.inverse_bind_matrices) {
            checkAccessor(s.inverse_bind_matrices);
            require(s.inverse_bind_matrices->type==cgltf_type_mat4 &&
                    s.inverse_bind_matrices->count>=s.joints_count,"Invalid skin inverseBindMatrices");
            for(size_t j=0;j<s.joints_count;j++) {
                require(cgltf_accessor_read_float(s.inverse_bind_matrices,j,rawInv[j].data(),16),
                        "Invalid skin matrix");
                for(float& f:rawInv[j]) f=finiteOr(f,0.f);
            }
        }
        std::vector<int> used(s.joints_count,s.joints_count<=size_t(kMaxSkinJoints)?1:0);
        if (s.joints_count>size_t(kMaxSkinJoints)) {
            for(size_t ni=0;ni<doc.nodes_count;ni++) {
                const auto& nd=doc.nodes[ni];
                if (nd.skin!=&s || !nd.mesh) continue;
                for(size_t pi=0;pi<nd.mesh->primitives_count;pi++) {
                    const auto& p=nd.mesh->primitives[pi];
                    const auto* jAttr=cgltf_find_accessor(&p,cgltf_attribute_type_joints,0);
                    const auto* wAttr=cgltf_find_accessor(&p,cgltf_attribute_type_weights,0);
                    if (!jAttr || !wAttr) continue;
                    checkAccessor(jAttr);
                    checkAccessor(wAttr);
                    const size_t n=std::min(jAttr->count,wAttr->count);
                    for(size_t v=0;v<n;v++) {
                        cgltf_uint ji[4]{}; float w[4]{};
                        if (cgltf_accessor_read_uint(jAttr,v,ji,4) && cgltf_accessor_read_float(wAttr,v,w,4)) {
                            for(int k=0;k<4;k++)
                                if (w[k]>1e-4f && ji[k]<s.joints_count) used[ji[k]]=1;
                        }
                    }
                }
            }
        }
        SkinMap sm;
        sm.jointRemap.assign(s.joints_count,0);
        Skin skin;
        for(size_t j=0;j<s.joints_count;j++) {
            if (!used[j]) continue;
            require(s.joints[j]!=nullptr,"Missing skin joint node");
            const int nodeId=registerNode(*s.joints[j],-1,0);
            sm.jointRemap[j]=int(skin.joints.size());
            skin.joints.push_back(nodeId);
            skin.inverseBind.push_back(rawInv[j]);
            sm.restJoints.push_back(mat4Mul(scene->nodes[nodeId].restWorld,rawInv[j]));
        }
        if (skin.joints.empty()) {
            require(s.joints[0]!=nullptr,"Missing skin joint node");
            const int nodeId=registerNode(*s.joints[0],-1,0);
            skin.joints.push_back(nodeId);
            skin.inverseBind.push_back(rawInv[0]);
            sm.restJoints.push_back(mat4Mul(scene->nodes[nodeId].restWorld,rawInv[0]));
        }
        require(int(skin.joints.size())<=kMaxSkinJoints,"GLB skin exceeds 64 active joints");
        sm.skinId=int(scene->skins.size());
        scene->skins.push_back(std::move(skin));
        return skinMaps.emplace(&s,std::move(sm)).first->second;
    }

    static const cgltf_accessor* findTargetAttr(const cgltf_morph_target& mt,cgltf_attribute_type type) {
        for(size_t i=0;i<mt.attributes_count;i++)
            if (mt.attributes[i].type==type && mt.attributes[i].index==0) return mt.attributes[i].data;
        return nullptr;
    }
    static std::vector<std::string> parseTargetNames(const char* extrasJson) {
        std::vector<std::string> names;
        if (!extrasJson || !*extrasJson) return names;
        std::string s(extrasJson);
        size_t pos=s.find("\"targetNames\"");
        if (pos==std::string::npos) return names;
        pos=s.find('[',pos+13);
        if (pos==std::string::npos) return names;
        ++pos;
        while (pos<s.size() && names.size()<size_t(kMaxMorphTargets)) {
            while (pos<s.size() && (s[pos]==' ' || s[pos]=='\t' || s[pos]=='\r' || s[pos]=='\n' || s[pos]==',')) ++pos;
            if (pos>=s.size() || s[pos]==']') break;
            if (s[pos]!='"') break;
            ++pos;
            std::string entry;
            while (pos<s.size() && s[pos]!='"') {
                if (s[pos]=='\\' && pos+1<s.size()) {
                    ++pos;
                    if (s[pos]=='n') entry.push_back(' ');
                    else entry.push_back(s[pos]);
                } else {
                    entry.push_back(s[pos]);
                }
                ++pos;
            }
            if (pos<s.size() && s[pos]=='"') ++pos;
            names.push_back(std::move(entry));
        }
        return names;
    }

    void primitive(const cgltf_data& doc,const cgltf_node& n,const cgltf_primitive& p,int part,int nodeId,
                   const SkinMap* skinMap,const float* m) {
        if (p.type!=cgltf_primitive_type_triangles && p.type!=cgltf_primitive_type_triangle_strip &&
            p.type!=cgltf_primitive_type_triangle_fan) return;
        require(!p.has_draco_mesh_compression,"Expected uncompressed triangles");
        const auto* pos=cgltf_find_accessor(&p,cgltf_attribute_type_position,0);
        const auto* norm=cgltf_find_accessor(&p,cgltf_attribute_type_normal,0);
        const auto* uv=cgltf_find_accessor(&p,cgltf_attribute_type_texcoord,0);
        const auto* uv1=cgltf_find_accessor(&p,cgltf_attribute_type_texcoord,1);
        const auto* color=cgltf_find_accessor(&p,cgltf_attribute_type_color,0);
        const auto* joints=skinMap ? cgltf_find_accessor(&p,cgltf_attribute_type_joints,0) : nullptr;
        const auto* weights=skinMap ? cgltf_find_accessor(&p,cgltf_attribute_type_weights,0) : nullptr;
        const bool skinned=skinMap && joints && weights;
        require(pos && pos->type==cgltf_type_vec3 && (!norm || norm->type==cgltf_type_vec3)
                && (!uv || uv->type==cgltf_type_vec2) && (!uv1 || uv1->type==cgltf_type_vec2)
                && (!color || color->type==cgltf_type_vec3 || color->type==cgltf_type_vec4)
                && (!skinned || (joints->type==cgltf_type_vec4 && weights->type==cgltf_type_vec4))
                && (!p.indices || p.indices->type==cgltf_type_scalar),"Invalid GLB attributes");
        const cgltf_accessor* attrs[]={p.indices,pos,norm,uv,uv1,color,skinned?joints:nullptr,skinned?weights:nullptr};
        for (const auto* attr : attrs) checkAccessor(attr);
        const size_t rawCount=p.indices?p.indices->count:pos->count;
        const size_t triCount=p.type==cgltf_primitive_type_triangles ? rawCount/3 :
            (rawCount>=3 ? rawCount-2 : 0);
        if (!triCount) return;
        const size_t indexCount=triCount*3;
        require((p.type!=cgltf_primitive_type_triangles || rawCount%3==0) &&
                indexCount<=6000000-scene->indices.size(),"Invalid or oversized GLB triangle list");
        int materialId=defaultMatId;
        if (p.material) {
            const size_t rawMat=size_t(p.material-doc.materials);
            materialId=matRemap.at(rawMat);
        } else if (materialId<0) {
            Material fallback; fallback.name="Default";
            materialId=defaultMatId=int(scene->materials.size());
            scene->materials.push_back(fallback);
        }
        auto& mat=scene->materials[materialId];
        for (const auto* slot : {&mat.color,&mat.normal,&mat.emissive,&mat.mr,&mat.ao})
            if (slot->image>=0)
                require(slot->texcoord==0 ? uv!=nullptr : uv1!=nullptr,"Texture has no UV coordinates");
        // Collect valid morph targets on this primitive (up to kMaxMorphTargets).
        const size_t morphCount=std::min<size_t>(p.targets_count,kMaxMorphTargets);
        struct RawMorph { const cgltf_accessor* pos=nullptr; const cgltf_accessor* norm=nullptr; };
        std::vector<RawMorph> rawMorphs;
        if (morphCount>0 && keepNodes) {
            for(size_t ti=0;ti<morphCount;ti++) {
                const auto* mp=findTargetAttr(p.targets[ti],cgltf_attribute_type_position);
                const auto* mn=findTargetAttr(p.targets[ti],cgltf_attribute_type_normal);
                for (const auto* attr:{mp,mn}) if (attr) {
                    require(attr->type==cgltf_type_vec3 && attr->count==pos->count,"Invalid GLB morph accessor");
                    if (attr->buffer_view) {
                        cgltf_accessor base=*attr;
                        base.is_sparse=0;
                        checkAccessor(&base);
                    }
                }
                rawMorphs.push_back({mp,mn});
            }
            if (std::none_of(rawMorphs.begin(),rawMorphs.end(),[](auto& t){return t.pos || t.norm;}))
                rawMorphs.clear();
        }
        const bool hasMorph=!rawMorphs.empty();
        const int firstIndex=int(scene->indices.size());
        const uint32_t vertStart=uint32_t(scene->vertices.size());
        const bool dynamicBatch=skinned || hasMorph || (keepNodes && nodeId>=0);
        Vec3 x{m[0],m[1],m[2]},y{m[4],m[5],m[6]},z{m[8],m[9],m[10]};
        Vec3 a=cross(y,z),b=cross(z,x),c=cross(x,y);
        float sign=(x[0]*a[0]+x[1]*a[1]+x[2]*a[2])<0?-1.f:1.f;
        auto rawIndex=[&](size_t j) -> size_t {
            return p.indices ? cgltf_accessor_read_index(p.indices,j) : j;
        };
        std::vector<size_t> emittedSrcIdx;
        if (hasMorph) emittedSrcIdx.reserve(std::min<size_t>(pos->count,indexCount));
        auto readVertex=[&](size_t index,SkinVertex& outSkin) {
            Vertex v{{},{},{},{},{1,1,1,1}};
            Vec3 q{},nrm{};
            auto read=[&](const cgltf_accessor* attr,auto& out) {
                if (attr) require(index<attr->count && cgltf_accessor_read_float(attr,index,out.data(),out.size()),
                                  "Invalid GLB vertex");
            };
            read(pos,q); read(norm,nrm); read(uv,v.uv); read(uv1,v.uv1); read(color,v.color);
            for (float& f : v.uv) f=finiteOr(f,0.f);
            for (float& f : v.uv1) f=finiteOr(f,0.f);
            for (float& f : v.color) f=finiteOr(f,1.f);
            outSkin={};
            if (skinned) {
                cgltf_uint ji[4]{}; float w[4]{};
                require(index<joints->count && index<weights->count &&
                        cgltf_accessor_read_uint(joints,index,ji,4) &&
                        cgltf_accessor_read_float(weights,index,w,4),"Invalid GLB skin vertex");
                float sum=0.f;
                for(int k=0;k<4;k++) {
                    w[k]=std::max(0.f,finiteOr(w[k],0.f));
                    if (ji[k]>=skinMap->jointRemap.size()) w[k]=0.f;
                    sum+=w[k];
                }
                if (sum>1e-6f) {
                    int total=0, best=0;
                    for(int k=0;k<4;k++) {
                        const int remapped=ji[k]<skinMap->jointRemap.size()?skinMap->jointRemap[ji[k]]:0;
                        outSkin.joints[k]=uint8_t(remapped);
                        const int qv=std::clamp(int(std::lround(255.f*w[k]/sum)),0,255);
                        outSkin.weights[k]=uint8_t(qv);
                        total+=qv;
                        if (w[k]>w[best]) best=k;
                    }
                    if (total==0) outSkin.weights[best]=255;
                }
                v.point=q;
                v.normal=unit(nrm);
            } else if (dynamicBatch) {
                v.point=q;
                v.normal=unit(nrm);
            } else {
                for (int i=0;i<3;i++) {
                    v.point[i]=x[i]*q[0]+y[i]*q[1]+z[i]*q[2]+m[12+i];
                    v.normal[i]=sign*(a[i]*nrm[0]+b[i]*nrm[1]+c[i]*nrm[2]);
                }
                v.normal=unit(v.normal);
                scene->parts[part].bounds.add(v.point);
                scene->bounds.add(v.point);
            }
            return v;
        };
        auto triangleAt=[&](size_t t) -> std::array<size_t,3> {
            std::array<size_t,3> tri;
            if (p.type==cgltf_primitive_type_triangles)
                tri={rawIndex(3*t),rawIndex(3*t+1),rawIndex(3*t+2)};
            else if (p.type==cgltf_primitive_type_triangle_strip)
                tri=(t&1) ? std::array<size_t,3>{rawIndex(t+1),rawIndex(t),rawIndex(t+2)}
                          : std::array<size_t,3>{rawIndex(t),rawIndex(t+1),rawIndex(t+2)};
            else
                tri={rawIndex(0),rawIndex(t+1),rawIndex(t+2)};
            if (!dynamicBatch && sign<0.f) std::swap(tri[1],tri[2]);
            return tri;
        };
        if (skinned && scene->skinVertices.size()<scene->vertices.size())
            scene->skinVertices.resize(scene->vertices.size());
        const bool trackSkin=!scene->skinVertices.empty() || skinned;
        scene->indices.reserve(scene->indices.size()+indexCount);
        if (norm) {
            const size_t est=std::min<size_t>(pos->count,indexCount);
            scene->vertices.reserve(scene->vertices.size()+est);
            if (trackSkin) scene->skinVertices.reserve(scene->vertices.size()+est);
            if (remap.size()<pos->count) {
                remap.resize(pos->count);
                remapStamp.resize(pos->count,0);
            }
            if (++stamp==0) {
                std::fill(remapStamp.begin(),remapStamp.end(),0);
                stamp=1;
            }
            for (size_t t=0;t<triCount;t++) {
                for (size_t idx : triangleAt(t)) {
                    require(idx<pos->count,"Invalid GLB vertex");
                    if (remapStamp[idx]!=stamp) {
                        require(scene->vertices.size()<6000000,"Oversized GLB vertex buffer");
                        remapStamp[idx]=stamp;
                        remap[idx]=uint32_t(scene->vertices.size());
                        SkinVertex sv{};
                        scene->vertices.push_back(readVertex(idx,sv));
                        if (trackSkin) scene->skinVertices.push_back(sv);
                        if (hasMorph) emittedSrcIdx.push_back(idx);
                    }
                    scene->indices.push_back(remap[idx]);
                }
            }
        } else {
            require(indexCount<=6000000-scene->vertices.size(),"Invalid or oversized GLB triangle list");
            scene->vertices.reserve(scene->vertices.size()+indexCount);
            if (trackSkin) scene->skinVertices.reserve(scene->vertices.size()+indexCount);
            for (size_t t=0;t<triCount;t++) {
                const auto triIdx=triangleAt(t);
                const uint32_t base=uint32_t(scene->vertices.size());
                for (int k=0;k<3;k++) {
                    SkinVertex sv{};
                    scene->vertices.push_back(readVertex(triIdx[k],sv));
                    if (trackSkin) scene->skinVertices.push_back(sv);
                    if (hasMorph) emittedSrcIdx.push_back(triIdx[k]);
                }
                Vertex* tri=scene->vertices.data()+base;
                auto face=unit(cross(sub(tri[1].point,tri[0].point),sub(tri[2].point,tri[0].point)));
                for (int k=0;k<3;k++) {
                    tri[k].normal=face;
                    scene->indices.push_back(base+uint32_t(k));
                }
            }
        }
        if (hasMorph && !emittedSrcIdx.empty()) {
            MorphGroup mg;
            mg.node=nodeId;
            mg.vertexStart=vertStart;
            mg.vertexCount=uint32_t(emittedSrcIdx.size());
            mg.defaultWeights.assign(rawMorphs.size(),0.f);
            std::vector<std::string> parsedNames;
            if (n.mesh && n.mesh->target_names && n.mesh->target_names_count>0) {
                for(size_t i=0;i<n.mesh->target_names_count;i++)
                    parsedNames.push_back(n.mesh->target_names[i] ? n.mesh->target_names[i] : "");
            }
            if (parsedNames.empty()) parsedNames=parseTargetNames(n.mesh ? n.mesh->extras.data : nullptr);
            if (parsedNames.empty()) parsedNames=parseTargetNames(p.extras.data);
            mg.targetNames.resize(rawMorphs.size());
            for(size_t ti=0;ti<rawMorphs.size();ti++) {
                mg.targetNames[ti]=(ti<parsedNames.size() && !parsedNames[ti].empty())
                    ? parsedNames[ti] : ("Morph "+std::to_string(ti+1));
            }
            if (scene->morphNames.size()<mg.targetNames.size())
                scene->morphNames=mg.targetNames;
            if (n.weights_count>0) {
                for(size_t i=0;i<std::min(mg.defaultWeights.size(),n.weights_count);i++)
                    mg.defaultWeights[i]=finiteOr(n.weights[i],0.f);
            } else if (n.mesh && n.mesh->weights_count>0) {
                for(size_t i=0;i<std::min(mg.defaultWeights.size(),n.mesh->weights_count);i++)
                    mg.defaultWeights[i]=finiteOr(n.mesh->weights[i],0.f);
            }
            mg.targets.resize(rawMorphs.size());
            for(size_t ti=0;ti<rawMorphs.size();ti++) {
                auto& dst=mg.targets[ti];
                morphDelta(rawMorphs[ti].pos,emittedSrcIdx,dst.posDelta);
                morphDelta(rawMorphs[ti].norm,emittedSrcIdx,dst.normDelta);
            }
            scene->morphGroups.push_back(std::move(mg));
        }
        // Rest bounds follow the same morph -> skin/node order as the vertex shader.
        if (dynamicBatch) {
            for (size_t vi=vertStart;vi<scene->vertices.size();++vi) {
                Vec3 q=scene->vertices[vi].point;
                if (hasMorph) {
                    const auto& mg=scene->morphGroups.back();
                    for (size_t i=0;i<mg.targets.size();++i) {
                        const auto& dp=mg.targets[i].posDelta;
                        if (!dp.empty() && mg.defaultWeights[i]!=0.f)
                            for (int k=0;k<3;++k) q[k]+=dp[vi-vertStart][k]*mg.defaultWeights[i];
                    }
                }
                Vec3 world{};
                if (skinned) {
                    const auto& sv=scene->skinVertices[vi];
                    float sum=0;
                    for (int j=0;j<4;++j) if (sv.weights[j]) {
                        const Vec3 point=mat4TransformPoint(skinMap->restJoints[sv.joints[j]],q);
                        for (int k=0;k<3;++k) world[k]+=point[k]*sv.weights[j];
                        sum+=sv.weights[j];
                    }
                    if (sum>0) for (auto& v:world) v/=sum;
                } else world=mat4TransformPoint(scene->nodes[nodeId].restWorld,q);
                scene->parts[part].bounds.add(world);
                scene->bounds.add(world);
            }
        }
        const bool hasColorUv=uv!=nullptr || (mat.color.texcoord==1 && uv1!=nullptr);
        scene->batches.push_back({part,materialId,firstIndex,int(indexCount),hasColorUv,
            dynamicBatch && !skinned ? nodeId : -1,
            skinned ? skinMap->skinId : -1,vertStart,uint32_t(scene->vertices.size()-vertStart)});
    }

    void markUsedMaterials(const cgltf_data& doc,const cgltf_node& n,std::vector<uint8_t>& used,int depth,bool& hasDynamic) {
        require(depth<128 && !n.has_mesh_gpu_instancing,"Unsupported instancing or node depth");
        if (n.skin) hasDynamic=true;
        if (n.mesh) {
            for(size_t i=0;i<n.mesh->primitives_count;i++) {
                const auto& p=n.mesh->primitives[i];
                if (p.targets_count>0) hasDynamic=true;
                if (p.type!=cgltf_primitive_type_triangles && p.type!=cgltf_primitive_type_triangle_strip &&
                    p.type!=cgltf_primitive_type_triangle_fan) continue;
                if (p.material) used[size_t(p.material-doc.materials)]=1;
            }
        }
        for(size_t i=0;i<n.children_count;i++) markUsedMaterials(doc,*n.children[i],used,depth+1,hasDynamic);
    }

    void node(const cgltf_data& doc,const cgltf_node& n,int part,int depth) {
        require(depth<128 && !n.has_mesh_gpu_instancing,"Unsupported instancing or node depth");
        const int nodeId=keepNodes ? registerNode(n,part,depth) : -1;
        if (n.mesh) {
            float world[16];
            cgltf_node_transform_world(&n,world);
            const SkinMap* skinMap=n.skin ? &prepareSkin(doc,*n.skin) : nullptr;
            for(size_t i=0;i<n.mesh->primitives_count;i++)
                primitive(doc,n,n.mesh->primitives[i],part,nodeId,skinMap,world);
        }
        for(size_t i=0;i<n.children_count;i++) node(doc,*n.children[i],part,depth+1);
    }

    void loadAnimations(const cgltf_data& doc) {
        constexpr size_t kMaxTotalAnimFloats = 16u * 1024u * 1024u;
        size_t totalAnimFloats = 0;
        std::vector<uint8_t> isJointNode(scene->nodes.size(),0);
        for(const auto& sk:scene->skins)
            for(int jn:sk.joints)
                if (jn>=0 && size_t(jn)<isJointNode.size()) isJointNode[jn]=1;
        for(size_t ai=0;ai<doc.animations_count;ai++) {
            const auto& src=doc.animations[ai];
            Animation anim;
            anim.name=src.name && *src.name ? src.name : "Animation "+std::to_string(scene->animations.size()+1);
            for(size_t ci=0;ci<src.channels_count;ci++) {
                const auto& ch=src.channels[ci];
                if (!ch.target_node || !ch.sampler || !ch.sampler->input || !ch.sampler->output) continue;
                auto it=nodeIds.find(ch.target_node);
                if (it==nodeIds.end()) continue;
                const auto* in=ch.sampler->input;
                const auto* out=ch.sampler->output;
                try { checkAccessor(in); checkAccessor(out); } catch (const std::exception&) { continue; }
                if (in->type!=cgltf_type_scalar || in->count==0 || in->count>1000000) continue;
                AnimChannel::Interp interp=AnimChannel::Linear;
                size_t mult=1;
                if (ch.sampler->interpolation==cgltf_interpolation_type_step) interp=AnimChannel::Step;
                else if (ch.sampler->interpolation==cgltf_interpolation_type_cubic_spline) { interp=AnimChannel::CubicSpline; mult=3; }
                AnimChannel dst;
                dst.node=it->second;
                dst.interp=interp;
                int comps=3;
                if (ch.target_path==cgltf_animation_path_type_translation) {
                    dst.path=AnimChannel::Translation; comps=3;
                    if (out->type!=cgltf_type_vec3 || out->count<in->count*mult) continue;
                } else if (ch.target_path==cgltf_animation_path_type_rotation) {
                    dst.path=AnimChannel::Rotation; comps=4;
                    if (out->type!=cgltf_type_vec4 || out->count<in->count*mult) continue;
                } else if (ch.target_path==cgltf_animation_path_type_scale) {
                    dst.path=AnimChannel::Scale; comps=3;
                    if (out->type!=cgltf_type_vec3 || out->count<in->count*mult) continue;
                } else if (ch.target_path==cgltf_animation_path_type_weights) {
                    dst.path=AnimChannel::Weights;
                    if (out->type!=cgltf_type_scalar) continue;
                    const size_t denom=in->count*mult;
                    if (denom==0 || out->count<denom || out->count%denom!=0) continue;
                    const size_t wc=out->count/denom;
                    if (wc==0 || wc>size_t(kMaxMorphTargets)) continue;
                    comps=int(wc);
                    dst.weightCount=comps;
                } else continue;
                const size_t valueFloats=in->count*mult*size_t(comps);
                if (in->count>kMaxTotalAnimFloats || valueFloats>kMaxTotalAnimFloats-in->count ||
                    totalAnimFloats>kMaxTotalAnimFloats-(in->count+valueFloats)) continue;
                dst.times.resize(in->count);
                dst.values.resize(valueFloats);
                bool ok=true;
                for(size_t k=0;k<in->count;k++) {
                    float t=0.f;
                    if (!cgltf_accessor_read_float(in,k,&t,1) || !std::isfinite(t)) { ok=false; break; }
                    t=std::max(0.f,t);
                    if (k>0 && t<dst.times[k-1]) { ok=false; break; }
                    dst.times[k]=t;
                }
                if (!ok) continue;
                if (dst.path==AnimChannel::Weights) {
                    const size_t totalScalars=in->count*mult*size_t(comps);
                    for(size_t k=0;k<totalScalars;k++) {
                        float v=0.f;
                        if (!cgltf_accessor_read_float(out,k,&v,1)) { ok=false; break; }
                        dst.values[k]=finiteOr(v,0.f);
                    }
                } else {
                    for(size_t k=0;k<in->count*mult;k++) {
                        float* v=dst.values.data()+k*size_t(comps);
                        if (!cgltf_accessor_read_float(out,k,v,comps)) { ok=false; break; }
                        for(int j=0;j<comps;j++) v[j]=finiteOr(v[j],(comps==4 && j==3)?1.f:0.f);
                    }
                }
                if (!ok) continue;
                totalAnimFloats += in->count + valueFloats;
                anim.duration=std::max(anim.duration,dst.times.back());
                if (dst.path==AnimChannel::Weights) anim.hasMorph=true;
                else if (dst.node>=0 && size_t(dst.node)<isJointNode.size() && isJointNode[dst.node]) anim.hasSkin=true;
                else anim.hasTrs=true;
                anim.channels.push_back(std::move(dst));
            }
            if (!anim.channels.empty()) {
                require(scene->animations.size()<kMaxClips,"GLB exceeds 4096 animation clips");
                scene->animations.push_back(std::move(anim));
            }
        }
    }
};

std::shared_ptr<const Scene> load(const std::string& path,bool bypassCache,int sceneIndex) {
    namespace fs=std::filesystem;
    const auto fsPath=fs::u8path(path);
    using CacheKey=std::tuple<std::string,uintmax_t,int64_t,int>;
    static std::mutex cacheMutex;
    static std::map<CacheKey,std::weak_ptr<const Scene>> cache;
    std::error_code ec;
    const auto normPath=fs::weakly_canonical(fsPath,ec);
    const std::string keyPath=(ec ? fsPath.lexically_normal() : normPath).u8string();
    ec.clear();
    const auto fileSize=fs::file_size(fsPath,ec);
    const bool hasSize=!ec;
    ec.clear();
    const auto mtime=fs::last_write_time(fsPath,ec);
    const bool cacheable=hasSize && !ec;
    const CacheKey key{keyPath,hasSize ? fileSize : 0,cacheable ? int64_t(mtime.time_since_epoch().count()) : 0,sceneIndex};
    if (!bypassCache && cacheable) {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it=cache.find(key);
        if (it!=cache.end()) {
            if (auto existing=it->second.lock()) return existing;
        }
    }
    std::ifstream in(fsPath,std::ios::binary|std::ios::ate);
    auto length=in.tellg();
    require(length>=28 && length<=256*1024*1024,"GLB missing or larger than 256 MiB");
    std::vector<char> bytes(static_cast<size_t>(length));
    in.seekg(0);
    require(bool(in.read(bytes.data(),length)),"Cannot read GLB");
    cgltf_options opt{};
    opt.type=cgltf_file_type_glb;
    cgltf_data* raw=nullptr;
    require(cgltf_parse(&opt,bytes.data(),bytes.size(),&raw)==cgltf_result_success,"Malformed GLB");
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> doc(raw,cgltf_free);
    require(doc->buffers_count==1 && !doc->buffers[0].uri && doc->bin &&
            doc->buffers[0].size<=doc->bin_size && doc->scenes_count && doc->nodes_count<=32768
            && doc->materials_count<=512,"Expected a self-contained GLB scene");
    for(size_t i=0;i<doc->buffer_views_count;i++) {
        auto& v=doc->buffer_views[i];
        require(!v.has_meshopt_compression && v.offset<=doc->bin_size && v.size<=doc->bin_size-v.offset,
                "Invalid or compressed GLB buffer");
    }
    require(cgltf_load_buffers(&opt,raw,nullptr)==cgltf_result_success &&
            cgltf_validate(raw)==cgltf_result_success,"Invalid GLB layout");
    Importer loader;
    auto& scene=*loader.scene;
    if (doc->asset.generator && *doc->asset.generator) scene.generator=doc->asset.generator;
    scene.sceneNames.reserve(doc->scenes_count);
    for(size_t i=0;i<doc->scenes_count;i++) {
        const char* sn=doc->scenes[i].name;
        scene.sceneNames.push_back(sn && *sn ? sn : ("Scene "+std::to_string(i+1)));
    }
    const int defaultScene=doc->scene ? int(doc->scene-doc->scenes) : 0;
    const int chosenScene=(sceneIndex>=0 && size_t(sceneIndex)<doc->scenes_count) ? sceneIndex : defaultScene;
    scene.activeScene=chosenScene;
    for(size_t i=0;i<doc->cameras_count;i++) {
        const auto& cam=doc->cameras[i];
        CameraInfo info;
        info.name=cam.name && *cam.name ? cam.name : ("Camera "+std::to_string(i+1));
        info.orthographic=cam.type==cgltf_camera_type_orthographic;
        if (cam.type==cgltf_camera_type_perspective)
            info.fovDeg=finiteOr(cam.data.perspective.yfov,0.f)*57.2957795f;
        scene.cameras.push_back(std::move(info));
    }
    auto* active=doc->scenes+chosenScene;
    auto** roots=active->nodes;
    size_t count=active->nodes_count;
    // Unwrap export basis nodes. Retain the first branching level as solo groups.
    while(count==1 && !roots[0]->mesh && roots[0]->children_count==1) roots=roots[0]->children;
    if(count==1 && !roots[0]->mesh && roots[0]->children_count>1) {
        count=roots[0]->children_count;
        roots=roots[0]->children;
    }
    std::vector<uint8_t> usedMat(doc->materials_count,0);
    bool hasDynamic=false;
    for(size_t i=0;i<count;i++) loader.markUsedMaterials(*doc,*roots[i],usedMat,0,hasDynamic);
    loader.keepNodes=hasDynamic || doc->animations_count>0;
    loader.matRemap.assign(doc->materials_count,-1);
    for(size_t i=0;i<doc->materials_count;i++) {
        if (!usedMat[i]) continue;
        loader.matRemap[i]=int(loader.scene->materials.size());
        loader.material(doc->materials[i]);
    }
    for(size_t i=0;i<count;i++) {
        int id=int(scene.parts.size());
        auto* n=roots[i];
        std::string name=n->name && *n->name ? n->name : "Object "+std::to_string(i+1);
        if(name.size()>3 && name.substr(name.size()-3)=="_LP") name.resize(name.size()-3);
        scene.parts.push_back({name,{}});
        size_t before=scene.vertices.size();
        loader.node(*doc,*n,id,0);
        if(scene.vertices.size()==before) scene.parts.pop_back();
    }
    require(!scene.vertices.empty(),"GLB scene has no triangles");
    if (loader.keepNodes && doc->animations_count>0) {
        for(size_t i=0;i<active->nodes_count;i++) {
            std::function<void(const cgltf_node&,int)> regAll=[&](const cgltf_node& n,int depth){
                if (depth>=128) return;
                loader.registerNode(n,-1,depth);
                for(size_t c=0;c<n.children_count;c++) regAll(*n.children[c],depth+1);
            };
            regAll(*active->nodes[i],0);
        }
        loader.loadAnimations(*doc);
    }
    if (!scene.skinVertices.empty() && scene.skinVertices.size()<scene.vertices.size())
        scene.skinVertices.resize(scene.vertices.size());
    std::stable_sort(scene.batches.begin(),scene.batches.end(),[&](const Batch& lhs,const Batch& rhs){
        const bool lb=scene.materials[lhs.material].blend, rb=scene.materials[rhs.material].blend;
        return std::tie(lb,lhs.material,lhs.skin,lhs.node,lhs.part)<
               std::tie(rb,rhs.material,rhs.skin,rhs.node,rhs.part);
    });
    std::shared_ptr<const Scene> result=loader.scene;
    if (cacheable) {
        std::lock_guard<std::mutex> lock(cacheMutex);
        for (auto it=cache.begin();it!=cache.end();) {
            if (it->second.expired()) it=cache.erase(it);
            else ++it;
        }
        cache[key]=result;
    }
    return result;
}

static void sampleChannel(const AnimChannel& ch,float time,float* out,int comps,bool isQuat) {
    const auto& times=ch.times;
    const size_t n=times.size();
    if (n==0) return;
    const size_t stride=(ch.interp==AnimChannel::CubicSpline ? 3 : 1)*size_t(comps);
    auto copyAt=[&](size_t idx) {
        const float* src=ch.values.data()+idx*stride+(ch.interp==AnimChannel::CubicSpline ? comps : 0);
        for(int i=0;i<comps;i++) out[i]=src[i];
    };
    if (n==1 || time<=times.front()) { copyAt(0); return; }
    if (time>=times.back()) { copyAt(n-1); return; }
    auto it=std::upper_bound(times.begin(),times.end(),time);
    const size_t i1=size_t(it-times.begin());
    const size_t i0=i1-1;
    const float t0=times[i0], t1=times[i1], dt=t1-t0;
    if (ch.interp==AnimChannel::Step || dt<=1e-8f) { copyAt(i0); return; }
    const float u=std::clamp((time-t0)/dt,0.f,1.f);
    if (ch.interp==AnimChannel::Linear) {
        const float* a=ch.values.data()+i0*size_t(comps);
        const float* b=ch.values.data()+i1*size_t(comps);
        if (isQuat) {
            const Vec4 q=quatSlerp({a[0],a[1],a[2],a[3]},{b[0],b[1],b[2],b[3]},u);
            for(int i=0;i<4;i++) out[i]=q[i];
        } else {
            for(int i=0;i<comps;i++) out[i]=a[i]+(b[i]-a[i])*u;
        }
        return;
    }
    const float* v0=ch.values.data()+i0*stride+comps;
    const float* b0=ch.values.data()+i0*stride+2*comps;
    const float* a1=ch.values.data()+i1*stride;
    const float* v1=ch.values.data()+i1*stride+comps;
    const float u2=u*u, u3=u2*u;
    const float h00=2.f*u3-3.f*u2+1.f;
    const float h10=u3-2.f*u2+u;
    const float h01=-2.f*u3+3.f*u2;
    const float h11=u3-u2;
    for(int i=0;i<comps;i++)
        out[i]=h00*v0[i]+h10*dt*b0[i]+h01*v1[i]+h11*dt*a1[i];
    if (isQuat) {
        const Vec4 q=quatNormalize({out[0],out[1],out[2],out[3]});
        for(int i=0;i<4;i++) out[i]=q[i];
    }
}

static void sampleLocalPose(const Scene& scene,int animationIndex,float timeSeconds,
                            std::vector<Vec3>& t,std::vector<Vec4>& r,std::vector<Vec3>& s,
                            std::vector<uint8_t>& ov,std::vector<std::vector<float>>& morphW) {
    const size_t nodeCount=scene.nodes.size();
    t.resize(nodeCount); r.resize(nodeCount); s.resize(nodeCount);
    ov.assign(nodeCount,0);
    for(size_t i=0;i<nodeCount;i++) {
        t[i]=scene.nodes[i].translation;
        r[i]=scene.nodes[i].rotation;
        s[i]=scene.nodes[i].scale;
    }
    morphW.resize(scene.morphGroups.size());
    for(size_t gi=0;gi<scene.morphGroups.size();gi++)
        morphW[gi]=scene.morphGroups[gi].defaultWeights;
    if (animationIndex>=0 && size_t(animationIndex)<scene.animations.size()) {
        const auto& anim=scene.animations[animationIndex];
        float wBuf[kMaxMorphTargets];
        for(const auto& ch:anim.channels) {
            if (ch.node<0 || size_t(ch.node)>=nodeCount) continue;
            if (ch.path==AnimChannel::Translation) {
                ov[ch.node]=1;
                sampleChannel(ch,timeSeconds,t[ch.node].data(),3,false);
            } else if (ch.path==AnimChannel::Rotation) {
                ov[ch.node]=1;
                sampleChannel(ch,timeSeconds,r[ch.node].data(),4,true);
            } else if (ch.path==AnimChannel::Scale) {
                ov[ch.node]=1;
                sampleChannel(ch,timeSeconds,s[ch.node].data(),3,false);
            } else if (ch.path==AnimChannel::Weights && ch.weightCount>0 && ch.weightCount<=kMaxMorphTargets) {
                sampleChannel(ch,timeSeconds,wBuf,ch.weightCount,false);
                for(size_t gi=0;gi<scene.morphGroups.size();gi++) {
                    if (scene.morphGroups[gi].node!=ch.node) continue;
                    const size_t cnt=std::min<size_t>(morphW[gi].size(),size_t(ch.weightCount));
                    for(size_t k=0;k<cnt;k++) morphW[gi][k]=wBuf[k];
                }
            }
        }
    }
}

static void finalizePose(const Scene& scene,Pose& out) {
    const size_t nodeCount=scene.nodes.size();
    out.world.resize(nodeCount);
    out.normalMat.resize(nodeCount);
    out.worldDet.resize(nodeCount);
    for(size_t i=0;i<nodeCount;i++) {
        const auto& n=scene.nodes[i];
        const Mat4 local=(n.hasMatrix && !out.scratchOverride[i])
            ? n.localMatrix
            : mat4FromTrs(out.scratchT[i],out.scratchR[i],out.scratchS[i]);
        out.world[i]=n.parent<0 ? local : mat4Mul(out.world[n.parent],local);
        computeNormalMat(out.world[i],out.normalMat[i],out.worldDet[i]);
    }
    out.skinRows.resize(scene.skins.size());
    for(size_t si=0;si<scene.skins.size();si++) {
        const auto& skin=scene.skins[si];
        auto& rows=out.skinRows[si];
        rows.resize(skin.joints.size()*12);
        for(size_t j=0;j<skin.joints.size();j++) {
            const Mat4 m=mat4Mul(out.world[skin.joints[j]],skin.inverseBind[j]);
            float* dst=rows.data()+j*12;
            dst[0]=m[0];  dst[1]=m[4];  dst[2]=m[8];   dst[3]=m[12];
            dst[4]=m[1];  dst[5]=m[5];  dst[6]=m[9];   dst[7]=m[13];
            dst[8]=m[2];  dst[9]=m[6];  dst[10]=m[10]; dst[11]=m[14];
        }
    }
}

void evaluatePose(const Scene& scene,int animationIndex,float timeSeconds,Pose& out) {
    sampleLocalPose(scene,animationIndex,timeSeconds,
        out.scratchT,out.scratchR,out.scratchS,out.scratchOverride,out.morphWeights);
    finalizePose(scene,out);
}

void evaluateBlendedPose(const Scene& scene,int animA,float timeA,int animB,float timeB,float alpha,Pose& out) {
    alpha=std::clamp(alpha,0.f,1.f);
    if (alpha<=1e-5f) { evaluatePose(scene,animA,timeA,out); return; }
    if (alpha>=1.f-1e-5f) { evaluatePose(scene,animB,timeB,out); return; }
    sampleLocalPose(scene,animA,timeA,
        out.scratchT,out.scratchR,out.scratchS,out.scratchOverride,out.morphWeights);
    sampleLocalPose(scene,animB,timeB,
        out.scratchTB,out.scratchRB,out.scratchSB,out.scratchOverrideB,out.scratchMorphB);
    const size_t nodeCount=scene.nodes.size();
    for(size_t i=0;i<nodeCount;i++) {
        out.scratchOverride[i]=out.scratchOverride[i] || out.scratchOverrideB[i];
        for(int k=0;k<3;k++) {
            out.scratchT[i][k]+=alpha*(out.scratchTB[i][k]-out.scratchT[i][k]);
            out.scratchS[i][k]+=alpha*(out.scratchSB[i][k]-out.scratchS[i][k]);
        }
        out.scratchR[i]=quatSlerp(out.scratchR[i],out.scratchRB[i],alpha);
    }
    for(size_t gi=0;gi<out.morphWeights.size();gi++) {
        for(size_t k=0;k<out.morphWeights[gi].size();k++)
            out.morphWeights[gi][k]+=alpha*(out.scratchMorphB[gi][k]-out.morphWeights[gi][k]);
    }
    finalizePose(scene,out);
}
}
