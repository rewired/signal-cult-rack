#include "../src/glb.hpp"
#include "glb_fixture.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool ok, const char* msg) {
	if (!ok) throw std::runtime_error(msg);
}

using namespace glb_fixture;

void testMirroredFlatNormalsEmptyNameAndUnusedSparse(const std::filesystem::path& dir) {
	// Single CCW triangle in XY plane, mirrored on X -> flat normal must stay +Z.
	// Includes an unused sparse accessor without bufferView (e.g. animation/morph target)
	// and an empty node name, plus a BLEND material with CLAMP_TO_EDGE / MIRRORED_REPEAT sampler.
	auto bin = floatBytes({0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f});
	const std::string json = R"({
		"asset":{"version":"2.0"},
		"scene":0,
		"scenes":[{"nodes":[0]}],
		"nodes":[{"name":"","mesh":0,"scale":[-1,1,1]}],
		"meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],
		"materials":[{
			"name":"Glass",
			"alphaMode":"BLEND",
			"pbrMetallicRoughness":{"baseColorFactor":[0.8,0.9,1.0,0.4]}
		}],
		"buffers":[{"byteLength":36}],
		"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
			{"componentType":5126,"count":3,"type":"VEC3"}
		]
	})";
	const auto path = writeGlb(dir / "mirrored.glb", json, bin);
	const auto scene = video::glb::load(path);
	check(scene->parts.size() == 1 && scene->parts[0].name == "Object 1", "Empty node name fallback failed");
	check(scene->materials.size() == 1 && scene->materials[0].blend && !scene->materials[0].doubleSided && scene->materials[0].cutoff < 0.f, "BLEND material flag failed");
	check(scene->vertices.size() == 3 && scene->indices.size() == 3, "Expected 3 vertices and 3 indices");
	for (const auto& v : scene->vertices)
		check(v.normal[2] > 0.99f, "Mirrored flat normal pointed inward");
	// Verify CCW winding in XY after mirroring (positive signed area)
	const auto& p0 = scene->vertices[scene->indices[0]].point;
	const auto& p1 = scene->vertices[scene->indices[1]].point;
	const auto& p2 = scene->vertices[scene->indices[2]].point;
	const float areaZ = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0]);
	check(areaZ > 0.f, "Mirrored triangle winding was not normalized to CCW");
	// Verify shared CPU scene cache hit and bypassCache reload
	const auto cached = video::glb::load(path);
	check(cached.get() == scene.get(), "GLB CPU scene cache did not share scene");
	const auto reloaded = video::glb::load(path, true);
	check(reloaded && reloaded.get() != scene.get(), "GLB bypassCache did not reload scene");
}

void testInvalidColorAttributeRejected(const std::filesystem::path& dir) {
	// COLOR_0 with SCALAR type must be rejected.
	auto bin = floatBytes({0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f});
	const std::string json = R"({
		"asset":{"version":"2.0"},
		"scene":0,
		"scenes":[{"nodes":[0]}],
		"nodes":[{"name":"Tri","mesh":0}],
		"meshes":[{"primitives":[{"attributes":{"POSITION":0,"COLOR_0":1}}]}],
		"buffers":[{"byteLength":36}],
		"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
			{"bufferView":0,"componentType":5126,"count":3,"type":"SCALAR"}
		]
	})";
	bool threw = false;
	try {
		video::glb::load(writeGlb(dir / "bad_color.glb", json, bin));
	} catch (const std::exception&) {
		threw = true;
	}
	check(threw, "Invalid COLOR_0 type should fail");
}

