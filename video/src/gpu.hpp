#pragma once

#include "cache_budget.hpp"
#include "resolution.hpp"
#include "gpu_transfer.hpp"
#include <tuple>
#include <cstring>

namespace video {

struct Texture {
	GLuint id = 0;
	Size size;
};

struct RenderTarget {
	Texture texture;
	GLuint fbo = 0;
	GLint internalFormat = 0;
	uint64_t bytes=0;
	uint64_t* charged=nullptr;
	bool shared=false;

	~RenderTarget() { release(); }
	RenderTarget() = default;
	RenderTarget(const RenderTarget&) = delete;
	RenderTarget& operator=(const RenderTarget&) = delete;

	void release() {
		if (glfwGetCurrentContext()) {
			if (fbo)
				glDeleteFramebuffers(1, &fbo);
			if (texture.id)
				glDeleteTextures(1, &texture.id);
		}
		if(charged)*charged-=bytes;
		charged=nullptr;
		stats.bytes-=bytes; bytes=0;
		fbo = 0;
		internalFormat = 0;
		texture = {};
	}

	static bool supportsGraySampling() {
		return GLEW_VERSION_3_3 || (GLEW_ARB_texture_swizzle && (GLEW_VERSION_3_0 || GLEW_ARB_texture_rg));
	}

	void sampleAsOpaqueGray() const {
		const GLint channels[]={GL_RED,GL_RED,GL_RED,GL_ONE};
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D,texture.id);
		glTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_SWIZZLE_RGBA,channels);
	}

	static unsigned bytesPerPixel(GLint format) {
		switch (format) {
			case GL_R8: return 1;
			case GL_R16: case GL_R16F: return 2;
			case GL_RGBA8: case GL_RG16: case GL_RG16F: case GL_R32F: return 4;
			case GL_RGBA32F: return 16;
			default: return 8;
		}
	}

	bool resize(Size size, GLint format = GL_RGBA16F) {
		if (texture.size == size && internalFormat == format)
			return true;
		// Reserve a distinct name before deleting the old texture. A nested
		// GL_TEXTURE_BIT restore may otherwise apply its swizzle to the new one.
		GLuint next = 0;
		GLint limit = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
		if (size.width > 0 && size.height > 0 && size.width <= limit && size.height <= limit)
			glGenTextures(1, &next);
		release();
		if (!next) return false;
		texture.id = next;
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture.id);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, format, size.width, size.height, 0, GL_RGBA, GL_UNSIGNED_SHORT, nullptr);
		glGenFramebuffers(1, &fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture.id, 0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			release();
			return false;
		}
		texture.size = size;
		internalFormat = format;
		bytes = uint64_t(size.width) * size.height * bytesPerPixel(format);
		charged=shared?nullptr:TargetAccounting::current;
		if(charged)*charged+=bytes;
		stats.bytes+=bytes; ++stats.allocations;
		return true;
	}
};

// Do not expose a path to resize the underlying target without a reservation.
class OptionalCacheTarget : private RenderTarget {
	CacheReservation reservation;

public:
	using RenderTarget::texture;
	using RenderTarget::fbo;

	~OptionalCacheTarget() { release(); }

	void release() {
		RenderTarget::release();
		reservation.release();
	}

	bool resize(Size size, GLint format) {
		if (texture.id && texture.size == size && internalFormat == format) return true;
		release();
		if (size.width < 1 || size.height < 1) return false;
		const uint64_t pixels = uint64_t(size.width) * size.height;
		const unsigned stride = bytesPerPixel(format);
		if (pixels > CacheReservation::limit / stride || !reservation.acquire(pixels * stride))
			return false;
		if (RenderTarget::resize(size, format)) return true;
		reservation.release();
		return false;
	}
};

// Nodes resolve all inputs before borrowing scratch space and never expose
// scratch as an output. Equal sizes can share a target, but the two sides
// of a ping-pong pass must be distinct. Only live nodes retain storage.
class ScratchTarget {
	using Key=std::tuple<GLFWwindow*,int,int,int,GLint>;
	Key current{};
	std::shared_ptr<RenderTarget> target;
public:
	void release(){target.reset();}

