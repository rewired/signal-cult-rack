#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace video::glb {
using Vec3 = std::array<float,3>;
using Vec4 = std::array<float,4>;
using Mat4 = std::array<float,16>;
inline constexpr int kMaxClips = 4096;
inline constexpr int kMaxSkinJoints = 64;
inline constexpr int kMaxMorphTargets = 32;

struct Vertex {
    Vec3 point, normal;
    std::array<float,2> uv, uv1;
    std::array<float,4> color;
};
struct SkinVertex {
    std::array<uint8_t,4> joints{0,0,0,0};
    std::array<uint8_t,4> weights{255,0,0,0};
};
struct Image { int width=0, height=0; std::vector<unsigned char> rgba; };
struct TexSlot {
    int image=-1, texcoord=0;
    std::array<int,2> wrap{10497,10497};
    std::array<float,2> offset{0.f,0.f}, scale{1.f,1.f};
    float rotation=0.f;
    std::array<float,4> uvMat{1.f,0.f,0.f,1.f};
};
struct Material {
    std::string name;
    TexSlot color, normal, emissive, mr, ao;
    float strength=1.f, cutoff=-1.f;
    float metallic=0.f, roughness=.5f, aoStrength=1.f;
    bool blend=false, unlit=false, display=false, doubleSided=false;
    std::array<float,4> factor{1,1,1,1};
    std::array<float,4> factorSrgb{1,1,1,1};
    std::array<float,3> emissiveFactor{0,0,0};
    std::array<float,3> emissiveSrgb{0,0,0};
};
struct Bounds {
    Vec3 low{1e30f,1e30f,1e30f}, high{-1e30f,-1e30f,-1e30f};
    Vec3 center() const;
    float radius() const;
    void add(Vec3 p);
};
struct Part { std::string name; Bounds bounds; };
struct Node {
    int parent=-1;
    int part=-1;
    Vec3 translation{0.f,0.f,0.f};
    Vec4 rotation{0.f,0.f,0.f,1.f};
    Vec3 scale{1.f,1.f,1.f};
    Mat4 localMatrix{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    bool hasMatrix=false;
    Mat4 restWorld{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
};
struct Skin {
    std::vector<int> joints;
    std::vector<Mat4> inverseBind;
};
struct MorphTarget {
    std::vector<Vec3> posDelta;
    std::vector<Vec3> normDelta; // empty if target has no NORMAL delta
};
struct MorphGroup {
    int node=-1;
    uint32_t vertexStart=0, vertexCount=0;
    std::vector<float> defaultWeights;
    std::vector<std::string> targetNames;
    std::vector<MorphTarget> targets;
};
struct CameraInfo {
    std::string name;
    bool orthographic=false;
    float fovDeg=0.f;
};
struct AnimChannel {
    enum Path : uint8_t { Translation, Rotation, Scale, Weights };
    enum Interp : uint8_t { Linear, Step, CubicSpline };
    int node=-1;
    Path path=Translation;
    Interp interp=Linear;
    int weightCount=0;
    std::vector<float> times;
    std::vector<float> values;
};
struct Animation {
    std::string name;
    float duration=0.f;
    bool hasTrs=false, hasSkin=false, hasMorph=false;
    std::vector<AnimChannel> channels;
};
struct Batch {
    int part=0, material=0, first=0, count=0;
    bool uv=false;
    int node=-1, skin=-1;
    uint32_t vertexStart=0, vertexCount=0;
};
struct Scene {
    Bounds bounds;
    std::vector<Part> parts;
    std::vector<Batch> batches;
    std::vector<Vertex> vertices;
    std::vector<SkinVertex> skinVertices;
    std::vector<uint32_t> indices;
    std::vector<Material> materials;
    std::vector<Image> images;
    std::vector<Node> nodes;
    std::vector<Skin> skins;
    std::vector<MorphGroup> morphGroups;
    std::vector<Animation> animations;
    std::vector<std::string> sceneNames;
    int activeScene=0;
    std::vector<std::string> morphNames;
    std::vector<CameraInfo> cameras;
    std::string generator;
    bool hasSkinning() const { return !skins.empty(); }
    bool hasMorphs() const { return !morphGroups.empty(); }
    bool hasAnimation() const { return !animations.empty(); }
    bool dynamic() const { return !nodes.empty(); }
};
struct Pose {
    std::vector<Mat4> world;
    std::vector<std::array<float,9>> normalMat;
    std::vector<float> worldDet;
    std::vector<std::vector<float>> skinRows;
    std::vector<std::vector<float>> morphWeights;
    // Reusable scratch to keep per-frame evaluation allocation-free.
    std::vector<Vec3> scratchT, scratchS, scratchTB, scratchSB;
    std::vector<Vec4> scratchR, scratchRB;
    std::vector<uint8_t> scratchOverride, scratchOverrideB;
    std::vector<std::vector<float>> scratchMorphB;
};
std::shared_ptr<const Scene> load(const std::string& path,bool bypassCache=false,int sceneIndex=-1);
void evaluatePose(const Scene& scene,int animationIndex,float timeSeconds,Pose& out);
void evaluateBlendedPose(const Scene& scene,int animA,float timeA,int animB,float timeB,float alpha,Pose& out);
}
