#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace video::glb {
using Vec3 = std::array<float,3>;
struct Vertex {
    Vec3 point, normal;
    std::array<float,2> uv, uv1;
    std::array<float,4> color;
};
struct Image { int width=0, height=0; std::vector<unsigned char> rgba; };
struct TexSlot {
    int image=-1, texcoord=0;
    std::array<int,2> wrap{10497,10497};
    std::array<float,2> offset{0.f,0.f}, scale{1.f,1.f};
    float rotation=0.f;
};
struct Material {
    std::string name;
    TexSlot color, normal, emissive, mr, ao;
    float strength=1.f, cutoff=-1.f;
    float metallic=0.f, roughness=.5f, aoStrength=1.f;
    bool blend=false, unlit=false, display=false, doubleSided=false;
    std::array<float,4> factor{1,1,1,1};
    std::array<float,3> emissiveFactor{0,0,0};
};
struct Bounds {
    Vec3 low{1e30f,1e30f,1e30f}, high{-1e30f,-1e30f,-1e30f};
    Vec3 center() const;
    float radius() const;
    void add(Vec3 p);
};
struct Part { std::string name; Bounds bounds; };
struct Batch { int part, material, first, count; bool uv; };
struct Scene {
    Bounds bounds;
    std::vector<Part> parts;
    std::vector<Batch> batches;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Material> materials;
    std::vector<Image> images;
};
std::shared_ptr<const Scene> load(const std::string& path,bool bypassCache=false);
}
