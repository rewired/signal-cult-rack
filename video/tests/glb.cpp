#include "../src/glb.hpp"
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

std::string writeGlb(const std::filesystem::path& path, const std::string& jsonText, const std::vector<uint8_t>& bin) {
	std::string json = jsonText;
	while (json.size() % 4) json.push_back(' ');
	std::vector<uint8_t> data = bin;
	while (data.size() % 4) data.push_back(0);
	const uint32_t total = uint32_t(12 + 8 + json.size() + 8 + data.size());
	std::ofstream out(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
	u32(0x46546C67u);
	u32(2u);
	u32(total);
	u32(uint32_t(json.size()));
	u32(0x4E4F534Au);
	out.write(json.data(), json.size());
	u32(uint32_t(data.size()));
	u32(0x004E4942u);
	out.write(reinterpret_cast<const char*>(data.data()), data.size());
	out.close();
	check(bool(out), "Failed to write test GLB");
	return path.u8string();
}

std::vector<uint8_t> floatBytes(const std::vector<float>& values) {
	std::vector<uint8_t> bytes(values.size() * sizeof(float));
	std::memcpy(bytes.data(), values.data(), bytes.size());
	return bytes;
}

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
	const auto scene = video::glb::load(writeGlb(dir / "mirrored.glb", json, bin));
	check(scene->parts.size() == 1 && scene->parts[0].name == "Object 1", "Empty node name fallback failed");
	check(scene->materials.size() == 1 && scene->materials[0].blend && scene->materials[0].cutoff < 0.f, "BLEND material flag failed");
	check(scene->vertices.size() == 3, "Expected 3 vertices");
	for (const auto& v : scene->vertices)
		check(v.normal[2] > 0.99f, "Mirrored flat normal pointed inward");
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
	check(mat.colorWrap[0] == 33071 && mat.colorWrap[1] == 33648, "Sampler wrap modes not preserved");
	check(!mat.blend && std::abs(mat.cutoff - 0.35f) < 1e-5f, "MASK cutoff not preserved");
	check(scene->images.size() == 1 && scene->images[0].width == 1 && scene->images[0].height == 1, "Embedded PNG decode failed");
}
} // namespace

int main() {
	const auto dir = std::filesystem::temp_directory_path() / "sc_glb_test";
	std::filesystem::create_directories(dir);
	try {
		testMirroredFlatNormalsEmptyNameAndUnusedSparse(dir);
		testInvalidColorAttributeRejected(dir);
		testSamplerWrapModes(dir);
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
