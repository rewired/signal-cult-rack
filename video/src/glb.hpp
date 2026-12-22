#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace video::glb {
using Vec3 = std::array<float,3>;
struct Vertex { Vec3 point, normal; std::array<float,2> uv; std::array<float,4> color; };
struct Image { int width=0, height=0; std::vector<unsigned char> rgba; };
struct Material {
    std::string name;
    int color=-1, normal=-1;
    std::array<int,2> colorWrap{10497,10497}, normalWrap{10497,10497};
    float strength=1, cutoff=-1;
    bool blend=false;
    std::array<float,4> factor{1,1,1,1};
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
    std::vector<Material> materials;
    std::vector<Image> images;
};
std::shared_ptr<const Scene> load(const std::string& path);
}
