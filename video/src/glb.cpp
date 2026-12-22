#include "glb.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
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
    std::shared_ptr<Scene> scene=std::make_shared<Scene>();
    std::map<const cgltf_image*,int> ids;
    size_t pixels=0;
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
            result.metallic=std::clamp(finiteOr(mr.metallic_factor,1.f),0.f,1.f);
            result.roughness=std::clamp(finiteOr(mr.roughness_factor,1.f),0.f,1.f);
            result.mr=texSlot(mr.metallic_roughness_texture);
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
        result.unlit=m.unlit!=0;
        result.doubleSided=m.double_sided!=0;
        if (m.alpha_mode==cgltf_alpha_mode_mask)
            result.cutoff=finiteOr(m.alpha_cutoff,.5f);
        else if (m.alpha_mode==cgltf_alpha_mode_blend)
            result.blend=true;
        scene->materials.push_back(result);
    }
    void primitive(const cgltf_data& doc,const cgltf_primitive& p,int part,const float* m) {
        if (p.type!=cgltf_primitive_type_triangles && p.type!=cgltf_primitive_type_triangle_strip &&
            p.type!=cgltf_primitive_type_triangle_fan) return;
        require(!p.has_draco_mesh_compression,"Expected uncompressed triangles");
        const auto* pos=cgltf_find_accessor(&p,cgltf_attribute_type_position,0);
        const auto* norm=cgltf_find_accessor(&p,cgltf_attribute_type_normal,0);
        const auto* uv=cgltf_find_accessor(&p,cgltf_attribute_type_texcoord,0);
        const auto* uv1=cgltf_find_accessor(&p,cgltf_attribute_type_texcoord,1);
        const auto* color=cgltf_find_accessor(&p,cgltf_attribute_type_color,0);
        require(pos && pos->type==cgltf_type_vec3 && (!norm || norm->type==cgltf_type_vec3)
                && (!uv || uv->type==cgltf_type_vec2) && (!uv1 || uv1->type==cgltf_type_vec2)
                && (!color || color->type==cgltf_type_vec3 || color->type==cgltf_type_vec4)
                && (!p.indices || p.indices->type==cgltf_type_scalar),"Invalid GLB attributes");
        const cgltf_accessor* attrs[]={p.indices,pos,norm,uv,uv1,color};
        for (const auto* attr : attrs) checkAccessor(attr);
        const size_t rawCount=p.indices?p.indices->count:pos->count;
        const size_t triCount=p.type==cgltf_primitive_type_triangles ? rawCount/3 :
            (rawCount>=3 ? rawCount-2 : 0);
        if (!triCount) return;
        const size_t indexCount=triCount*3;
        require((p.type!=cgltf_primitive_type_triangles || rawCount%3==0) &&
                indexCount<=6000000-scene->indices.size(),"Invalid or oversized GLB triangle list");
        int materialId=p.material?int(p.material-doc.materials):int(doc.materials_count);
        if (!p.material && scene->materials.size()==doc.materials_count) {
            Material fallback; fallback.name="Default"; scene->materials.push_back(fallback);
        }
        auto& mat=scene->materials[materialId];
        for (const auto* slot : {&mat.color,&mat.normal,&mat.emissive,&mat.mr,&mat.ao})
            if (slot->image>=0)
                require(slot->texcoord==0 ? uv!=nullptr : uv1!=nullptr,"Texture has no UV coordinates");
        const int firstIndex=int(scene->indices.size());
        Vec3 x{m[0],m[1],m[2]},y{m[4],m[5],m[6]},z{m[8],m[9],m[10]};
        Vec3 a=cross(y,z),b=cross(z,x),c=cross(x,y);
        float sign=(x[0]*a[0]+x[1]*a[1]+x[2]*a[2])<0?-1.f:1.f;
        auto rawIndex=[&](size_t j) -> size_t {
            return p.indices ? cgltf_accessor_read_index(p.indices,j) : j;
        };
        auto readVertex=[&](size_t index) {
            Vertex v{{},{},{},{},{1,1,1,1}};
            Vec3 q{},n{};
            auto read=[&](const cgltf_accessor* attr,auto& out) {
                if (attr) require(index<attr->count && cgltf_accessor_read_float(attr,index,out.data(),out.size()),
                                  "Invalid GLB vertex");
            };
            read(pos,q); read(norm,n); read(uv,v.uv); read(uv1,v.uv1); read(color,v.color);
            for (float& f : v.uv) f=finiteOr(f,0.f);
            for (float& f : v.uv1) f=finiteOr(f,0.f);
            for (float& f : v.color) f=finiteOr(f,1.f);
            for (int i=0;i<3;i++) {
                v.point[i]=x[i]*q[0]+y[i]*q[1]+z[i]*q[2]+m[12+i];
                v.normal[i]=sign*(a[i]*n[0]+b[i]*n[1]+c[i]*n[2]);
            }
            v.normal=unit(v.normal);
            scene->parts[part].bounds.add(v.point);
            scene->bounds.add(v.point);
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
            // Normalize mirrored node transforms to CCW winding so GL_CULL_FACE and flat normals stay outward.
            if (sign<0.f) std::swap(tri[1],tri[2]);
            return tri;
        };
        scene->indices.reserve(scene->indices.size()+indexCount);
        if (norm) {
            scene->vertices.reserve(scene->vertices.size()+std::min<size_t>(pos->count,indexCount));
            std::vector<uint32_t> remap(pos->count,~0u);
            for (size_t t=0;t<triCount;t++) {
                for (size_t idx : triangleAt(t)) {
                    require(idx<pos->count,"Invalid GLB vertex");
                    if (remap[idx]==~0u) {
                        require(scene->vertices.size()<6000000,"Oversized GLB vertex buffer");
                        remap[idx]=uint32_t(scene->vertices.size());
                        scene->vertices.push_back(readVertex(idx));
                    }
                    scene->indices.push_back(remap[idx]);
                }
            }
        } else {
            require(indexCount<=6000000-scene->vertices.size(),"Invalid or oversized GLB triangle list");
            scene->vertices.reserve(scene->vertices.size()+indexCount);
            for (size_t t=0;t<triCount;t++) {
                const auto triIdx=triangleAt(t);
                const uint32_t base=uint32_t(scene->vertices.size());
                for (int k=0;k<3;k++) scene->vertices.push_back(readVertex(triIdx[k]));
                Vertex* tri=scene->vertices.data()+base;
                auto face=unit(cross(sub(tri[1].point,tri[0].point),sub(tri[2].point,tri[0].point)));
                for (int k=0;k<3;k++) {
                    tri[k].normal=face;
                    scene->indices.push_back(base+uint32_t(k));
                }
            }
        }
        scene->batches.push_back({part,materialId,firstIndex,int(indexCount),uv!=nullptr});
    }
    void node(const cgltf_data& doc,const cgltf_node& n,int part,int depth) {
        require(depth<128 && !n.skin && !n.has_mesh_gpu_instancing,"Unsupported skin, instancing or node depth");
        if (n.mesh) {
            float world[16];
            cgltf_node_transform_world(&n,world);
            for(size_t i=0;i<n.mesh->primitives_count;i++) primitive(doc,n.mesh->primitives[i],part,world);
        }
        for(size_t i=0;i<n.children_count;i++) node(doc,*n.children[i],part,depth+1);
    }
};