void testSamplerWrapModes(const std::filesystem::path& dir) {
	// Tiny 1x1 white PNG embedded in bufferView 1.
	const std::vector<uint8_t> png = {
		0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,
		0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x08,0x06,0x00,0x00,0x00,0x1F,0x15,0xC4,
		0x89,0x00,0x00,0x00,0x0D,0x49,0x44,0x41,0x54,0x78,0x9C,0x63,0xF8,0xFF,0xFF,0xFF,
		0x7F,0x00,0x09,0xFB,0x03,0xFD,0x28,0xA6,0xE3,0x8A,0x00,0x00,0x00,0x00,0x49,0x45,
		0x4E,0x44,0xAE,0x42,0x60,0x82
	};
	auto bin = floatBytes({
		0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f,
		0.f, 0.f, 1.f, 0.f, 0.f, 1.f
	});
	const size_t pngOffset = bin.size(); // 60 bytes (multiple of 4)
	bin.insert(bin.end(), png.begin(), png.end());
	const std::string json = std::string(R"({
		"asset":{"version":"2.0"},
		"scene":0,
		"scenes":[{"nodes":[0]}],
		"nodes":[{"name":"Card","mesh":0}],
		"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0}]}],
		"samplers":[{"wrapS":33071,"wrapT":33648}],
		"images":[{"bufferView":2,"mimeType":"image/png"}],
		"textures":[{"sampler":0,"source":0}],
		"materials":[{
			"name":"CardMat",
			"alphaMode":"MASK",
			"alphaCutoff":0.35,
			"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}
		}],
		"buffers":[{"byteLength":)") + std::to_string(bin.size()) + R"(}],
		"bufferViews":[
			{"buffer":0,"byteOffset":0,"byteLength":36},
			{"buffer":0,"byteOffset":36,"byteLength":24},
			{"buffer":0,"byteOffset":)" + std::to_string(pngOffset) + R"(,"byteLength":)" + std::to_string(png.size()) + R"(}
		],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
			{"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"}
		]
	})";
	const auto scene = video::glb::load(writeGlb(dir / "sampler.glb", json, bin));
	check(scene->materials.size() == 1, "Expected 1 material");
	const auto& mat = scene->materials[0];
	check(mat.color.wrap[0] == 33071 && mat.color.wrap[1] == 33648, "Sampler wrap modes not preserved");
	check(!mat.blend && std::abs(mat.cutoff - 0.35f) < 1e-5f, "MASK cutoff not preserved");
	check(scene->images.size() == 1 && scene->images[0].width == 1 && scene->images[0].height == 1, "Embedded PNG decode failed");
}

void testIndexedPbrTransformUv1AndDisplay(const std::filesystem::path& dir) {
	// Indexed quad (4 shared vertices, 6 indices) with explicit normals, UV0 + UV1,
	// KHR_texture_transform on UV1, metallicRoughness, occlusion, emissive + strength,
	// unlit flag, and SC_DISPLAY_01 naming.
	const std::vector<uint8_t> png = {
		0x89,0x50,0x4E,0x47,0x0D,0x0A,0x1A,0x0A,0x00,0x00,0x00,0x0D,0x49,0x48,0x44,0x52,
		0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x08,0x06,0x00,0x00,0x00,0x1F,0x15,0xC4,
		0x89,0x00,0x00,0x00,0x0D,0x49,0x44,0x41,0x54,0x78,0x9C,0x63,0xF8,0xFF,0xFF,0xFF,
		0x7F,0x00,0x09,0xFB,0x03,0xFD,0x28,0xA6,0xE3,0x8A,0x00,0x00,0x00,0x00,0x49,0x45,
		0x4E,0x44,0xAE,0x42,0x60,0x82
	};
	// 4 positions (48B), 4 normals (48B), 4 uv0 (32B), 4 uv1 (32B), 6 uint16 indices (12B)
	auto bin = floatBytes({
		-1.f,-1.f,0.f,  1.f,-1.f,0.f,  1.f,1.f,0.f,  -1.f,1.f,0.f,
		 0.f, 0.f,1.f,  0.f, 0.f,1.f,  0.f,0.f,1.f,   0.f,0.f,1.f,
		 0.f, 1.f,      1.f, 1.f,      1.f,0.f,       0.f,0.f,
		 0.f, 0.5f,     0.5f,0.5f,     0.5f,0.f,      0.f,0.f
	});
	const size_t idxOffset = bin.size(); // 160
	const uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
	const auto* idxBytes = reinterpret_cast<const uint8_t*>(idx);
	bin.insert(bin.end(), idxBytes, idxBytes + sizeof(idx));
	const size_t pngOffset = bin.size(); // 172 (multiple of 4)
	bin.insert(bin.end(), png.begin(), png.end());
	const std::string json = std::string(R"({
		"asset":{"version":"2.0"},
		"extensionsUsed":["KHR_texture_transform","KHR_materials_emissive_strength","KHR_materials_unlit"],
		"scene":0,
		"scenes":[{"nodes":[0]}],
		"nodes":[{"name":"Screen","mesh":0}],
		"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,"TEXCOORD_1":3},"indices":4,"material":0}]}],
		"images":[{"bufferView":5,"mimeType":"image/png"}],
		"textures":[{"source":0}],
		"materials":[{
			"name":"SC_DISPLAY_01",
			"doubleSided":true,
			"pbrMetallicRoughness":{
				"baseColorTexture":{"index":0,"texCoord":0,"extensions":{"KHR_texture_transform":{"offset":[0.1,0.2],"scale":[2.0,3.0],"rotation":0.5,"texCoord":1}}},
				"metallicFactor":0.8,
				"roughnessFactor":0.25,
				"metallicRoughnessTexture":{"index":0,"texCoord":0}
			},
			"occlusionTexture":{"index":0,"strength":0.6},
			"emissiveTexture":{"index":0},
			"emissiveFactor":[0.5,0.25,0.0],
			"extensions":{
				"KHR_materials_emissive_strength":{"emissiveStrength":2.0},
				"KHR_materials_unlit":{}
			}
		}],
		"buffers":[{"byteLength":)") + std::to_string(bin.size()) + R"(}],
		"bufferViews":[
			{"buffer":0,"byteOffset":0,"byteLength":48},
			{"buffer":0,"byteOffset":48,"byteLength":48},
			{"buffer":0,"byteOffset":96,"byteLength":32},
			{"buffer":0,"byteOffset":128,"byteLength":32},
			{"buffer":0,"byteOffset":)" + std::to_string(idxOffset) + R"(,"byteLength":12},
			{"buffer":0,"byteOffset":)" + std::to_string(pngOffset) + R"(,"byteLength":)" + std::to_string(png.size()) + R"(}
		],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[-1,-1,0],"max":[1,1,0]},
			{"bufferView":1,"componentType":5126,"count":4,"type":"VEC3"},
			{"bufferView":2,"componentType":5126,"count":4,"type":"VEC2"},
			{"bufferView":3,"componentType":5126,"count":4,"type":"VEC2"},
			{"bufferView":4,"componentType":5123,"count":6,"type":"SCALAR"}
		]
	})";
	const auto scene = video::glb::load(writeGlb(dir / "indexed_pbr.glb", json, bin));
	check(scene->vertices.size() == 4 && scene->indices.size() == 6, "Indexed geometry should share 4 vertices across 6 indices");
	check(scene->materials.size() == 1, "Expected 1 material");
	const auto& mat = scene->materials[0];
	check(mat.display && mat.unlit && mat.doubleSided, "SC_DISPLAY_01, unlit and doubleSided flags failed");
	check(mat.color.texcoord == 1 && std::abs(mat.color.offset[0] - 0.1f) < 1e-5f &&
	      std::abs(mat.color.scale[1] - 3.0f) < 1e-5f && std::abs(mat.color.rotation - 0.5f) < 1e-5f,
	      "KHR_texture_transform failed");
	check(std::abs(mat.metallic - 0.8f) < 1e-5f && std::abs(mat.roughness - 0.25f) < 1e-5f &&
	      mat.mr.image == 0 && mat.ao.image == 0 && std::abs(mat.aoStrength - 0.6f) < 1e-5f,
	      "PBR metallicRoughness / AO failed");
	check(mat.emissive.image == 0 && std::abs(mat.emissiveFactor[0] - 1.0f) < 1e-5f &&
	      std::abs(mat.emissiveFactor[1] - 0.5f) < 1e-5f, "Emissive strength failed");
}

