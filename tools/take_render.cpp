#include <rack.hpp>
#include "gpu.hpp"
#include "take_render.hpp"
#include "video_encoder.hpp"
#include <iostream>
#include <iomanip>
#include <stdexcept>

namespace {
using namespace video;
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;
double elapsed(Clock::time_point t) {
	return std::chrono::duration<double>(Clock::now()-t).count();
}

// This process owns a hidden GL context. No Rack engine or wall-clock animation.
struct Context {
	GLFWwindow* window = nullptr;
	Context() {
		if (!glfwInit()) throw std::runtime_error("GLFW initialization failed");
		glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
		window = glfwCreateWindow(32,32,"Take export",nullptr,nullptr);
		if (!window) throw std::runtime_error("Cannot create OpenGL context");
		glfwMakeContextCurrent(window);
		if (glewInit()!=GLEW_OK) throw std::runtime_error("GLEW initialization failed");
		glDisable(GL_DITHER);
		std::cout << "GPU " << glGetString(GL_RENDERER) << std::endl;
	}
	~Context() {
		glfwDestroyWindow(window);
		glfwTerminate();
	}
};

void render(const take::Take& data, Size canvas, const fs::path& output, bool verify) {
	VideoProgram shader;
	std::array<RenderTarget,4> targets;
	auto& packed = targets[3];
	const Size layout{canvas.width/4,canvas.height*3};
	std::vector<uint16_t> pixels(size_t(canvas.width)*canvas.height*(verify?4:3));
	std::ifstream reference;
	VideoEncoder encoder;
	std::string error;
	if (verify) {
		reference.open(output,std::ios::binary);
		if (!reference) throw std::runtime_error("Missing reference frames");
	}
	else {
		if (!packed.resize(layout,GL_RGBA16)) throw std::runtime_error("Cannot allocate output planes");
		RecordingFormat format;
		format.size=canvas;
		format.bits=10;
		format.rate={take::fps};
		format.codec=RecordingCodec::HevcNvenc;
		format.gpuPlanes=true;
		format.sampleRate=take::rate;
		if (!encoder.open(output.u8string(),format,error)) throw std::runtime_error(error);
		std::vector<float> audio;
		audio.reserve(2*take::samples);
		for (const auto& pair:data.audio.data) {
			audio.push_back(pair.left/5.f);
			audio.push_back(pair.right/5.f);
		}
		if (!encoder.writeAudio(audio.data(),take::samples,error)) throw std::runtime_error(error);
	}
	constexpr int count=take::samples/take::stride;
	double drawSeconds=0, sendSeconds=0;
	for (int n=0;n<count;++n) {
		auto begin=Clock::now();
		if (!take::draw(data,shader,targets,canvas,n)) throw std::runtime_error("Frame render failed");
		if (verify) {
			glReadPixels(0,0,canvas.width,canvas.height,GL_RGBA,GL_HALF_FLOAT,pixels.data());
			std::vector<uint16_t> expected(pixels.size());
			if (!reference.read(reinterpret_cast<char*>(expected.data()),expected.size()*2) || pixels!=expected)
				throw std::runtime_error("Reference mismatch at frame "+std::to_string(n));
		}
		else {
			glBindFramebuffer(GL_FRAMEBUFFER,packed.fbo);
			glViewport(0,0,layout.width,layout.height);
			shader.draw(Pass::NvencPlanes,canvas,targets[n%2].texture);
			glReadPixels(0,0,layout.width,layout.height,GL_RGBA,GL_UNSIGNED_SHORT,pixels.data());
		}
		if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("GL error at frame "+std::to_string(n));
		drawSeconds+=elapsed(begin);
		begin=Clock::now();
		if (!verify && !encoder.writePlanes(pixels,error)) throw std::runtime_error(error);
		sendSeconds+=elapsed(begin);
		if ((n+1)%60==0) std::cout << n+1 << "/" << count << std::endl;
	}
	if (verify) {
		if (reference.peek()!=EOF) throw std::runtime_error("Unexpected extra frames");
		std::cout << "All raw frames match the Rack capture." << std::endl;
		return;
	}
	auto begin=Clock::now();
	if (!encoder.finish(error)) throw std::runtime_error(error);
	std::cout << "draw_pack_read_s=" << drawSeconds << " pipe_s=" << sendSeconds
		<< " finish_s=" << elapsed(begin) << std::endl;
}
}

int wmain(int argc, wchar_t** argv) try {
	const auto start=Clock::now();
	std::cout << std::fixed << std::setprecision(4);
	if (argc!=4) throw std::runtime_error("Usage: take_render INPUT.sctake 1080p|4k|verify OUTPUT.mp4|REFERENCE.rgba16f");
	const std::wstring mode=argv[2];
	const bool verify=mode==L"verify";
	if (mode!=L"1080p" && mode!=L"4k" && !verify) throw std::runtime_error("Invalid render mode");
	video::take::Take data;
	if (!video::take::transfer(argv[1],data,false)) throw std::runtime_error("Invalid or damaged V1 take");
	const video::Size canvas=verify?video::take::size:mode==L"4k"?video::Size{3840,2160}:video::Size{1920,1080};
	Context gl;
	const auto ready=Clock::now();
	render(data,canvas,fs::absolute(argv[3]),verify);
	const double total=elapsed(start);
	std::cout << canvas.width << "x" << canvas.height << " init_s=" << total-elapsed(ready)
		<< " total_s=" << total << " fps=" << (video::take::samples/video::take::stride)/total << std::endl;
	return 0;
}
catch (const std::exception& e) {
	std::cerr << e.what() << std::endl;
	return 1;
}