std::shared_ptr<const Scene> load(const std::string& path,bool bypassCache) {
    namespace fs=std::filesystem;
    const auto fsPath=fs::u8path(path);
    using CacheKey=std::tuple<std::string,uintmax_t,int64_t>;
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
    const CacheKey key{keyPath,hasSize ? fileSize : 0,cacheable ? int64_t(mtime.time_since_epoch().count()) : 0};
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
    for(size_t i=0;i<doc->materials_count;i++) loader.material(doc->materials[i]);
    auto* active=doc->scene?doc->scene:doc->scenes;
    auto** roots=active->nodes;
    size_t count=active->nodes_count;
    // Unwrap export basis nodes. Retain the first branching level as solo groups.
    while(count==1 && !roots[0]->mesh && roots[0]->children_count==1) roots=roots[0]->children;
    if(count==1 && !roots[0]->mesh && roots[0]->children_count>1 && doc->materials_count!=1) {
        count=roots[0]->children_count;
        roots=roots[0]->children;
    }
    auto& scene=*loader.scene;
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
    std::stable_sort(scene.batches.begin(),scene.batches.end(),[&](const Batch& lhs,const Batch& rhs){
        const bool lb=scene.materials[lhs.material].blend, rb=scene.materials[rhs.material].blend;
        return std::tie(lb,lhs.material,lhs.part)<std::tie(rb,rhs.material,rhs.part);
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
}