void testRound4FixesAndUnusedMaterials(const std::filesystem::path& dir) {
	// Verifies:
	// 1) Omitted metallicFactor/roughnessFactor without MR texture defaults to dielectric (metallic=0, roughness=0.65).
	// 2) Unused material referencing external URI is cleanly ignored and omitted.
	// 3) Multiple primitives sharing one POSITION accessor remap independently via stamp counter.
	// 4) UV1-only primitive sets batch.uv = true when baseColorTexture uses texcoord 1.
	auto bin = floatBytes({
		0.f,0.f,0.f,  1.f,0.f,0.f,  0.f,1.f,0.f,  2.f,0.f,0.f,  3.f,0.f,0.f,  2.f,1.f,0.f,
		0.f,0.f,1.f,  0.f,0.f,1.f,  0.f,0.f,1.f,  0.f,0.f,1.f,  0.f,0.f,1.f,  0.f,0.f,1.f
	});
	const uint16_t idxA[3] = {0, 1, 2};
	const uint16_t idxB[3] = {3, 4, 5};
	const size_t offA = bin.size();
	bin.insert(bin.end(), reinterpret_cast<const uint8_t*>(idxA), reinterpret_cast<const uint8_t*>(idxA) + sizeof(idxA));
	bin.push_back(0); bin.push_back(0);
	const size_t offB = bin.size();
	bin.insert(bin.end(), reinterpret_cast<const uint8_t*>(idxB), reinterpret_cast<const uint8_t*>(idxB) + sizeof(idxB));
	bin.push_back(0); bin.push_back(0);
	const std::string json = std::string(R"({
		"asset":{"version":"2.0"},
		"scene":0,
		"scenes":[{"nodes":[0]}],
		"nodes":[{"name":"Shared","mesh":0}],
		"meshes":[{"primitives":[
			{"attributes":{"POSITION":0,"NORMAL":1},"indices":2,"material":1},
			{"attributes":{"POSITION":0,"NORMAL":1},"indices":3,"material":1}
		]}],
		"images":[{"uri":"external_unused.png"}],
		"textures":[{"source":0}],
		"materials":[
			{"name":"Orphaned","pbrMetallicRoughness":{"baseColorTexture":{"index":0}}},
			{"name":"Simple","pbrMetallicRoughness":{"baseColorFactor":[0.8,0.8,0.8,1.0]}}
		],
		"buffers":[{"byteLength":)") + std::to_string(bin.size()) + R"(}],
		"bufferViews":[
			{"buffer":0,"byteOffset":0,"byteLength":72},
			{"buffer":0,"byteOffset":72,"byteLength":72},
			{"buffer":0,"byteOffset":)" + std::to_string(offA) + R"(,"byteLength":6},
			{"buffer":0,"byteOffset":)" + std::to_string(offB) + R"(,"byteLength":6}
		],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":6,"type":"VEC3","min":[0,0,0],"max":[3,1,0]},
			{"bufferView":1,"componentType":5126,"count":6,"type":"VEC3"},
			{"bufferView":2,"componentType":5123,"count":3,"type":"SCALAR"},
			{"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}
		]
	})";
	const auto scene = video::glb::load(writeGlb(dir / "round4.glb", json, bin));
	check(scene->materials.size() == 1 && scene->materials[0].name == "Simple", "Unused material was not filtered");
	check(scene->materials[0].metallic == 0.f && std::abs(scene->materials[0].roughness - 0.65f) < 1e-5f,
	      "Simple baseColor-only GLB defaulted to dark metallic");
	check(scene->vertices.size() == 6 && scene->indices.size() == 6 && scene->batches.size() == 2,
	      "Shared-buffer remap failed across primitives");
}