	RenderTarget* get(Size size, int side, GLint format=GL_RGBA16F){
		static thread_local std::map<Key,std::weak_ptr<RenderTarget>> pool;
		const Key key{glfwGetCurrentContext(),size.width,size.height,side,format};
		if(target && key==current)return target.get();
		target.reset();
		current=key;
		auto found=pool.find(key);
		if(found!=pool.end())target=found->second.lock();
		if(!target){
			for(auto it=pool.begin();it!=pool.end();){
				if(it->second.expired())it=pool.erase(it);
				else ++it;
			}
			auto fresh=std::make_shared<RenderTarget>();
			fresh->shared=true;
			if(!fresh->resize(size,format))return nullptr;
			// R16F scratch is reserved for opaque grayscale intermediates.
			// Configure once, before publishing the shared target.
			if (format==GL_R16F) fresh->sampleAsOpaqueGray();
			pool.emplace(key,fresh);
			target=std::move(fresh);
		}
		return target.get();
	}
};

// Rack and NanoVG share the context with the video passes.
struct ScopedGlState {
	GLint drawFramebuffer = 0;
	GLint readFramebuffer = 0;
	GLint program = 0;
	GLint activeTexture = 0;

	ScopedGlState() {
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
		glGetIntegerv(GL_CURRENT_PROGRAM, &program);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
		glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_ENABLE_BIT
			| GL_TEXTURE_BIT | GL_VIEWPORT_BIT | GL_SCISSOR_BIT);
		prepareVideoDraw();
	}

	static void prepareVideoDraw() {
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_STENCIL_TEST);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_CULL_FACE);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	}

	~ScopedGlState() {
		// A pending deletion completes when a nested draw changes programs.
		glUseProgram(program && glIsProgram(program) ? program : 0);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, readFramebuffer);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFramebuffer);
		glPopAttrib();
		glActiveTexture(activeTexture);
	}
};

enum class Pass { Pattern, Warp, Feedback, Preview, Palette, Blend, Key, Transform, ChannelSplit, ChannelJoin, ReadRow = 11, Grade, ReadRaster, BrokenFm, BrokenFmSeed, ScanPrefix, Coordinates, TransferFunction, FieldOscillator, OscillatorScan, OscillatorClock, ColorSynth, DistanceField, Noise, FmHistory, FmHistoryTap, FmPersistence, FmMix, InterferenceField, BlendPlus, MediaResize, ScatterResolve, Curves, ColorRamp, ColorCenter, NvencPlanes, BucketMix, BucketDamage, ScopeTrail, Pixelate, DistanceTransform, TimeStore, TimeRead, Filter, Composite, SdfBoolean, SdfBounds, Volume, Resolve3D, FastBlur };

struct BrokenFmDraw {
	std::array<float, 4> modulation{1.f, 0.f, 2.5f, 4.f}; // Luma gain, bias, edges, local contrast
	std::array<float, 4> phase{0.f, 1.f, 0.f, .1f}; // Carrier phase, gain, threshold, threshold softness
	std::array<float, 4> carrier{.75f, .5f, .035f, 1.f}; // Line softness, pulse width, RGB offset, wet mix
	std::array<float, 4> grade{0.f, 1.f, 1.f, 1.f}; // Black level, contrast, gamma, brightness
	std::array<float, 3> waveform{2.f, 0.f, 0.f}; // Noise detail, seed, wavetable
	std::array<float, 4> fm{0.f, 0.f, 1.f, 0.f}; // Scan atlas width, height, pixel step, deviation
	std::array<float, 3> audio{0.f, 0.f, 0.f}; // Texture width, height, demo time
	std::array<GLint, 4> modes{0, 0, 0, 0}; // Modulation source, render, carrier shape, color
	std::array<float, 4> instability{0.f, 0.f, 0.f, 0.f}; // Time, amount, phase jitter, broadband noise
	std::array<float, 4> drift{0.f, 0.f, 0.f, .22f}; // Frequency, horizontal, vertical, rate
	std::array<float, 4> jitter{0.f, 2.f, 7.f, 0.f}; // Line jitter, scale, speed, time jitter
	std::array<float, 3> cuts{0.f, 0.f, 0.f}; // Dropout, dropout angle, line tear
	std::array<float, 4> feedback{0.f, 0.f, 0.f, 0.f}; // Amount, phase, x and y history displacement
	std::array<GLint, 3> routing{1, 0, 0}; // Dropout stage, modulation injection, finite mode
	Texture history;
};

