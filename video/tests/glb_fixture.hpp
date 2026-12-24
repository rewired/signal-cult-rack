#pragma once
#include <cstdint>
#include <string>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <cstring>
#include <vector>

namespace glb_fixture {
inline std::string writeGlb(const std::filesystem::path& path, const std::string& jsonText, const std::vector<uint8_t>& bin) {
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
	if (!out) throw std::runtime_error("Failed to write test GLB");
	return path.u8string();
}

inline std::vector<uint8_t> floatBytes(const std::vector<float>& values) {
	std::vector<uint8_t> bytes(values.size() * sizeof(float));
	std::memcpy(bytes.data(), values.data(), bytes.size());
	return bytes;
}

inline std::string animated(const std::filesystem::path& path) {
	auto data=floatBytes({-1,-1,0, 1,-1,0, 0,1,0, 10,0,0, 10,0,0, 10,0,0,
	                      0,1, 0,65, 0,0,0, .4f,0,0});
	std::string doc=R"({
		"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
		"nodes":[{"mesh":0}],"meshes":[{"weights":[1],"primitives":[
			{"attributes":{"POSITION":0},"targets":[{"POSITION":1}]}]}],
		"buffers":[{"byteLength":112}],
		"bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},
			{"buffer":0,"byteOffset":72,"byteLength":16},{"buffer":0,"byteOffset":88,"byteLength":24}],
		"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[-1,-1,0],"max":[1,1,0]},
			{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3","min":[10,0,0],"max":[10,0,0]},
			{"bufferView":2,"componentType":5126,"count":2,"type":"SCALAR","min":[0],"max":[1]},
			{"bufferView":2,"byteOffset":8,"componentType":5126,"count":2,"type":"SCALAR","min":[0],"max":[65]},
			{"bufferView":3,"componentType":5126,"count":2,"type":"VEC3"}],
		"animations":[)";
	for (int i=0;i<65;++i) {
		if (i) doc+=',';
		doc+=R"({"samplers":[{"input":)"+std::to_string(i==64 ? 3 : 2)+
		     R"(,"output":4}],"channels":[{"sampler":0,"target":{"node":0,"path":"translation"}}]})";
	}
	return writeGlb(path,doc+"]}",data);
}
} // namespace glb_fixture