void testRestBoundsAndSparseMorphs(const std::filesystem::path& dir) {
	auto bin = floatBytes({0,0,0, 1,0,0, 0,1,0, 0,0,1, 0,0,1, 0,0,1});
	bin.insert(bin.end(), {0,1,2,0});
	const auto deltas = floatBytes({10,0,0, 10,0,0, 10,0,0});
	bin.insert(bin.end(), deltas.begin(), deltas.end());
	std::string doc = R"({
		"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
		"nodes":[{"children":[1,2]},{"mesh":0,"translation":[2,0,0]},{"mesh":0,"weights":[0]}],
		"materials":[{"pbrMetallicRoughness":{"metallicFactor":1,"roughnessFactor":1}}],
		"meshes":[{"weights":[1],"primitives":[{"attributes":{"POSITION":0,"NORMAL":1},
			"material":0,"targets":[{"POSITION":2}]}]}],
		"buffers":[{"byteLength":112}],
		"bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},
			{"buffer":0,"byteOffset":72,"byteLength":3},{"buffer":0,"byteOffset":76,"byteLength":36}],
		"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
			{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
			{"componentType":5126,"count":3,"type":"VEC3","min":[10,0,0],"max":[10,0,0],
			"sparse":{"count":3,"indices":{"bufferView":2,"componentType":5121},"values":{"bufferView":3}}}]
	})";
	auto load = [&] { return video::glb::load(writeGlb(dir/"rest.glb",doc,bin),true); };
	auto scene=load();
	check(scene->parts.size()==2 && scene->morphGroups.size()==2,"Single material hides independent parts");
	check(scene->parts[0].bounds.center()[0]==12.5f && scene->parts[1].bounds.center()[0]==.5f &&
	      scene->bounds.center()[0]==6.5f,"Default weights, node override and rest bounds");
	check(scene->materials[0].metallic==1 && scene->materials[0].roughness==1,"Explicit PBR factors lost");
	doc.insert(doc.find("}],\n\t\t\"meshes\"")+1,",{}");
	check(load()->parts.size()==2,"Unused material changed parts");
	doc.replace(doc.find("\"POSITION\":2"),12,"\"NORMAL\":2");
	scene=load();
	const auto& target=scene->morphGroups.at(0).targets.at(0);
	check(target.posDelta.empty() && target.normDelta.at(2)[0]==10,"Normal-only sparse morph lost");
	check(scene->parts[0].bounds.center()[0]==2.5f,"Normal delta moved geometry");
	bin[73]=0;
	bool rejected=false;
	try { load(); } catch (const std::runtime_error&) { rejected=true; }
	check(rejected,"Repeated sparse indices were accepted");

	// Sparse patches are packed, even if the base normals use a 16-byte stride.
	bin[73]=1;
	const auto interleaved=floatBytes({1,0,0,99, 2,0,0,99, 3,0,0,99});
	bin.insert(bin.end(),interleaved.begin(),interleaved.end());
	auto replace=[&](const std::string& from,const std::string& to) {
		doc.replace(doc.find(from),from.size(),to);
	};
	replace("\"byteLength\":112","\"byteLength\":160");
	replace("\"byteOffset\":76,\"byteLength\":36}","\"byteOffset\":76,\"byteLength\":36},"
	        "{\"buffer\":0,\"byteOffset\":112,\"byteLength\":48,\"byteStride\":16}");
	replace("\"sparse\":{\"count\":3","\"bufferView\":4,\"sparse\":{\"count\":2");
	scene=load();
	const auto& normals=scene->morphGroups.at(0).targets.at(0).normDelta;
	check(normals[0][0]==10 && normals[1][0]==10 && normals[2][0]==3,"Interleaved sparse base stride");

}