struct SignalDraw {
	Texture table,audioTable;
	std::array<Texture,4> fields{};
	std::array<GLint,53> source{};
	std::array<std::array<float,4>,53> parameters{},routing{};
	std::array<float, 4> controls{};
	std::array<Texture, 3> auxiliary{};
	std::array<float, 4> values{};
	std::array<float, 4> details{};
	std::array<GLint, 4> options{};
};

extern const char* const vertexSource;
extern const char* const fragmentSource;

namespace pointwise {
#ifdef SC_PERF_TEST
// Select only between independent graphs, before the first cached evaluation.
inline thread_local bool useReference = false;
#else
inline constexpr bool useReference = false;
#endif
}

// Only the shared multi-pass shader can be specialized by replacing mode.
// Leave the optional preview group and dedicated programs on their own paths.
inline bool specializePass(Pass pass) {
	switch (pass) {
		case Pass::Pattern:
		case Pass::Warp:
		case Pass::Feedback:
		case Pass::Palette:
		case Pass::Key:
		case Pass::Transform:
		case Pass::ChannelSplit:
		case Pass::ChannelJoin:
		case Pass::ReadRow:
		case Pass::ReadRaster:
		case Pass::ScanPrefix:
		case Pass::Coordinates:
		case Pass::TransferFunction:
		case Pass::FieldOscillator:
		case Pass::OscillatorScan:
		case Pass::OscillatorClock:
		case Pass::ColorSynth:
		case Pass::DistanceField:
		case Pass::Noise:
		case Pass::InterferenceField:
		case Pass::BlendPlus:
		case Pass::MediaResize:
		case Pass::ScatterResolve:
		case Pass::Curves:
		case Pass::ColorRamp:
		case Pass::ColorCenter:
		case Pass::BucketMix:
		case Pass::BucketDamage:
		case Pass::ScopeTrail:
		case Pass::Pixelate:
		case Pass::DistanceTransform:
		case Pass::TimeStore:
		case Pass::TimeRead:
		case Pass::Filter:
		case Pass::Composite:
		case Pass::SdfBoolean:
		case Pass::SdfBounds:
			return !pointwise::useReference;
		default: return false;
	}
}

inline thread_local bool specialize=false, pairedScan=false;
#ifdef SC_CHAIN_PROFILE
static const char* profileDrawPass(Pass pass, int pattern);
static void profileDrawBoundary(const char* stage);
static void profileCpuInterval(const char* stage, PerfClock::time_point start);
#endif
struct VideoProgram {
	mutable std::map<Pass, std::unique_ptr<VideoProgram>> variants;
	using ShapeKey = std::pair<int, std::array<GLint, 4>>;
	mutable std::map<ShapeKey, std::unique_ptr<VideoProgram>> distanceShapes;
	bool appleSoftware = false;
	bool central=false;
	std::shared_ptr<LinkedProgram> owner;
	GLint fieldUnits[4]{},fieldSource=-1,fieldEnabled=-1,fieldParams=-1,fieldWeights=-1,hasTable=-1,hasAudioTable=-1;
	GLuint id = 0;
	bool failed = false;
	GLint mode = -1;
	GLint shape = -1;
	GLint hasImage = -1;
	GLint hasSecondary = -1;
	GLint hasMask = -1;
	GLint hasFourth = -1;
	GLint size = -1;
	GLint controls = -1;
	GLint extra = -1;
	GLint pmTexel = -1;
	GLint pmModes = -1;
	GLint pmModulation = -1;
	GLint pmPhase = -1;
	GLint pmCarrier = -1;
	GLint pmGrade = -1;
	GLint pmWaveform = -1;
	GLint pmFm = -1;
	GLint pmAudio = -1;
	GLint signalHasAux = -1;
	GLint signalValues = -1;
	GLint signalDetails = -1;
	GLint signalOptions = -1;
	GLint pmInstability = -1;
	GLint pmDrift = -1;
	GLint pmJitter = -1;
	GLint pmCuts = -1;
	GLint pmFeedback = -1;
	GLint pmRouting = -1;
	GLint pmHasHistory = -1;

