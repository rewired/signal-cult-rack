#pragma once
#include "take.hpp"
#include <filesystem>
#include <fstream>

namespace video {
namespace take {
namespace fs = std::filesystem;
static_assert(sizeof(Source)==20 && sizeof(Echo)==20 && sizeof(Stereo)==8);
constexpr Size size{320,180};

// V1 is a fixed graph, little-endian float32/int32, planar tracks, 48 kHz / 24 fps.
inline bool transfer(const fs::path& path, Take& t, bool save) {
	constexpr char magic[] = "SCTAKE01-Pattern-Feedback-48000-24-10";
	std::fstream file(path, std::ios::binary | (save ? std::ios::out|std::ios::trunc : std::ios::in));
	if (!file) return false;
	char header[sizeof magic];
	if (save) file.write(magic, sizeof magic);
	else if (!file.read(header, sizeof header) || std::memcmp(header, magic, sizeof magic)) return false;
	uint64_t hash = 14695981039346656037ull;
	auto block = [&](auto& lane) {
		auto bytes = reinterpret_cast<char*>(lane.data.data());
		const size_t n = lane.data.size() * sizeof(lane.data[0]);
		if (save) file.write(bytes,n);
		else file.read(bytes,n);
		for (size_t j=0; j<n; ++j) hash = (hash ^ uint8_t(bytes[j])) * 1099511628211ull;
	};
	block(t.pattern);
	block(t.feedback);
	block(t.audio);
	if (save) {
		file.write(reinterpret_cast<char*>(&hash),sizeof hash);
		file.close();
		return bool(file);
	}
	uint64_t expected = 0;
	return file.read(reinterpret_cast<char*>(&expected),sizeof expected) && expected==hash && file.peek()==EOF;
}

// Both Take Lab and the offline renderer advance this graph exactly once per frame.
// Targets 0/1 alternate as feedback history and target 2 holds the current source.
inline bool draw(const Take& data, VideoProgram& shader, std::array<RenderTarget,4>& targets,
		Size canvas, int frame) {
	const int i=frame*take::stride;
	const auto& p=data.pattern.data[i];
	const auto& f=data.feedback.data[i];
	if(!shader.initialize()) return false;
	auto bind=[canvas](RenderTarget& target) {
		if(!target.resize(canvas)) return false;
		glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
		glViewport(0,0,canvas.width,canvas.height);
		return true;
	};
	if(!bind(targets[2])) return false;
	shader.draw(Pass::Pattern,canvas,{},{},int(std::round(p.shape)),p.frequency,p.phase,p.hue);
	const bool previous=frame && data.feedback.data[i-take::stride].reset==f.reset;
	if(!bind(targets[frame%2])) return false;
	const float dt=previous?60.f/take::fps:1.f;
	shader.draw(Pass::Feedback,canvas,targets[2].texture,previous?targets[1-frame%2].texture:Texture{},
		f.mode,previous?std::pow(f.mix,dt):0.f,f.rotate*.017453293f*dt,std::pow(f.zoom,dt),0.f,Texture{});
	return true;
}
} // namespace take
} // namespace video