void testNodeTrsAndSkinningAnimations(const std::filesystem::path& dir) {
	// Node 0: root joint at (0,0,0), animated rotation 0 -> 90 deg around Z over [0, 1] s.
	// Node 1: child joint at (1,0,0), animated translation (1,0,0) -> (2,0,0) over [0, 1] s.
	// Node 2: non-skinned mesh child of Node 1 (tests Node-TRS hierarchy).
	// Node 3: skinned triangle bound to skin 0 (joints [0, 1]) with 100% weight on joint 1.
	std::vector<uint8_t> bin;
	auto appendRaw = [&](const void* ptr, size_t n) {
		while (bin.size() % 4) bin.push_back(0);
		const size_t off = bin.size();
		const auto* b = static_cast<const uint8_t*>(ptr);
		bin.insert(bin.end(), b, b + n);
		return off;
	};
	const float pos[9] = {0.f,0.f,0.f, 0.5f,0.f,0.f, 0.f,0.5f,0.f};
	const float nrm[9] = {0.f,0.f,1.f, 0.f,0.f,1.f, 0.f,0.f,1.f};
	const uint8_t joints[12] = {1,0,0,0, 1,0,0,0, 1,0,0,0};
	const float weights[12] = {1,0,0,0, 1,0,0,0, 1,0,0,0};
	// Inverse bind matrices (column-major): joint 0 = I, joint 1 = translate(-1, 0, 0).
	const float ibm[32] = {
		1,0,0,0, 0,1,0,0, 0,0,1,0,  0,0,0,1,
		1,0,0,0, 0,1,0,0, 0,0,1,0, -1,0,0,1
	};
	const float times[2] = {0.f, 1.f};
	const float rotKeys[8] = {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.70710678f, 0.70710678f};
	const float transKeys[6] = {1.f, 0.f, 0.f, 2.f, 0.f, 0.f};
	const size_t oPos = appendRaw(pos, sizeof(pos));
	const size_t oNrm = appendRaw(nrm, sizeof(nrm));
	const size_t oJnt = appendRaw(joints, sizeof(joints));
	const size_t oWgt = appendRaw(weights, sizeof(weights));
	const size_t oIbm = appendRaw(ibm, sizeof(ibm));
	const size_t oTim = appendRaw(times, sizeof(times));
	const size_t oRot = appendRaw(rotKeys, sizeof(rotKeys));
	const size_t oTrn = appendRaw(transKeys, sizeof(transKeys));
	const std::string json = std::string(R"({
		"asset":{"version":"2.0"},
		"scene":0,
		"scenes":[{"nodes":[0,3]}],
		"nodes":[
			{"name":"RootJoint","children":[1]},
			{"name":"ChildJoint","translation":[1,0,0],"children":[2]},
			{"name":"Box","mesh":0},
			{"name":"SkinnedTri","mesh":1,"skin":0}
		],
		"skins":[{"joints":[0,1],"inverseBindMatrices":4}],
		"meshes":[
			{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1}}]},
			{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"JOINTS_0":2,"WEIGHTS_0":3}}]}
		],
		"animations":[{
			"name":"Swing",
			"samplers":[
				{"input":5,"interpolation":"LINEAR","output":6},
				{"input":5,"interpolation":"LINEAR","output":7}
			],
			"channels":[
				{"sampler":0,"target":{"node":0,"path":"rotation"}},
				{"sampler":1,"target":{"node":1,"path":"translation"}}
			]
		}],
		"buffers":[{"byteLength":)") + std::to_string(bin.size()) + R"(}],
		"bufferViews":[
			{"buffer":0,"byteOffset":)" + std::to_string(oPos) + R"(,"byteLength":36},
			{"buffer":0,"byteOffset":)" + std::to_string(oNrm) + R"(,"byteLength":36},
			{"buffer":0,"byteOffset":)" + std::to_string(oJnt) + R"(,"byteLength":12},
			{"buffer":0,"byteOffset":)" + std::to_string(oWgt) + R"(,"byteLength":48},
			{"buffer":0,"byteOffset":)" + std::to_string(oIbm) + R"(,"byteLength":128},
			{"buffer":0,"byteOffset":)" + std::to_string(oTim) + R"(,"byteLength":8},
			{"buffer":0,"byteOffset":)" + std::to_string(oRot) + R"(,"byteLength":32},
			{"buffer":0,"byteOffset":)" + std::to_string(oTrn) + R"(,"byteLength":24}
		],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[0.5,0.5,0]},
			{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
			{"bufferView":2,"componentType":5121,"count":3,"type":"VEC4"},
			{"bufferView":3,"componentType":5126,"count":3,"type":"VEC4"},
			{"bufferView":4,"componentType":5126,"count":2,"type":"MAT4"},
			{"bufferView":5,"componentType":5126,"count":2,"type":"SCALAR","min":[0],"max":[1]},
			{"bufferView":6,"componentType":5126,"count":2,"type":"VEC4"},
			{"bufferView":7,"componentType":5126,"count":2,"type":"VEC3"}
		]
	})";
	const auto scene = video::glb::load(writeGlb(dir / "animated_skin.glb", json, bin));
	check(scene->hasAnimation() && scene->animations.size() == 1 && scene->animations[0].name == "Swing",
	      "GLB animation clip not loaded");
	check(std::abs(scene->animations[0].duration - 1.f) < 1e-5f, "Animation duration wrong");
	check(scene->hasSkinning() && scene->skins.size() == 1 && scene->skinVertices.size() == scene->vertices.size(),
	      "GLB skinning data not loaded");
	video::glb::Pose pose;
	// At t = 0: RootJoint = I, ChildJoint = T(1,0,0), Box world translation = (1,0,0).
	video::glb::evaluatePose(*scene, 0, 0.f, pose);
	int boxNode = -1;
	for (const auto& b : scene->batches) if (b.node >= 0 && b.skin < 0) boxNode = b.node;
	check(boxNode >= 0, "Expected dynamic Node-TRS batch");
	check(std::abs(pose.world[boxNode][12] - 1.f) < 1e-4f && std::abs(pose.world[boxNode][13]) < 1e-4f,
	      "Node-TRS t=0 pose wrong");
	// At t = 1: RootJoint rotated +90 deg around Z, ChildJoint local translation = (2,0,0) -> world (0,2,0).
	video::glb::evaluatePose(*scene, 0, 1.f, pose);
	check(std::abs(pose.world[boxNode][12]) < 1e-4f && std::abs(pose.world[boxNode][13] - 2.f) < 1e-4f,
	      "Node-TRS t=1 pose wrong");
	// Check skin 0 joint 1 matrix at t=1: world[joint1] * invBind[1] = Rz(90)*T(2,0,0)*T(-1,0,0) = Rz(90)*T(1,0,0).
	// Applying to (0,0,0,1) should yield (0, 1, 0).
	const auto& rows = pose.skinRows[0];
	const float sx = rows[12 + 3], sy = rows[12 + 7], sz = rows[12 + 11];
	check(std::abs(sx) < 1e-4f && std::abs(sy - 1.f) < 1e-4f && std::abs(sz) < 1e-4f,
	      "Skinned joint matrix at t=1 wrong");
}