	~VideoProgram() { release(); }

	void release() {
		variants.clear();
		distanceShapes.clear();
		owner.reset();
		id = 0;
		failed = false;
	}

	static GLuint compile(GLenum type, const char* source) {
		GLuint shader = glCreateShader(type);
		glShaderSource(shader, 1, &source, nullptr);
		glCompileShader(shader);
		GLint ok = GL_FALSE;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
		if (ok)
			return shader;
		char log[1024] = {};
		glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
		WARN("Signal Cult shader: %s", log);
		glDeleteShader(shader);
		return 0;
	}

	static GLuint link(const char* vertexCode, const char* fragmentCode) {
		const GLuint vertex = compile(GL_VERTEX_SHADER, vertexCode);
		const GLuint fragment = compile(GL_FRAGMENT_SHADER, fragmentCode);
		GLuint program = 0;
		if (vertex && fragment) {
			program = glCreateProgram();
			glAttachShader(program, vertex);
			glAttachShader(program, fragment);
			glLinkProgram(program);
			GLint ok = GL_FALSE;
			glGetProgramiv(program, GL_LINK_STATUS, &ok);
			if (!ok) {
				char log[1024] = {};
				glGetProgramInfoLog(program, sizeof(log), nullptr, log);
				WARN("Signal Cult shader program: %s", log);
				glDeleteProgram(program);
				program = 0;
			}
		}
		if (vertex)
			glDeleteShader(vertex);
		if (fragment)
			glDeleteShader(fragment);
		return program;
	}

	bool initialize(const char* shaderSource=fragmentSource,int specialized=-1, const ShapeKey* fixed=nullptr) {
		if (id || failed)
			return id != 0;

		central=shaderSource==fragmentSource && specialized<0;
#ifdef __APPLE__
		// The software renderer can spend minutes compiling the entire pass tree.
		// Detect it per GL context, leaving hardware rendering and the user toggle alone.
		const auto* renderer = central ? reinterpret_cast<const char*>(glGetString(GL_RENDERER)) : nullptr;
		appleSoftware = renderer && std::strstr(renderer, "Apple Software Renderer");
#endif
		auto key=std::to_string(reinterpret_cast<uintptr_t>(shaderSource))+"/"+std::to_string(specialized);
		std::string options;
		if (fixed) {
			for (auto value : fixed->second) {
				if (!options.empty()) options += ",";
				options += std::to_string(value);
			}
			key += "/" + std::to_string(fixed->first) + "/" + options;
		}
		owner=LinkedProgram::acquire(key,[&]{
			if(specialized<0)return link(vertexSource,shaderSource);
			std::string code(shaderSource), uniform="uniform int mode;";
			const auto modePos = code.find(uniform);
			if (modePos == std::string::npos) return GLuint(0);
			code.replace(modePos,uniform.size(),"const int mode="+std::to_string(specialized)+";");
			if (fixed) {
				const std::string shapeDecl = "uniform int shape;";
				const std::string optionsDecl = "uniform ivec4 signalOptions;";
				if (code.find(shapeDecl) == std::string::npos || code.find(optionsDecl) == std::string::npos)
					return GLuint(0);
				code.replace(code.find(shapeDecl), shapeDecl.size(), "const int shape=" + std::to_string(fixed->first) + ";");
				code.replace(code.find(optionsDecl), optionsDecl.size(), "const ivec4 signalOptions=ivec4(" + options + ");");
			}
			return link(vertexSource,code.c_str());
		});
		id=owner->id;
		failed = !id;
		if (failed)
			return false;

		glUseProgram(id);
		glUniform1i(glGetUniformLocation(id,"waveTable"),8);
		glUniform1i(glGetUniformLocation(id,"audioTable"),9);
		hasTable=glGetUniformLocation(id,"hasTable");
		hasAudioTable=glGetUniformLocation(id,"hasAudioTable");
		const char* labels[]={"fieldImage","fieldB","fieldC","fieldD"};
		for(int j=0;j<4;j++)fieldUnits[j]=glGetUniformLocation(id,labels[j]);
		fieldSource=glGetUniformLocation(id,"fieldSource[0]");
		fieldEnabled=glGetUniformLocation(id,"fieldActive");
		fieldParams=glGetUniformLocation(id,"fieldParams[0]");
		fieldWeights=glGetUniformLocation(id,"fieldWeights[0]");
		glUniform1i(glGetUniformLocation(id, "image"), 0);
		glUniform1i(glGetUniformLocation(id, "secondary"), 1);
		glUniform1i(glGetUniformLocation(id, "maskImage"), 2);
		glUniform1i(glGetUniformLocation(id, "fourth"), 3);
		glUniform1i(glGetUniformLocation(id, "fifth"), 4);
		glUniform1i(glGetUniformLocation(id, "sixth"), 5);
		glUniform1i(glGetUniformLocation(id, "seventh"), 6);
		mode = glGetUniformLocation(id, "mode");
		shape = glGetUniformLocation(id, "shape");
		hasImage = glGetUniformLocation(id, "hasImage");
		hasSecondary = glGetUniformLocation(id, "hasSecondary");
		hasMask = glGetUniformLocation(id, "hasMask");
		hasFourth = glGetUniformLocation(id, "hasFourth");
		size = glGetUniformLocation(id, "size");
		controls = glGetUniformLocation(id, "controls");
		extra = glGetUniformLocation(id, "extra");
		pmTexel = glGetUniformLocation(id, "pmTexel");
		pmModes = glGetUniformLocation(id, "pmModes");
		pmModulation = glGetUniformLocation(id, "pmModulation");
		pmPhase = glGetUniformLocation(id, "pmPhase");
		pmCarrier = glGetUniformLocation(id, "pmCarrier");
		pmGrade = glGetUniformLocation(id, "pmGrade");
		pmWaveform = glGetUniformLocation(id, "pmWaveform");
		pmFm = glGetUniformLocation(id, "pmFm");
		pmAudio = glGetUniformLocation(id, "pmAudio");
		signalHasAux = glGetUniformLocation(id, "signalHasAux");
		signalValues = glGetUniformLocation(id, "signalValues");
		signalDetails = glGetUniformLocation(id, "signalDetails");
		signalOptions = glGetUniformLocation(id, "signalOptions");
		pmInstability = glGetUniformLocation(id, "pmInstability");
		pmDrift = glGetUniformLocation(id, "pmDrift");
		pmJitter = glGetUniformLocation(id, "pmJitter");
		pmCuts = glGetUniformLocation(id, "pmCuts");
		pmFeedback = glGetUniformLocation(id, "pmFeedback");
		pmRouting = glGetUniformLocation(id, "pmRouting");
		pmHasHistory = glGetUniformLocation(id, "pmHasHistory");
		return true;
	}