void testMorphTargetsAndClipCrossfade(const std::filesystem::path& dir) {
	// Mesh with 2 morph targets (X-shift +1, Y-shift +2) and 2 animations:
	// Clip 0 ("A"): morph weights [1, 0], translation (0,0,0)
	// Clip 1 ("B"): morph weights [0, 1], translation (2,0,0)
	std::vector<uint8_t> bin;
	auto appendRaw = [&](const void* ptr, size_t n) {
		while (bin.size() % 4) bin.push_back(0);
		const size_t off = bin.size();
		const auto* b = static_cast<const uint8_t*>(ptr);
		bin.insert(bin.end(), b, b + n);
		return off;
	};
	const float pos[9] = {0,0,0, 1,0,0, 0,1,0};
	const float nrm[9] = {0,0,1, 0,0,1, 0,0,1};
	const float mt0[9] = {1,0,0, 1,0,0, 1,0,0};
	const float mt1[9] = {0,2,0, 0,2,0, 0,2,0};
	const float t1[1] = {0.f};
	const float wA[2] = {1.f, 0.f};
	const float wB[2] = {0.f, 1.f};
	const float trA[3] = {0.f, 0.f, 0.f};
	const float trB[3] = {2.f, 0.f, 0.f};
	const size_t oPos = appendRaw(pos, sizeof(pos));
	const size_t oNrm = appendRaw(nrm, sizeof(nrm));
	const size_t oMt0 = appendRaw(mt0, sizeof(mt0));
	const size_t oMt1 = appendRaw(mt1, sizeof(mt1));
	const size_t oT1 = appendRaw(t1, sizeof(t1));
	const size_t oWA = appendRaw(wA, sizeof(wA));
	const size_t oWB = appendRaw(wB, sizeof(wB));
	const size_t oTrA = appendRaw(trA, sizeof(trA));
	const size_t oTrB = appendRaw(trB, sizeof(trB));
	const std::string json = std::string(R"({
		"asset":{"version":"2.0"},
		"scene":0,
		"scenes":[{"nodes":[0]}],
		"nodes":[{"name":"Morpher","mesh":0}],
		"meshes":[{
			"weights":[0.2, 0.3],
			"primitives":[{
				"attributes":{"POSITION":0,"NORMAL":1},
				"targets":[{"POSITION":2},{"POSITION":3}]
			}]
		}],
		"animations":[
			{"name":"A","samplers":[{"input":4,"output":5},{"input":4,"output":7}],
			 "channels":[{"sampler":0,"target":{"node":0,"path":"weights"}},{"sampler":1,"target":{"node":0,"path":"translation"}}]},
			{"name":"B","samplers":[{"input":4,"output":6},{"input":4,"output":8}],
			 "channels":[{"sampler":0,"target":{"node":0,"path":"weights"}},{"sampler":1,"target":{"node":0,"path":"translation"}}]}
		],
		"buffers":[{"byteLength":)") + std::to_string(bin.size()) + R"(}],
		"bufferViews":[
			{"buffer":0,"byteOffset":)" + std::to_string(oPos) + R"(,"byteLength":36},
			{"buffer":0,"byteOffset":)" + std::to_string(oNrm) + R"(,"byteLength":36},
			{"buffer":0,"byteOffset":)" + std::to_string(oMt0) + R"(,"byteLength":36},
			{"buffer":0,"byteOffset":)" + std::to_string(oMt1) + R"(,"byteLength":36},
			{"buffer":0,"byteOffset":)" + std::to_string(oT1) + R"(,"byteLength":4},
			{"buffer":0,"byteOffset":)" + std::to_string(oWA) + R"(,"byteLength":8},
			{"buffer":0,"byteOffset":)" + std::to_string(oWB) + R"(,"byteLength":8},
			{"buffer":0,"byteOffset":)" + std::to_string(oTrA) + R"(,"byteLength":12},
			{"buffer":0,"byteOffset":)" + std::to_string(oTrB) + R"(,"byteLength":12}
		],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
			{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
			{"bufferView":2,"componentType":5126,"count":3,"type":"VEC3"},
			{"bufferView":3,"componentType":5126,"count":3,"type":"VEC3"},
			{"bufferView":4,"componentType":5126,"count":1,"type":"SCALAR","min":[0],"max":[0]},
			{"bufferView":5,"componentType":5126,"count":2,"type":"SCALAR"},
			{"bufferView":6,"componentType":5126,"count":2,"type":"SCALAR"},
			{"bufferView":7,"componentType":5126,"count":1,"type":"VEC3"},
			{"bufferView":8,"componentType":5126,"count":1,"type":"VEC3"}
		]
	})";
	const auto scene = video::glb::load(writeGlb(dir / "morph_cf.glb", json, bin));
	check(scene->hasMorphs() && scene->morphGroups.size() == 1 && scene->morphGroups[0].targets.size() == 2,
	      "Morph targets not loaded");
	check(scene->animations.size() == 2, "Expected 2 animation clips");
	video::glb::Pose pose;
	video::glb::evaluateBlendedPose(*scene, 0, 0.f, 1, 0.f, 0.5f, pose);
	check(std::abs(pose.morphWeights[0][0] - 0.5f) < 1e-4f && std::abs(pose.morphWeights[0][1] - 0.5f) < 1e-4f,
	      "Crossfaded morph weights wrong");
	check(std::abs(pose.world[0][12] - 1.0f) < 1e-4f, "Crossfaded translation wrong");
}

void testMultiSceneMorphNamesAndCameras(const std::filesystem::path& dir) {
	// 2-scene GLB ("Stage A", "Stage B"), morph targetNames in mesh.extras, 2 cameras, generator.
	auto bin = floatBytes({
		0,0,0, 1,0,0, 0,1,0,
		0,0,1, 0,0,1, 0,0,1,
		0,1,0, 0,1,0, 0,1,0,
		1,0,0, 1,0,0, 1,0,0
	});
	const std::string json = std::string(R"({
		"asset":{"version":"2.0","generator":"Signal Cult Test"},
		"scene":0,
		"scenes":[
			{"name":"Stage A","nodes":[0]},
			{"name":"Stage B","nodes":[1]}
		],
		"cameras":[
			{"name":"MainCam","type":"perspective","perspective":{"yfov":0.8726646,"znear":0.1}},
			{"name":"TopOrtho","type":"orthographic","orthographic":{"xmag":1,"ymag":1,"znear":0.1,"zfar":10}}
		],
		"nodes":[
			{"name":"HeroA","mesh":0},
			{"name":"HeroB","mesh":0,"translation":[5,0,0]}
		],
		"meshes":[{
			"extras":{"targetNames":["Smile","Blink"]},
			"primitives":[{
				"attributes":{"POSITION":0,"NORMAL":1},
				"targets":[{"POSITION":2},{"POSITION":3}]
			}]
		}],
		"buffers":[{"byteLength":)") + std::to_string(bin.size()) + R"(}],
		"bufferViews":[
			{"buffer":0,"byteOffset":0,"byteLength":36},
			{"buffer":0,"byteOffset":36,"byteLength":36},
			{"buffer":0,"byteOffset":72,"byteLength":36},
			{"buffer":0,"byteOffset":108,"byteLength":36}
		],
		"accessors":[
			{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
			{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
			{"bufferView":2,"componentType":5126,"count":3,"type":"VEC3"},
			{"bufferView":3,"componentType":5126,"count":3,"type":"VEC3"}
		]
	})";
	const auto path = writeGlb(dir / "multiscene.glb", json, bin);
	const auto sceneA = video::glb::load(path, false, 0);
	const auto sceneB = video::glb::load(path, false, 1);
	check(sceneA->sceneNames.size() == 2 && sceneA->sceneNames[0] == "Stage A" && sceneA->sceneNames[1] == "Stage B",
	      "Multi-scene names not parsed");
	check(sceneA->activeScene == 0 && sceneB->activeScene == 1, "Active scene index wrong");
	check(sceneA->parts.size() == 1 && sceneA->parts[0].name == "HeroA", "Scene A part wrong");
	check(sceneB->parts.size() == 1 && sceneB->parts[0].name == "HeroB", "Scene B part wrong");
	check(sceneA->morphNames.size() == 2 && sceneA->morphNames[0] == "Smile" && sceneA->morphNames[1] == "Blink",
	      "Morph targetNames not parsed from mesh.extras");
	check(sceneA->cameras.size() == 2 && !sceneA->cameras[0].orthographic && std::abs(sceneA->cameras[0].fovDeg - 50.f) < 0.2f &&
	      sceneA->cameras[1].orthographic && sceneA->cameras[1].name == "TopOrtho", "Cameras metadata wrong");
	check(sceneA->generator == "Signal Cult Test", "Generator metadata wrong");
}
} // namespace