	void draw(Pass pass, Size dimensions, Texture image = {}, Texture secondary = {},
		int pattern = 0, float x = 0.f, float y = 0.f, float z = 0.f, float w = 0.f,
		Texture mask = {}, Texture fourth = {}, const BrokenFmDraw* pm = nullptr, const SignalDraw* signal = nullptr) const {
		const bool common = pass == Pass::Preview || pass == Pass::Blend || pass == Pass::Grade;
		if (central && (specializePass(pass) || ((specialize || appleSoftware) && common) || (appleSoftware && pass == Pass::Pattern))) {
			// Keep controls dynamic. Only specialize discrete shape and outlet choices.
			if (signal && pass == Pass::DistanceField) {
				auto& cache = distanceShapes;
				const ShapeKey key{pattern, signal->options};
				// Avoid compiling an unbounded set while switching shapes.
				if (cache.size() < 4 || cache.count(key)) {
					auto& variant = cache[key];
					if (!variant) variant = std::make_unique<VideoProgram>();
					if (variant->initialize(fragmentSource, int(pass), &key))
						return variant->draw(pass,dimensions,image,secondary,pattern,x,y,z,w,mask,fourth,pm,signal);
				}
			}
			auto& v = variants[pass];
			if(!v)v=std::make_unique<VideoProgram>();
			if(v->initialize(fragmentSource,int(pass)))
				return v->draw(pass,dimensions,image,secondary,pattern,x,y,z,w,mask,fourth,pm,signal);
		}
#ifdef SC_CHAIN_PROFILE
		struct Measure {
			const char* stage;
			~Measure() { if (stage) profileDrawBoundary("end"); }
		} measure{profileDrawPass(pass, pattern)};
		if (measure.stage) profileDrawBoundary(measure.stage);
#endif
		++stats.passes;
		glUseProgram(id);
		if(pass==Pass::FieldOscillator && signal){
			glActiveTexture(GL_TEXTURE8);glBindTexture(GL_TEXTURE_2D,signal->table.id);
			glActiveTexture(GL_TEXTURE9);glBindTexture(GL_TEXTURE_2D,signal->audioTable.id);
			glUniform1i(hasTable,signal->table.id!=0);
			glUniform1i(hasAudioTable,signal->audioTable.id!=0);
		}
		GLint activeFields[4]{};
		if(signal && (pass==Pass::Volume || pass==Pass::FastBlur || pass==Pass::Filter || pass==Pass::Composite || pass==Pass::TimeStore || pass==Pass::TimeRead ||
			pass==Pass::Warp || pass==Pass::DistanceTransform || pass==Pass::Pixelate || pass==Pass::ScopeTrail || pass==Pass::Coordinates || pass==Pass::TransferFunction || pass==Pass::FieldOscillator ||
			pass==Pass::ColorSynth || pass==Pass::DistanceField || pass==Pass::SdfBoolean || pass==Pass::Noise || pass==Pass::InterferenceField)){
			for(int j=0;j<4;j++){
				int unit=j?9+j:7;
				glUniform1i(fieldUnits[j],unit);
				if(signal->fields[j].id){
					activeFields[j]=1;
					glActiveTexture(GL_TEXTURE0+unit);
					glBindTexture(GL_TEXTURE_2D,signal->fields[j].id);
				}
			}
			glUniform1iv(fieldSource,53,signal->source.data());
			glUniform4fv(fieldParams,53,signal->parameters[0].data());
			glUniform4fv(fieldWeights,53,signal->routing[0].data());
		}
		glUniform4iv(fieldEnabled,1,activeFields);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, image.id);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, secondary.id);
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, mask.id);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, fourth.id);
		glUniform1i(mode, static_cast<int>(pass));
		glUniform1i(shape, pattern);
		glUniform1i(hasImage, image.id != 0);
		glUniform1i(hasSecondary, secondary.id != 0);
		glUniform1i(hasMask, mask.id != 0);
		glUniform1i(hasFourth, fourth.id != 0);
		glUniform2f(size, dimensions.width, dimensions.height);
		glUniform3f(controls, x, y, z);
		glUniform1f(extra, w);
		if (pm) {
			const Size modulationSize = secondary.id ? secondary.size : image.size;
			glUniform2f(pmTexel,
				modulationSize.width > 0 ? 1.f / modulationSize.width : 0.f,
				modulationSize.height > 0 ? 1.f / modulationSize.height : 0.f);
			glUniform4iv(pmModes, 1, pm->modes.data());
			glUniform4fv(pmModulation, 1, pm->modulation.data());
			glUniform4fv(pmPhase, 1, pm->phase.data());
			glUniform4fv(pmCarrier, 1, pm->carrier.data());
			glUniform4fv(pmGrade, 1, pm->grade.data());
			glUniform3fv(pmWaveform, 1, pm->waveform.data());
			glUniform4fv(pmFm, 1, pm->fm.data());
			glUniform3fv(pmAudio, 1, pm->audio.data());
			glUniform4fv(pmInstability, 1, pm->instability.data());
			glUniform4fv(pmDrift, 1, pm->drift.data());
			glUniform4fv(pmJitter, 1, pm->jitter.data());
			glUniform3fv(pmCuts, 1, pm->cuts.data());
			glUniform4fv(pmFeedback, 1, pm->feedback.data());
			glUniform3iv(pmRouting, 1, pm->routing.data());
			glUniform1i(pmHasHistory, pm->history.id != 0);
			glActiveTexture(GL_TEXTURE4);
			glBindTexture(GL_TEXTURE_2D, pm->history.id);
		}
		if (signal) {
			for (size_t i = 0; i < signal->auxiliary.size(); ++i) {
				glActiveTexture(GL_TEXTURE4 + i);
				glBindTexture(GL_TEXTURE_2D, signal->auxiliary[i].id);
			}
			glUniform3i(signalHasAux, signal->auxiliary[0].id != 0, signal->auxiliary[1].id != 0, signal->auxiliary[2].id != 0);
			glUniform4fv(signalValues, 1, signal->values.data());
			glUniform4fv(signalDetails, 1, signal->details.data());
			glUniform4iv(signalOptions, 1, signal->options.data());
		}
		glBegin(GL_TRIANGLE_STRIP);
		glVertex2f(-1.f, -1.f);
		glVertex2f(1.f, -1.f);
		glVertex2f(-1.f, 1.f);
		glVertex2f(1.f, 1.f);
		glEnd();
	}
};