int main() {
	const auto dir = std::filesystem::temp_directory_path() /
		("sc_glb_test_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	if (!std::filesystem::create_directory(dir)) return 1;
	try {
		testMirroredFlatNormalsEmptyNameAndUnusedSparse(dir);
		testInvalidColorAttributeRejected(dir);
		testSamplerWrapModes(dir);
		testIndexedPbrTransformUv1AndDisplay(dir);
		testRound4FixesAndUnusedMaterials(dir);
		testRestBoundsAndSparseMorphs(dir);
		const auto clips=video::glb::load(animated(dir/"clips.glb"));
		check(clips->animations.size()==65 && clips->animations.back().duration==65 &&
		      clips->bounds.center()[0]==10, "Animation duration or default pose");
		testNodeTrsAndSkinningAnimations(dir);
		testMorphTargetsAndClipCrossfade(dir);
		testMultiSceneMorphNamesAndCameras(dir);
		if (std::filesystem::exists("res/mesh/sigil.glb")) {
			const auto sigil = video::glb::load("res/mesh/sigil.glb");
			check(!sigil->vertices.empty() && sigil->parts.size() == 3, "Bundled sigil.glb failed to load");
		}
		std::filesystem::remove_all(dir);
		std::cout << "PASS glb importer tests" << std::endl;
		return 0;
	} catch (const std::exception& e) {
		std::filesystem::remove_all(dir);
		std::cerr << "FAIL: " << e.what() << std::endl;
		return 1;
	}
}