struct ScanField {
	Size size;
	float step = 1.f;
};

inline ScanField scanField(Size size, float angle, bool stable) {
	const float cosine = std::abs(std::cos(angle));
	const float sine = std::abs(std::sin(angle));
	const float diagonal = std::hypot(static_cast<float>(size.width), static_cast<float>(size.height));
	const float width = stable ? diagonal : cosine * size.width + sine * size.height;
	const float height = stable ? diagonal : sine * size.width + cosine * size.height;
	GLint limit = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
	if (limit < 3)
		return {};
	constexpr float scanPixelBudget = 8.f * 1024.f * 1024.f;
	const float step = std::max({1.f, std::sqrt(width * height / scanPixelBudget), std::max(width, height) / (limit - 2)});
	return {{std::min(limit, static_cast<int>(std::ceil(width / step - .001f)) + 2),
		std::min(limit, static_cast<int>(std::ceil(height / step - .001f)) + 2)}, step};
}

inline Texture runScanPrefix(const VideoProgram& program, RenderTarget* front, RenderTarget* back, bool sumBoth = false) {
	const Size atlas = front->texture.size;
	for (int offset = 1; offset < atlas.width; offset *= 2) {
		glBindFramebuffer(GL_FRAMEBUFFER, back->fbo);
		const bool pair=pairedScan && 2*offset<atlas.width;
		program.draw(Pass::ScanPrefix, atlas, front->texture, {}, sumBoth, pair?1.f:0.f, 0.f, 0.f, offset);
		if(pair)offset*=2;
		std::swap(front, back);
	}
	return front->texture;
}

} // namespace video
