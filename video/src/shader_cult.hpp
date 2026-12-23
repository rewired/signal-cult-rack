#pragma once

#include "shader_cult_presets.hpp"
#include "map_panel.hpp"
#include <osdialog.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace video {

// Chainable expander messages between ShaderCult (leftmost host) and up to 4 ShaderCultCV sidecars.
inline constexpr int kShaderCultMaxBanks = 4;
inline constexpr int kShaderCultOnboardParams = 8;
inline constexpr int kShaderCultTotalParams = kShaderCultOnboardParams + kShaderCultMaxBanks * 8; // 40
inline constexpr int kShaderCultMaxCvOuts = kShaderCultMaxBanks * 8; // 32

struct ShaderCultUpMsg {
	uint64_t magic = 0;
	int bankCount = 0;
	float params[kShaderCultMaxCvOuts]{}; // Banks 1..4 (P9..P40), normalized 0..1
	uint32_t cvOutMask = 0;               // Bit k = bank output k has a cable connected
	static constexpr uint64_t kMagic = 0x5343534843555031ull; // "SCSHCUP1"
};

struct ShaderCultDownMsg {
	uint64_t magic = 0;
	int bankIndex = 0;                       // 1..4 = docked bank, 0 = undocked
	float cvOutputs[kShaderCultMaxCvOuts]{}; // Computed shader CV values for channels 0..31
	bool hasCustomCv = false;
	static constexpr uint64_t kMagic = 0x5343534843444E31ull; // "SCSHCDN1"
};

struct ShaderCultStatus {
	std::string imageError;
	std::string bufferAError;
	std::string cvError;
	std::string soundError;
	std::string fileError;
	bool imageOk = false;
	bool bufferAOk = false;
	bool cvOk = false;
	bool soundOk = false;
	int frameCount = 0;
	double shaderTime = 0.0;
};

struct ShaderCult : StyledModule {
	enum ParamIds {
		P1, P2, P3, P4, P5, P6, P7, P8, SPEED,
		P1_CV, P2_CV, P3_CV, P4_CV, P5_CV, P6_CV, P7_CV, P8_CV, SPEED_CV,
		HOLD_BUTTON,
		RST_BUTTON,
		NUM_PARAMS
	};
	enum InputIds {
		CH0, CH1, CH2, CH3,
		P1_IN, P2_IN, P3_IN, P4_IN, P5_IN, P6_IN, P7_IN, P8_IN, SPEED_IN,
		RST_IN,
		NUM_INPUTS
	};
	enum OutputIds {
		OUT_VIDEO,
		OUT_BUFA,
		OUT_AUDIO_L,
		OUT_AUDIO_R,
		NUM_OUTPUTS
	};

	static inline constexpr int kKnobCount = 9; // P1..P8 + SPEED

	mutable std::mutex docMutex;
	ShaderCultDoc doc = shaderCultDocFromPreset(0);
	std::atomic<uint64_t> docRevision{1};
	std::atomic<bool> bufferAEnabledAtomic{false};
	std::atomic<bool> imageFeedbackAtomic{false};
	std::atomic<bool> hasFilePathAtomic{false};
	std::atomic<bool> hasCustomCvAtomic{false};
	std::atomic<bool> hasCustomSoundAtomic{false};
	dsp::ClockDivider uiDivider;

	mutable std::mutex statusMutex;
	ShaderCultStatus status;

	// Live CV visuals for onboard knobs (P1..P8 + SPEED)
	std::array<std::atomic<bool>, kKnobCount> knobConnected{};
	std::array<std::atomic<float>, kKnobCount> knobVolts{};

	// Timed values for deterministic Recorder offline replay
	std::array<TimedValue<float>, kShaderCultTotalParams> paramValues;
	TimedValue<float> speedValue{1.f};
	TimedValue<double> shaderTime{0.0};
	TimedValue<unsigned> resets{0};
	TimedValue<bool> frozen{false};

	// Expander telemetry & CV outputs from GL thread
	std::atomic<int> expanderBanks{0};
	std::atomic<uint32_t> cvOutMask{0};
	std::array<std::atomic<float>, kShaderCultMaxCvOuts> cvOutputValues{};

	// Audio output state
	std::atomic<bool> soundConnected{false};
	std::atomic<float> sampleRateAtomic{48000.f};
	ShaderCultAudioRing audioRing;
	float lastAudioL = 0.f, lastAudioR = 0.f;

	// Engine-thread transport state
	sc::SchmittGate resetGate;
	bool prevRstButton = false;
	std::atomic<unsigned> manualResetSerial{0};
	unsigned lastManualReset = 0;
	unsigned resetCount = 0;
	double clockAccum = 0.0;
	ShaderCultUpMsg upBuf[2]{};

	ShaderCult() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, 0);
		for (int i = 0; i < 8; ++i) {
			const std::string pName = string::f("Param %d", i + 1);
			configParam(P1 + i, 0.f, 1.f, 0.5f, pName, "%", 0.f, 100.f);
			configParam(P1_CV + i, -1.f, 1.f, 0.f, pName + " CV influence", "%", 0.f, 100.f);
			configInput(P1_IN + i, pName + " CV");
			paramValues[i].store(0.5f, std::memory_order_relaxed);
		}
		configParam(SPEED, -4.f, 4.f, 1.f, "Speed", "×");
		configParam(SPEED_CV, -1.f, 1.f, 0.f, "Speed CV influence", "%", 0.f, 100.f);
		configInput(SPEED_IN, "Speed CV");
		configSwitch(HOLD_BUTTON, 0.f, 1.f, 0.f, "Freeze shader", {"Run", "Hold"});
		configButton(RST_BUTTON, "Reset time & buffers");

		configInput(CH0, "Video channel 0 (iChannel0)");
		configInput(CH1, "Video channel 1 (iChannel1)");
		configInput(CH2, "Video channel 2 (iChannel2)");
		configInput(CH3, "Video channel 3 (iChannel3)");
		configInput(RST_IN, "Reset time & buffers trigger");

		configOutput(OUT_VIDEO, "Image video");
		configOutput(OUT_BUFA, "Buffer A video");
		configOutput(OUT_AUDIO_L, "Shader audio left");
		configOutput(OUT_AUDIO_R, "Shader audio right");
		configBypass(CH0, OUT_VIDEO);

		rightExpander.producerMessage = &upBuf[0];
		rightExpander.consumerMessage = &upBuf[1];

		for (int i = 0; i < kKnobCount; ++i) {
			knobConnected[i].store(false, std::memory_order_relaxed);
			knobVolts[i].store(0.f, std::memory_order_relaxed);
		}
		for (int i = 0; i < kShaderCultMaxCvOuts; ++i) {
			paramValues[kShaderCultOnboardParams + i].store(0.f, std::memory_order_relaxed);
			cvOutputValues[i].store(0.f, std::memory_order_relaxed);
		}
		syncDocAtomics(doc);
		uiDivider.setDivision(16);
	}

	void syncDocAtomics(const ShaderCultDoc& d) {
		bufferAEnabledAtomic.store(d.bufferAEnabled && !d.bufferACode.empty(), std::memory_order_relaxed);
		imageFeedbackAtomic.store(d.imageFeedback, std::memory_order_relaxed);
		hasFilePathAtomic.store(!d.filePath.empty(), std::memory_order_relaxed);
		hasCustomCvAtomic.store(!d.cvCode.empty(), std::memory_order_relaxed);
		hasCustomSoundAtomic.store(!d.soundCode.empty(), std::memory_order_relaxed);
	}

	std::string getDisplayName() const {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc.name;
	}

	std::string getFilePath() const {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc.filePath;
	}

	ShaderCultDoc getDoc() const {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc;
	}

	void setDoc(const ShaderCultDoc& next) {
		ShaderCultDoc clean = next;
		clean.name = sanitizeShaderUtf8(clean.name);
		clean.filePath = sanitizeShaderUtf8(clean.filePath);
		clean.imageCode = sanitizeShaderUtf8(clean.imageCode);
		clean.bufferACode = sanitizeShaderUtf8(clean.bufferACode);
		clean.cvCode = sanitizeShaderUtf8(clean.cvCode);
		clean.soundCode = sanitizeShaderUtf8(clean.soundCode);
		{
			std::lock_guard<std::mutex> lock(docMutex);
			doc = std::move(clean);
			syncDocAtomics(doc);
		}
		{
			std::lock_guard<std::mutex> lock(statusMutex);
			status.fileError.clear();
		}
		docRevision.fetch_add(1, std::memory_order_release);
		++*takeRevision;
	}

	void editDoc(const ShaderCultDoc& next, const std::string& actionName = "edit shader") {
		ShaderCultDoc before = getDoc();
		if (before == next) return;
		setDoc(next);
		sc::pushPropertyAction<ShaderCult, ShaderCultDoc>(this, actionName, before, next,
			[](ShaderCult* m, const ShaderCultDoc& d) { m->setDoc(d); });
	}

	void triggerReset() {
		manualResetSerial.fetch_add(1, std::memory_order_relaxed);
		audioRing.requestClear();
	}

	void onReset(const ResetEvent& e) override {
		StyledModule::onReset(e);
		setDoc(shaderCultDocFromPreset(0));
		triggerReset();
	}

	void onExpanderChange(const ExpanderChangeEvent& e) override {
		StyledModule::onExpanderChange(e);
		if (e.side == 1) routingChanged();
	}

	float knobBaseNorm(int i) {
		if (i == SPEED) return (params[SPEED].getValue() + 4.f) * 0.125f;
		return clamp(params[i].getValue(), 0.f, 1.f);
	}

	sc::ui::CvKnobVisualState knobVisual(int i) {
		sc::ui::CvKnobVisualState st;
		st.baseNorm = knobBaseNorm(i);
		const auto range = sc::ui::evaluateCvModulation(st.baseNorm, params[P1_CV + i].getValue(),
			knobVolts[i].load(std::memory_order_relaxed), -10.f, 10.f, false);
		st.cvConnected = knobConnected[i].load(std::memory_order_relaxed);
		st.spanLow = range.spanLow;
		st.spanHigh = range.spanHigh;
		st.liveNorm = range.liveNorm;
		return st;
	}

	void processBypass(const ProcessArgs& args) override {
		StyledModule::processBypass(args);
		audioRing.consumeClearIfPending();
		expanderBanks.store(0, std::memory_order_relaxed);
		cvOutMask.store(0, std::memory_order_relaxed);
		soundConnected.store(false, std::memory_order_relaxed);
		for (int i = kShaderCultOnboardParams; i < kShaderCultTotalParams; ++i)
			paramValues[i].store(0.f, std::memory_order_relaxed);
		lastAudioL = 0.f;
		lastAudioR = 0.f;
		outputs[OUT_AUDIO_L].setVoltage(0.f);
		outputs[OUT_AUDIO_R].setVoltage(0.f);
		if (rightExpander.module && rightExpander.module->model &&
			rightExpander.module->model->plugin == pluginInstance &&
			rightExpander.module->model->slug == "ShaderCultCV" &&
			rightExpander.module->leftExpander.producerMessage) {
			auto* down = static_cast<ShaderCultDownMsg*>(rightExpander.module->leftExpander.producerMessage);
			*down = ShaderCultDownMsg{};
			rightExpander.module->leftExpander.messageFlipRequested = true;
		}
	}

	void process(const ProcessArgs& args) override {
		sampleRateAtomic.store(args.sampleRate, std::memory_order_relaxed);
		audioRing.consumeClearIfPending();
		const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
		const bool uiTick = uiDivider.process();

		// Onboard P1..P8
		for (int i = 0; i < 8; ++i) {
			const bool conn = inputs[P1_IN + i].isConnected();
			const float v = conn ? inputs[P1_IN + i].getVoltage() : 0.f;
			if (uiTick) {
				knobConnected[i].store(conn, std::memory_order_relaxed);
				knobVolts[i].store(v, std::memory_order_relaxed);
			}
			const float val = clamp(params[P1 + i].getValue() +
				clamp(v * 0.1f, -1.f, 1.f) * params[P1_CV + i].getValue(), 0.f, 1.f);
			paramValues[i].store(val, std::memory_order_relaxed);
		}

		// SPEED
		{
			const bool conn = inputs[SPEED_IN].isConnected();
			const float v = conn ? inputs[SPEED_IN].getVoltage() : 0.f;
			if (uiTick) {
				knobConnected[SPEED].store(conn, std::memory_order_relaxed);
				knobVolts[SPEED].store(v, std::memory_order_relaxed);
			}
			const float norm = clamp((params[SPEED].getValue() + 4.f) * 0.125f +
				clamp(v * 0.1f, -1.f, 1.f) * params[SPEED_CV].getValue(), 0.f, 1.f);
			const float spd = -4.f + norm * 8.f;
			speedValue.store(spd, std::memory_order_relaxed);
		}

		// Read chained right ShaderCultCV expanders (up to 4 banks; ignore bypassed neighbor)
		int banks = 0;
		uint32_t outMask = 0;
		const bool hasRightCv = rightExpander.module && rightExpander.module->model &&
			rightExpander.module->model->plugin == pluginInstance &&
			rightExpander.module->model->slug == "ShaderCultCV";
		if (hasRightCv && !rightExpander.module->isBypassed() && rightExpander.consumerMessage) {
			const auto* msg = static_cast<const ShaderCultUpMsg*>(rightExpander.consumerMessage);
			if (msg->magic == ShaderCultUpMsg::kMagic && msg->bankCount > 0) {
				banks = clamp(msg->bankCount, 0, kShaderCultMaxBanks);
				outMask = msg->cvOutMask;
				for (int i = 0; i < banks * 8; ++i)
					paramValues[kShaderCultOnboardParams + i].store(msg->params[i], std::memory_order_relaxed);
			}
		}
		for (int i = banks * 8; i < kShaderCultMaxCvOuts; ++i)
			paramValues[kShaderCultOnboardParams + i].store(0.f, std::memory_order_relaxed);
		expanderBanks.store(banks, std::memory_order_relaxed);
		cvOutMask.store(outMask, std::memory_order_relaxed);

		// Forward CV outputs + bank index downstream into expander chain
		if (hasRightCv && rightExpander.module->leftExpander.producerMessage) {
			auto* down = static_cast<ShaderCultDownMsg*>(rightExpander.module->leftExpander.producerMessage);
			down->magic = ShaderCultDownMsg::kMagic;
			down->bankIndex = 1;
			down->hasCustomCv = hasCustomCvAtomic.load(std::memory_order_relaxed);
			for (int i = 0; i < kShaderCultMaxCvOuts; ++i)
				down->cvOutputs[i] = cvOutputValues[i].load(std::memory_order_relaxed);
			rightExpander.module->leftExpander.messageFlipRequested = true;
		}

		// Transport: RST (CV trigger + momentary panel button + programmatic reset) + HOLD
		const bool rstTrig = resetGate.process(inputs[RST_IN].getNormalVoltage(0.f));
		const bool curRstBtn = params[RST_BUTTON].getValue() > 0.5f;
		const bool rstBtnEdge = curRstBtn && !prevRstButton;
		prevRstButton = curRstBtn;
		const unsigned manRst = manualResetSerial.load(std::memory_order_relaxed);
		const bool hold = params[HOLD_BUTTON].getValue() > 0.5f;
		frozen.store(hold, std::memory_order_relaxed);
		if (rstTrig || rstBtnEdge || manRst != lastManualReset) {
			lastManualReset = manRst;
			clockAccum = 0.0;
			resets.store(++resetCount, std::memory_order_relaxed);
			audioRing.requestClear();
		} else if (!hold) {
			clockAccum += double(speedValue.live.load(std::memory_order_relaxed)) * double(args.sampleTime);
		}
		shaderTime.store(clockAccum, std::memory_order_relaxed);

		// Stereo audio output from GPU mainSound() ring buffer
		const bool audConn = outputs[OUT_AUDIO_L].isConnected() || outputs[OUT_AUDIO_R].isConnected();
		soundConnected.store(audConn, std::memory_order_relaxed);
		if (audConn && !hold) {
			float l = 0.f, r = 0.f;
			if (audioRing.popStereo(l, r)) {
				lastAudioL = l;
				lastAudioR = r;
			} else {
				// Smooth decay on temporary underrun to avoid clicks
				lastAudioL *= 0.992f;
				lastAudioR *= 0.992f;
			}
			outputs[OUT_AUDIO_L].setVoltage(lastAudioL * 5.f);
			outputs[OUT_AUDIO_R].setVoltage(lastAudioR * 5.f);
		} else {
			if (audConn) {
				lastAudioL *= 0.98f;
				lastAudioR *= 0.98f;
				if (std::abs(lastAudioL) < 1e-5f) lastAudioL = 0.f;
				if (std::abs(lastAudioR) < 1e-5f) lastAudioR = 0.f;
				outputs[OUT_AUDIO_L].setVoltage(lastAudioL * 5.f);
				outputs[OUT_AUDIO_R].setVoltage(lastAudioR * 5.f);
			} else {
				lastAudioL = 0.f;
				lastAudioR = 0.f;
				outputs[OUT_AUDIO_L].setVoltage(0.f);
				outputs[OUT_AUDIO_R].setVoltage(0.f);
			}
		}

		if (capture) {
			for (int i = 0; i < kShaderCultTotalParams; ++i) paramValues[i].sampleAt(args.frame);
			speedValue.sampleAt(args.frame);
			shaderTime.sampleAt(args.frame);
			resets.sampleAt(args.frame);
			frozen.sampleAt(args.frame);
		}
	}

	json_t* dataToJson() override {
		json_t* root = StyledModule::dataToJson();
		const ShaderCultDoc d = getDoc();
		json_object_set_new(root, "name", json_string(d.name.c_str()));
		json_object_set_new(root, "filePath", json_string(d.filePath.c_str()));
		json_object_set_new(root, "imageCode", json_string(d.imageCode.c_str()));
		json_object_set_new(root, "bufferACode", json_string(d.bufferACode.c_str()));
		json_object_set_new(root, "cvCode", json_string(d.cvCode.c_str()));
		json_object_set_new(root, "soundCode", json_string(d.soundCode.c_str()));
		json_object_set_new(root, "bufferAEnabled", json_boolean(d.bufferAEnabled));
		json_object_set_new(root, "imageFeedback", json_boolean(d.imageFeedback));
		json_object_set_new(root, "cvProbeSource", json_integer(d.cvProbeSource));
		return root;
	}

	void dataFromJson(json_t* root) override {
		StyledModule::dataFromJson(root);
		if (!root) return;
		ShaderCultDoc d = json_object_get(root, "imageCode") ? ShaderCultDoc{} : shaderCultDocFromPreset(0);
		auto readStr = [&](const char* key, std::string& dst, size_t maxLen) {
			json_t* v = json_object_get(root, key);
			if (json_is_string(v) && json_string_length(v) <= maxLen)
				dst = json_string_value(v);
		};
		readStr("name", d.name, 256);
		readStr("filePath", d.filePath, 4096);
		readStr("imageCode", d.imageCode, 65536);
		readStr("bufferACode", d.bufferACode, 65536);
		readStr("cvCode", d.cvCode, 65536);
		readStr("soundCode", d.soundCode, 65536);
		if (json_t* v = json_object_get(root, "bufferAEnabled"); json_is_boolean(v))
			d.bufferAEnabled = json_boolean_value(v);
		if (json_t* v = json_object_get(root, "imageFeedback"); json_is_boolean(v))
			d.imageFeedback = json_boolean_value(v);
		if (json_t* v = json_object_get(root, "cvProbeSource"); json_is_integer(v))
			d.cvProbeSource = clamp(int(json_integer_value(v)), 0, 1);
		setDoc(d);
	}
};

// Dynamic GLSL program compiler & uniform cache for Shader Cult passes.
struct ShaderCultProgram {
	GLuint program = 0;
	bool attempted = false;
	std::string lastError;
	std::string compiledSource;

	GLint uResolution = -1, uTime = -1, uTimeDelta = -1, uFrame = -1;
	GLint uMouse = -1, uSampleRate = -1, uChannelRes = -1, uChannelTime = -1, uDate = -1, uChannelConn = -1;
	GLint uChannel[4]{-1, -1, -1, -1};
	GLint uBufferA = -1, uFeedback = -1, uImage = -1;
	GLint uParamArr = -1;
	GLint uParamSingle[8]{-1, -1, -1, -1, -1, -1, -1, -1};
	GLint uSpeed = -1, uReset = -1, uHasBufferA = -1, uSoundOffset = -1, uSoundTimeOffset = -1, uProbeSource = -1;

	~ShaderCultProgram() { release(); }

	void release() {
		if (program) glDeleteProgram(program);
		program = 0;
		attempted = false;
		compiledSource.clear();
		lastError.clear();
	}

	static std::string extractFirstError(const std::string& log) {
		std::istringstream ss(log);
		std::string line;
		while (std::getline(ss, line)) {
			if (!line.empty() && (line.find("error") != std::string::npos || line.find("ERROR") != std::string::npos))
				return line;
		}
		ss.clear();
		ss.seekg(0);
		while (std::getline(ss, line)) {
			if (!line.empty()) return line;
		}
		return "Compile failed";
	}

	static constexpr const char* kVertex130 = R"GLSL(#version 130
out vec2 uv;
void main() {
	gl_Position = gl_Vertex;
	uv = gl_Vertex.xy * 0.5 + 0.5;
}
)GLSL";

	static constexpr const char* kVertex120 = R"GLSL(#version 120
varying vec2 uv;
void main() {
	gl_Position = gl_Vertex;
	uv = gl_Vertex.xy * 0.5 + 0.5;
}
)GLSL";

	static constexpr const char* kPreamble130 = R"GLSL(#version 130
in vec2 uv;
uniform vec3 iResolution;
uniform float iTime;
uniform float iTimeDelta;
uniform int iFrame;
uniform vec4 iMouse;
uniform float iSampleRate;
uniform vec3 iChannelResolution[4];
uniform float iChannelTime[4];
uniform vec4 iDate;
uniform sampler2D iChannel0;
uniform sampler2D iChannel1;
uniform sampler2D iChannel2;
uniform sampler2D iChannel3;
uniform vec4 iChannelConnected;
uniform sampler2D iBufferA;
uniform sampler2D iFeedback;
uniform sampler2D iImage;
uniform float iParam[40];
uniform float uParam0;
uniform float uParam1;
uniform float uParam2;
uniform float uParam3;
uniform float uParam4;
uniform float uParam5;
uniform float uParam6;
uniform float uParam7;
uniform float uSpeed;
uniform int uReset;
uniform int uHasBufferA;
uniform int uSoundSampleOffset;
uniform float uSoundTimeOffset;
uniform int uProbeSource;
#define texture2D texture
#line 1
)GLSL";

	static constexpr const char* kPreamble120 = R"GLSL(#version 120
varying vec2 uv;
uniform vec3 iResolution;
uniform float iTime;
uniform float iTimeDelta;
uniform int iFrame;
uniform vec4 iMouse;
uniform float iSampleRate;
uniform vec3 iChannelResolution[4];
uniform float iChannelTime[4];
uniform vec4 iDate;
uniform sampler2D iChannel0;
uniform sampler2D iChannel1;
uniform sampler2D iChannel2;
uniform sampler2D iChannel3;
uniform vec4 iChannelConnected;
uniform sampler2D iBufferA;
uniform sampler2D iFeedback;
uniform sampler2D iImage;
uniform float iParam[40];
uniform float uParam0;
uniform float uParam1;
uniform float uParam2;
uniform float uParam3;
uniform float uParam4;
uniform float uParam5;
uniform float uParam6;
uniform float uParam7;
uniform float uSpeed;
uniform int uReset;
uniform int uHasBufferA;
uniform int uSoundSampleOffset;
uniform float uSoundTimeOffset;
uniform int uProbeSource;
#define texture texture2D
#line 1
)GLSL";

	enum class Kind { Image, BufferA, Cv, Sound };

	static constexpr const char* kDefaultAutoCv = R"GLSL(
float scSampleLuma(sampler2D tex, vec2 p) {
	vec4 c = texture(tex, p);
	return dot(c.rgb, vec3(0.2126, 0.7152, 0.0722)) * c.a;
}
vec4 scGridAvg(sampler2D tex, vec2 lo, vec2 hi) {
	vec4 acc = vec4(0.0);
	for (int y = 0; y < 3; ++y) {
		for (int x = 0; x < 3; ++x) {
			vec2 u = mix(lo, hi, (vec2(float(x), float(y)) + 0.5) / 3.0);
			acc += texture(tex, u);
		}
	}
	return acc / 9.0;
}
float mainCV(int ch) {
	int colIdx = ch - (ch / 8) * 8;
	if (uProbeSource == 1) {
		if (ch < 8) {
			if (ch == 0) return scSampleLuma(iBufferA, vec2(0.5, 0.5));
			vec4 avg = scGridAvg(iBufferA, vec2(0.0), vec2(1.0));
			if (ch == 1) return clamp(avg.r, 0.0, 1.0);
			if (ch == 2) return clamp(avg.g, 0.0, 1.0);
			if (ch == 3) return clamp(avg.b, 0.0, 1.0);
			if (ch == 4) return scSampleLuma(iBufferA, vec2(0.25, 0.75));
			if (ch == 5) return scSampleLuma(iBufferA, vec2(0.75, 0.75));
			if (ch == 6) return scSampleLuma(iBufferA, vec2(0.25, 0.25));
			return scSampleLuma(iBufferA, vec2(0.75, 0.25));
		}
		float x = (float(colIdx) + 0.5) / 8.0;
		float y = (float(ch / 8) + 0.5) / 4.0;
		return scSampleLuma(iBufferA, vec2(x, y));
	}
	if (ch < 8) {
		if (ch == 0) return scSampleLuma(iImage, vec2(0.5, 0.5));
		vec4 avg = scGridAvg(iImage, vec2(0.0), vec2(1.0));
		if (ch == 1) return clamp(avg.r, 0.0, 1.0);
		if (ch == 2) return clamp(avg.g, 0.0, 1.0);
		if (ch == 3) return clamp(avg.b, 0.0, 1.0);
		if (ch == 4) return scSampleLuma(iImage, vec2(0.25, 0.75));
		if (ch == 5) return scSampleLuma(iImage, vec2(0.75, 0.75));
		if (ch == 6) return scSampleLuma(iImage, vec2(0.25, 0.25));
		return scSampleLuma(iImage, vec2(0.75, 0.25));
	}
	float x = (float(colIdx) + 0.5) / 8.0;
	float y = (float(ch / 8) + 0.5) / 4.0;
	return scSampleLuma(iImage, vec2(x, y));
}
)GLSL";

	// Returns true if ready (even when unchanged). Keeps previous valid program if compile fails.
	bool compileIfChanged(const std::string& userCode, Kind kind) {
		const std::string effective = (kind == Kind::Cv && userCode.empty()) ? std::string(kDefaultAutoCv) : userCode;
		if (attempted && effective == compiledSource) return program != 0;
		if (effective.empty()) {
			release();
			return false;
		}

		const bool use130 = GLEW_VERSION_3_0 != 0;
		const std::string pre = preprocessUserGlsl(effective);
		std::string frag = use130 ? kPreamble130 : kPreamble120;
		frag += pre;
		frag += "\n";

		const bool hasMain = hasGlslFunction(pre, "main");
		if (kind == Kind::Cv) {
			if (hasGlslFunction(pre, "mainCV") && !hasMain) {
				frag += "void main() { int sc_ch = int(gl_FragCoord.x); float sc_v = mainCV(sc_ch); gl_FragColor = vec4(sc_v, sc_v, sc_v, 1.0); }\n";
			} else if (hasGlslFunction(pre, "mainImage") && !hasMain) {
				frag += "void main() { vec4 sc_c = vec4(0.0); mainImage(sc_c, gl_FragCoord.xy); gl_FragColor = sc_c; }\n";
			}
		} else if (kind == Kind::Sound) {
			if (hasGlslFunction(pre, "mainSound") && !hasMain) {
				frag += "void main() { int sc_i = int(gl_FragCoord.x); int sc_s = uSoundSampleOffset + sc_i; float sc_t = uSoundTimeOffset + float(sc_i) / max(iSampleRate, 1.0); vec2 sc_lr = mainSound(sc_s, sc_t); gl_FragColor = vec4(sc_lr.x, sc_lr.y, 0.0, 1.0); }\n";
			} else if (hasGlslFunction(pre, "mainImage") && !hasMain) {
				frag += "void main() { vec4 sc_c = vec4(0.0); mainImage(sc_c, gl_FragCoord.xy); gl_FragColor = sc_c; }\n";
			}
		} else {
			if (hasGlslFunction(pre, "mainImage") && !hasMain) {
				frag += "void main() { vec4 sc_c = vec4(0.0, 0.0, 0.0, 1.0); mainImage(sc_c, gl_FragCoord.xy); gl_FragColor = sc_c; }\n";
			}
		}

		auto compileStage = [&](GLenum type, const char* src, std::string& errOut) -> GLuint {
			GLuint s = glCreateShader(type);
			glShaderSource(s, 1, &src, nullptr);
			glCompileShader(s);
			GLint ok = GL_FALSE;
			glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
			if (ok) return s;
			GLint logLen = 0;
			glGetShaderiv(s, GL_INFO_LOG_LENGTH, &logLen);
			std::string log(std::max(1, logLen), '\0');
			glGetShaderInfoLog(s, int(log.size()), nullptr, log.data());
			errOut = extractFirstError(log);
			glDeleteShader(s);
			return 0;
		};

		std::string err;
		GLuint vs = compileStage(GL_VERTEX_SHADER, use130 ? kVertex130 : kVertex120, err);
		GLuint fs = vs ? compileStage(GL_FRAGMENT_SHADER, frag.c_str(), err) : 0;
		GLuint prog = 0;
		if (vs && fs) {
			prog = glCreateProgram();
			glAttachShader(prog, vs);
			glAttachShader(prog, fs);
			glLinkProgram(prog);
			GLint ok = GL_FALSE;
			glGetProgramiv(prog, GL_LINK_STATUS, &ok);
			if (!ok) {
				GLint logLen = 0;
				glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &logLen);
				std::string log(std::max(1, logLen), '\0');
				glGetProgramInfoLog(prog, int(log.size()), nullptr, log.data());
				err = extractFirstError(log);
				glDeleteProgram(prog);
				prog = 0;
			}
		}
		if (vs) glDeleteShader(vs);
		if (fs) glDeleteShader(fs);

		attempted = true;
		compiledSource = effective;
		if (!prog) {
			lastError = err;
			return program != 0; // keep previous working program alive if any
		}

		if (program) glDeleteProgram(program);
		program = prog;
		lastError.clear();
		cacheLocations();
		return true;
	}

	void cacheLocations() {
		auto loc = [&](const char* k) { return glGetUniformLocation(program, k); };
		uResolution = loc("iResolution");
		uTime = loc("iTime");
		uTimeDelta = loc("iTimeDelta");
		uFrame = loc("iFrame");
		uMouse = loc("iMouse");
		uSampleRate = loc("iSampleRate");
		uChannelRes = loc("iChannelResolution[0]");
		uChannelTime = loc("iChannelTime[0]");
		uDate = loc("iDate");
		uChannelConn = loc("iChannelConnected");
		uChannel[0] = loc("iChannel0");
		uChannel[1] = loc("iChannel1");
		uChannel[2] = loc("iChannel2");
		uChannel[3] = loc("iChannel3");
		uBufferA = loc("iBufferA");
		uFeedback = loc("iFeedback");
		uImage = loc("iImage");
		uParamArr = loc("iParam[0]");
		for (int i = 0; i < 8; ++i) uParamSingle[i] = loc(("uParam" + std::to_string(i)).c_str());
		uSpeed = loc("uSpeed");
		uReset = loc("uReset");
		uHasBufferA = loc("uHasBufferA");
		uSoundOffset = loc("uSoundSampleOffset");
		uSoundTimeOffset = loc("uSoundTimeOffset");
		uProbeSource = loc("uProbeSource");
	}
};

struct ScopedPixelPack {
	PackBinding binding;
	explicit ScopedPixelPack(GLuint pbo) : binding(pbo) {
		glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
		glPixelStorei(GL_PACK_SWAP_BYTES, GL_FALSE);
		glPixelStorei(GL_PACK_LSB_FIRST, GL_FALSE);
		glPixelStorei(GL_PACK_ROW_LENGTH, 0);
		glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
		glPixelStorei(GL_PACK_SKIP_ROWS, 0);
		glPixelStorei(GL_PACK_ALIGNMENT, 4);
	}
	~ScopedPixelPack() { glPopClientAttrib(); }
};

struct ShaderCultState : SampledState {
	static constexpr int outputCount = 2; // 0 = OUT (Image), 1 = BUF A (Buffer A)
	bool accepts(int port) const { return port >= 0 && port < 4; }

	ShaderCultProgram imageProg, bufAProg, cvProg, soundProg;
	RenderTarget bufATarget[2];
	RenderTarget imgTarget[2];
	RenderTarget cvTarget;
	RenderTarget soundTarget;
	GrayExpansion bypassExpansion;
	GLuint blackTex = 0;
	GLuint cvPbo[2]{0, 0};
	int cvPboWrite = 0;
	bool cvPboPrimed = false;
	float soundReadBuf[1024 * 4]{};

	int bufAFront = 0;
	int imgFront = 0;
	bool hasBufAHistory = false;
	bool hasImgHistory = false;
	bool pendingVideoDocSync = false;
	uint64_t seenDocRev = 0;
	unsigned seenReset = 0;
	unsigned seenSoundReset = 0;
	int frameCounter = 0;
	double lastRenderTime = std::numeric_limits<double>::quiet_NaN();
	double lastShaderTime = 0.0;
	double lastVideoRenderWallTime = -1.0;
	uint64_t soundSampleCursor = 0;
	ShaderCultDoc cachedDoc;
	Frame cachedOut{}, cachedBufA{};

	~ShaderCultState() override {
		if (glfwGetCurrentContext()) releaseState();
	}

	void ensureCvPbos() {
		if ((cvPbo[0] && cvPbo[1]) || !(GLEW_VERSION_2_1 || GLEW_ARB_pixel_buffer_object)) return;
		if (cvPbo[0] || cvPbo[1]) {
			glDeleteBuffers(2, cvPbo);
			cvPbo[0] = cvPbo[1] = 0;
		}
		glGenBuffers(2, cvPbo);
		if (!cvPbo[0] || !cvPbo[1]) {
			glDeleteBuffers(2, cvPbo);
			cvPbo[0] = cvPbo[1] = 0;
			return;
		}
		PackBinding bind(0);
		for (int i = 0; i < 2; ++i) {
			glBindBuffer(GL_PIXEL_PACK_BUFFER, cvPbo[i]);
			glBufferData(GL_PIXEL_PACK_BUFFER, kShaderCultMaxCvOuts * 4 * sizeof(float), nullptr, GL_STREAM_READ);
		}
	}

	void ensureBlackTexture() {
		if (blackTex) return;
		glGenTextures(1, &blackTex);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, blackTex);
		const uint8_t px[4] = {0, 0, 0, 255};
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
	}

	void clearTarget(RenderTarget& rt) {
		if (!rt.fbo) return;
		glBindFramebuffer(GL_FRAMEBUFFER, rt.fbo);
		glViewport(0, 0, rt.texture.size.width, rt.texture.size.height);
		glClearColor(0.f, 0.f, 0.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
	}

	void resetVideo() override {
		hasBufAHistory = false;
		hasImgHistory = false;
		cvPboPrimed = false;
		frameCounter = 0;
		lastRenderTime = std::numeric_limits<double>::quiet_NaN();
		lastShaderTime = 0.0;
		soundSampleCursor = 0;
	}

	void releaseState() override {
		imageProg.release();
		bufAProg.release();
		cvProg.release();
		soundProg.release();
		for (auto& t : bufATarget) t.release();
		for (auto& t : imgTarget) t.release();
		cvTarget.release();
		soundTarget.release();
		bypassExpansion.expand.reset();
		if (cvPbo[0] || cvPbo[1]) { glDeleteBuffers(2, cvPbo); cvPbo[0] = cvPbo[1] = 0; }
		if (blackTex) { glDeleteTextures(1, &blackTex); blackTex = 0; }
		cachedOut = {};
		cachedBufA = {};
		pendingVideoDocSync = false;
		seenDocRev = 0;
		resetVideo();
	}

	void bindCommonUniforms(const ShaderCultProgram& p, Size res, float sTime, float dt, int frame,
		const float params40[kShaderCultTotalParams], float speed, float sampleRate, bool isReset, bool hasBufA,
		const Texture channels[4], const int chanConn[4], Texture bufATex, Texture fbTex, Texture imgTex,
		int soundOffset, float soundTimeOffset, int probeSource) {
		if (p.uResolution >= 0) glUniform3f(p.uResolution, float(res.width), float(res.height), 1.f);
		if (p.uTime >= 0) glUniform1f(p.uTime, sTime);
		if (p.uTimeDelta >= 0) glUniform1f(p.uTimeDelta, dt);
		if (p.uFrame >= 0) glUniform1i(p.uFrame, frame);
		if (p.uMouse >= 0) glUniform4f(p.uMouse, 0.f, 0.f, 0.f, 0.f);
		if (p.uSampleRate >= 0) glUniform1f(p.uSampleRate, sampleRate);
		if (p.uChannelConn >= 0) glUniform4f(p.uChannelConn, float(chanConn[0]), float(chanConn[1]), float(chanConn[2]), float(chanConn[3]));
		if (p.uChannelRes >= 0) {
			float cres[12]{};
			for (int i = 0; i < 4; ++i) {
				cres[i * 3 + 0] = float(channels[i].id ? channels[i].size.width : 1);
				cres[i * 3 + 1] = float(channels[i].id ? channels[i].size.height : 1);
				cres[i * 3 + 2] = 1.f;
			}
			glUniform3fv(p.uChannelRes, 4, cres);
		}
		if (p.uChannelTime >= 0) {
			const float ctime[4] = {sTime, sTime, sTime, sTime};
			glUniform1fv(p.uChannelTime, 4, ctime);
		}
		if (p.uDate >= 0) glUniform4f(p.uDate, 2026.f, 1.f, 1.f, sTime);
		if (p.uParamArr >= 0) glUniform1fv(p.uParamArr, kShaderCultTotalParams, params40);
		for (int i = 0; i < 8; ++i)
			if (p.uParamSingle[i] >= 0) glUniform1f(p.uParamSingle[i], params40[i]);
		if (p.uSpeed >= 0) glUniform1f(p.uSpeed, speed);
		if (p.uReset >= 0) glUniform1i(p.uReset, isReset ? 1 : 0);
		if (p.uHasBufferA >= 0) glUniform1i(p.uHasBufferA, hasBufA ? 1 : 0);
		if (p.uSoundOffset >= 0) glUniform1i(p.uSoundOffset, soundOffset);
		if (p.uSoundTimeOffset >= 0) glUniform1f(p.uSoundTimeOffset, soundTimeOffset);
		if (p.uProbeSource >= 0) glUniform1i(p.uProbeSource, probeSource);

		auto bindTex = [&](GLint loc, int unit, GLuint texId) {
			if (loc < 0) return;
			glActiveTexture(GL_TEXTURE0 + unit);
			glBindTexture(GL_TEXTURE_2D, texId ? texId : blackTex);
			glUniform1i(loc, unit);
		};
		for (int i = 0; i < 4; ++i) bindTex(p.uChannel[i], i, channels[i].id);
		bindTex(p.uBufferA, 4, bufATex.id);
		bindTex(p.uFeedback, 5, fbTex.id);
		bindTex(p.uImage, 6, imgTex.id);
	}

	bool syncShaders(ShaderCult& m) {
		const uint64_t rev = m.docRevision.load(std::memory_order_acquire);
		if (rev != seenDocRev) {
			cachedDoc = m.getDoc();
			seenDocRev = rev;
			pendingVideoDocSync = true;
			imageProg.compileIfChanged(cachedDoc.imageCode, ShaderCultProgram::Kind::Image);
			if (cachedDoc.bufferAEnabled && !cachedDoc.bufferACode.empty())
				bufAProg.compileIfChanged(cachedDoc.bufferACode, ShaderCultProgram::Kind::BufferA);
			else
				bufAProg.release();
			if (m.cvOutMask.load(std::memory_order_relaxed) != 0 || !cachedDoc.cvCode.empty())
				cvProg.compileIfChanged(cachedDoc.cvCode, ShaderCultProgram::Kind::Cv);
			else
				cvProg.release();
			if (!cachedDoc.soundCode.empty())
				soundProg.compileIfChanged(cachedDoc.soundCode, ShaderCultProgram::Kind::Sound);
			else
				soundProg.release();
			return true;
		}
		return false;
	}

	void publishStatus(ShaderCult& m, double sTime) {
		std::lock_guard<std::mutex> lock(m.statusMutex);
		m.status.imageError = imageProg.lastError;
		m.status.bufferAError = bufAProg.lastError;
		m.status.cvError = cvProg.lastError;
		m.status.soundError = soundProg.lastError;
		m.status.imageOk = imageProg.program != 0 && imageProg.lastError.empty();
		m.status.bufferAOk = bufAProg.program != 0 && bufAProg.lastError.empty();
		m.status.cvOk = cvProg.program != 0 && cvProg.lastError.empty();
		m.status.soundOk = soundProg.program != 0 && soundProg.lastError.empty();
		m.status.frameCount = frameCounter;
		m.status.shaderTime = sTime;
	}

	// Render stereo audio blocks on the GL thread when L/R audio jacks are patched.
	void pumpSound(ShaderCult& m, const Texture channels[4], const int chanConn[4]) {
		if (!m.soundConnected.load(std::memory_order_relaxed) || m.isBypassed() || m.frozen.load(std::memory_order_relaxed))
			return;
		if (m.audioRing.isClearPending()) return;
		const unsigned rstRev = m.resets.load(std::memory_order_relaxed);
		if (rstRev != seenSoundReset) {
			seenSoundReset = rstRev;
			soundSampleCursor = 0;
		}
		const bool docChanged = syncShaders(m);
		if (cachedDoc.soundCode.empty()) {
			if (docChanged) publishStatus(m, m.shaderTime.load(std::memory_order_relaxed));
			return;
		}
		const bool ok = soundProg.compileIfChanged(cachedDoc.soundCode, ShaderCultProgram::Kind::Sound) && soundProg.program != 0;
		if (docChanged || !ok) {
			publishStatus(m, m.shaderTime.load(std::memory_order_relaxed));
		}
		if (!ok) return;

		constexpr uint32_t kChunk = 1024;
		const float sr = std::max(1.f, m.sampleRateAtomic.load(std::memory_order_relaxed));
		const uint32_t targetBuffered = std::min<uint32_t>(12288, std::max<uint32_t>(4096, uint32_t(sr * 0.085f)));
		const int maxChunks = std::clamp(int(std::ceil(sr / 12000.f)), 2, 12);
		if (m.audioRing.available() >= targetBuffered || m.audioRing.freeSpace() < kChunk) return;

		ScopedGlState glState;
		ensureBlackTexture();
		if (!soundTarget.resize({int(kChunk), 1}, GL_RGBA32F) && !soundTarget.resize({int(kChunk), 1}, GL_RGBA16F))
			return;

		float params40[kShaderCultTotalParams]{};
		for (int i = 0; i < kShaderCultTotalParams; ++i)
			params40[i] = m.paramValues[i].load(std::memory_order_relaxed);
		const float spd = m.speedValue.load(std::memory_order_relaxed);
		const float sTime = float(m.shaderTime.load(std::memory_order_relaxed));
		const bool hasBufA = cachedDoc.bufferAEnabled && !cachedDoc.bufferACode.empty() && hasBufAHistory;
		Texture bufATex = hasBufA ? bufATarget[bufAFront].texture : Texture{};
		Texture imgTex = hasImgHistory ? imgTarget[imgFront].texture : Texture{};

		int chunks = 0;
		ScopedPixelPack pack(0);
		while (chunks < maxChunks && !m.audioRing.isClearPending() &&
			m.audioRing.available() < targetBuffered && m.audioRing.freeSpace() >= kChunk) {
			glBindFramebuffer(GL_FRAMEBUFFER, soundTarget.fbo);
			glViewport(0, 0, int(kChunk), 1);
			glUseProgram(soundProg.program);
			const int sampOff = int(soundSampleCursor & 0x7FFFFFFFull);
			const float timeOff = float(double(soundSampleCursor) / double(sr));
			bindCommonUniforms(soundProg, {int(kChunk), 1}, sTime, float(kChunk) / sr,
				frameCounter, params40, spd, sr, false, hasBufA,
				channels, chanConn, bufATex, imgTex, imgTex, sampOff, timeOff, cachedDoc.cvProbeSource);
			MapState::fullscreenQuad();
			glReadPixels(0, 0, int(kChunk), 1, GL_RGBA, GL_FLOAT, soundReadBuf);
			m.audioRing.pushStereo(soundReadBuf, kChunk);
			soundSampleCursor += kChunk;
			++chunks;
		}
	}

	Frame renderNode(const RenderContext& context, int output) override {
		auto& m = *static_cast<ShaderCult*>(module);
		if (output < 0 || output >= outputCount) return {};
		if (m.isBypassed()) {
			return output == 0 ? bypassExpansion.forward(readVideo(getInput(ShaderCult::CH0), context), targets[0]) : Frame{};
		}
		if (!context.offline && APP && APP->window) {
			lastVideoRenderWallTime = APP->window->getFrameTime();
		}
		const uint64_t curDocRev = m.docRevision.load(std::memory_order_acquire);
		const unsigned curRstRev = m.resets.load(std::memory_order_relaxed);
		if (lastRenderTime == context.time && cachedOut.texture.id &&
			curDocRev == seenDocRev && !pendingVideoDocSync && curRstRev == seenReset) {
			return output == 0 ? cachedOut : cachedBufA;
		}

		Frame chFrames[4];
		Texture channels[4]{};
		int chanConn[4]{0, 0, 0, 0};
		for (int i = 0; i < 4; ++i) {
			chFrames[i] = readSampledVideo(getInput(ShaderCult::CH0 + i), context);
			if (chFrames[i].error) return chFrames[i];
			channels[i] = chFrames[i].texture;
			chanConn[i] = channels[i].id != 0 ? 1 : 0;
		}

		const Size size = (context.format.size.width > 0 && context.format.size.height > 0) ? context.format.size
			: (channels[0].id ? channels[0].size : Size{1280, 720});

		ScopedGlState glState;
		ensureBlackTexture();
		const bool docChanged = syncShaders(m) || pendingVideoDocSync;

		const bool isReset = std::isnan(lastRenderTime) || context.time < lastRenderTime || curRstRev != seenReset;
		const bool hold = m.frozen.load(std::memory_order_relaxed);
		const double sTime = m.shaderTime.load(std::memory_order_relaxed);
		const float dt = isReset ? (1.f / float(std::max(1.0, context.format.rate.fps())))
			: float(std::clamp(sTime - lastShaderTime, -1.0, 1.0));

		if (isReset) {
			seenReset = curRstRev;
			seenSoundReset = curRstRev;
			frameCounter = 0;
			soundSampleCursor = 0;
			hasBufAHistory = false;
			hasImgHistory = false;
			cvPboPrimed = false;
		}

		float params40[kShaderCultTotalParams]{};
		for (int i = 0; i < kShaderCultTotalParams; ++i)
			params40[i] = m.paramValues[i].load(std::memory_order_relaxed);
		const float spd = m.speedValue.load(std::memory_order_relaxed);
		const float sr = m.sampleRateAtomic.load(std::memory_order_relaxed);

		const bool bufAActive = cachedDoc.bufferAEnabled && !cachedDoc.bufferACode.empty() && bufAProg.program != 0;

		// Pass 1: Buffer A (persistent ping-pong; clear history on reset OR resize to prevent VRAM garbage)
		if (bufAActive) {
			const int nextBuf = 1 - bufAFront;
			const bool bufAResized = bufATarget[bufAFront].texture.size != size || bufATarget[nextBuf].texture.size != size;
			if (!bufATarget[nextBuf].resize(size, GL_RGBA16F))
				return {{}, "Cannot allocate Buffer A target"};
			if (!bufATarget[bufAFront].resize(size, GL_RGBA16F))
				return {{}, "Cannot allocate Buffer A history"};
			if (isReset || !hasBufAHistory || bufAResized) {
				clearTarget(bufATarget[bufAFront]);
				if (bufAResized) hasBufAHistory = false;
			}
			if (!hold || !hasBufAHistory || docChanged) {
				const Texture prevBuf = hasBufAHistory ? bufATarget[bufAFront].texture : Texture{};
				glBindFramebuffer(GL_FRAMEBUFFER, bufATarget[nextBuf].fbo);
				glViewport(0, 0, size.width, size.height);
				glUseProgram(bufAProg.program);
				bindCommonUniforms(bufAProg, size, float(sTime), dt, frameCounter, params40, spd, sr,
					isReset || !hasBufAHistory, true, channels, chanConn, prevBuf, prevBuf, Texture{}, 0, 0.f, cachedDoc.cvProbeSource);
				MapState::fullscreenQuad();
				++stats.passes;
				bufAFront = nextBuf;
				hasBufAHistory = true;
			}
		} else {
			hasBufAHistory = false;
			for (auto& t : bufATarget) t.release();
		}

		// Pass 2: Image (single FBO when imageFeedback is off to save 50% VRAM; ping-pong when feedback is on)
		const int nextImg = cachedDoc.imageFeedback ? (1 - imgFront) : 0;
		const bool imgResized = imgTarget[nextImg].texture.size != size ||
			(cachedDoc.imageFeedback && imgTarget[imgFront].texture.size != size);
		if (!imgTarget[nextImg].resize(size, GL_RGBA16F))
			return {{}, "Cannot allocate Image target"};
		if (cachedDoc.imageFeedback) {
			if (!imgTarget[imgFront].resize(size, GL_RGBA16F))
				return {{}, "Cannot allocate feedback history"};
			if (isReset || !hasImgHistory || imgResized) {
				clearTarget(imgTarget[imgFront]);
				if (imgResized) hasImgHistory = false;
			}
		} else {
			imgTarget[1].release();
			if (imgFront != 0) {
				imgFront = 0;
				hasImgHistory = false;
			}
		}

		if (imageProg.program) {
			if (!hold || !hasImgHistory || docChanged || imgResized) {
				const Texture curBufA = bufAActive ? bufATarget[bufAFront].texture : Texture{};
				const Texture prevImg = (cachedDoc.imageFeedback && hasImgHistory) ? imgTarget[imgFront].texture : Texture{};
				glBindFramebuffer(GL_FRAMEBUFFER, imgTarget[nextImg].fbo);
				glViewport(0, 0, size.width, size.height);
				glUseProgram(imageProg.program);
				bindCommonUniforms(imageProg, size, float(sTime), dt, frameCounter, params40, spd, sr,
					isReset || !hasImgHistory, bufAActive, channels, chanConn, curBufA, prevImg, Texture{}, 0, 0.f, cachedDoc.cvProbeSource);
				MapState::fullscreenQuad();
				++stats.passes;
				imgFront = nextImg;
				hasImgHistory = true;
			}
		} else {
			clearTarget(imgTarget[nextImg]);
			imgFront = nextImg;
			hasImgHistory = true;
		}

		// Pass 3: Optional tiny 32x1 CV Output Pass using 2-slot async PBO readback (zero GPU stall, safe GL pack state)
		if (m.cvOutMask.load(std::memory_order_relaxed) != 0) {
			const Texture curBufA = bufAActive ? bufATarget[bufAFront].texture : Texture{};
			const Texture curImg = imgTarget[imgFront].texture;
			runCvPass(m, float(sTime), dt, sr, spd, params40, isReset, bufAActive, channels, chanConn, curBufA, curImg);
		} else {
			cvPboPrimed = false;
		}

		// Pass 4: Optional Sound ring refill (live only; offline Recorder uses recorded audio)
		if (!context.offline && m.soundConnected.load(std::memory_order_relaxed)) {
			pumpSound(m, channels, chanConn);
		}

		pendingVideoDocSync = false;
		lastRenderTime = context.time;
		lastShaderTime = sTime;
		if (!hold) ++frameCounter;
		publishStatus(m, sTime);

		cachedOut = {imgTarget[imgFront].texture, nullptr, contentVersion()};
		cachedBufA = bufAActive
			? Frame{bufATarget[bufAFront].texture, nullptr, contentVersion()}
			: Frame{};
		return output == 0 ? cachedOut : cachedBufA;
	}

	void runCvPass(ShaderCult& m, float sTime, float dt, float sr, float spd,
		const float params40[kShaderCultTotalParams], bool isReset, bool bufAActive,
		const Texture channels[4], const int chanConn[4], Texture curBufA, Texture curImg) {
		if (cvProg.compileIfChanged(cachedDoc.cvCode, ShaderCultProgram::Kind::Cv) && cvProg.program &&
			(cvTarget.resize({kShaderCultMaxCvOuts, 1}, GL_RGBA32F) || cvTarget.resize({kShaderCultMaxCvOuts, 1}, GL_RGBA16F))) {
			glBindFramebuffer(GL_FRAMEBUFFER, cvTarget.fbo);
			glViewport(0, 0, kShaderCultMaxCvOuts, 1);
			glUseProgram(cvProg.program);
			bindCommonUniforms(cvProg, {kShaderCultMaxCvOuts, 1}, sTime, dt, frameCounter, params40, spd, sr,
				isReset, bufAActive, channels, chanConn, curBufA, curImg, curImg, 0, 0.f, cachedDoc.cvProbeSource);
			MapState::fullscreenQuad();

			ensureCvPbos();
			if (cvPbo[0] && cvPbo[1]) {
				ScopedPixelPack pack(cvPbo[cvPboWrite]);
				glReadPixels(0, 0, kShaderCultMaxCvOuts, 1, GL_RGBA, GL_FLOAT, nullptr);
				if (cvPboPrimed) {
					glBindBuffer(GL_PIXEL_PACK_BUFFER, cvPbo[1 - cvPboWrite]);
					const auto* mapped = static_cast<const float*>(glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY));
					if (mapped) {
						for (int i = 0; i < kShaderCultMaxCvOuts; ++i) {
							float v = mapped[i * 4];
							if (!std::isfinite(v)) v = 0.f;
							m.cvOutputValues[i].store(v, std::memory_order_relaxed);
						}
						glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
					}
				}
				cvPboWrite = 1 - cvPboWrite;
				cvPboPrimed = true;
			} else {
				ScopedPixelPack pack(0);
				float readCv[kShaderCultMaxCvOuts * 4]{};
				glReadPixels(0, 0, kShaderCultMaxCvOuts, 1, GL_RGBA, GL_FLOAT, readCv);
				for (int i = 0; i < kShaderCultMaxCvOuts; ++i) {
					float v = readCv[i * 4];
					if (!std::isfinite(v)) v = 0.f;
					m.cvOutputValues[i].store(v, std::memory_order_relaxed);
				}
			}
		}
	}

	// Drive ShaderCultCV outputs when no Monitor/video consumer calls renderNode().
	void pumpHeadlessCv(ShaderCult& m) {
		if (m.isBypassed() || m.cvOutMask.load(std::memory_order_relaxed) == 0) {
			cvPboPrimed = false;
			return;
		}
		ScopedGlState glState;
		ensureBlackTexture();
		const bool docChanged = syncShaders(m);
		const unsigned curRstRev = m.resets.load(std::memory_order_relaxed);
		const bool isReset = curRstRev != seenReset;
		const bool hold = m.frozen.load(std::memory_order_relaxed);
		const double sTime = m.shaderTime.load(std::memory_order_relaxed);
		const float dt = isReset ? (1.f / 60.f) : float(std::clamp(sTime - lastShaderTime, -1.0, 1.0));
		if (isReset) {
			seenReset = curRstRev;
			seenSoundReset = curRstRev;
			frameCounter = 0;
			soundSampleCursor = 0;
			hasBufAHistory = false;
			hasImgHistory = false;
			cvPboPrimed = false;
		}

		float params40[kShaderCultTotalParams]{};
		for (int i = 0; i < kShaderCultTotalParams; ++i)
			params40[i] = m.paramValues[i].load(std::memory_order_relaxed);
		const float spd = m.speedValue.load(std::memory_order_relaxed);
		const float sr = m.sampleRateAtomic.load(std::memory_order_relaxed);
		const Texture emptyCh[4]{};
		const int emptyConn[4]{0, 0, 0, 0};

		const bool needsImage = cachedDoc.cvCode.empty() ||
			cachedDoc.cvCode.find("iImage") != std::string::npos ||
			cachedDoc.cvCode.find("iBufferA") != std::string::npos;
		bool bufAActive = false;
		Texture curBufA{};
		Texture curImg{};
		if (needsImage) {
			const Size size{160, 90};
			bufAActive = cachedDoc.bufferAEnabled && !cachedDoc.bufferACode.empty() && bufAProg.program != 0;
			if (bufAActive) {
				const int nextBuf = 1 - bufAFront;
				const bool resized = bufATarget[0].texture.size != size || bufATarget[1].texture.size != size;
				if (bufATarget[0].resize(size, GL_RGBA16F) && bufATarget[1].resize(size, GL_RGBA16F)) {
					if (isReset || !hasBufAHistory || resized) {
						clearTarget(bufATarget[bufAFront]);
						if (resized) hasBufAHistory = false;
					}
					if (!hold || !hasBufAHistory || docChanged || resized) {
						const Texture prevBuf = hasBufAHistory ? bufATarget[bufAFront].texture : Texture{};
						glBindFramebuffer(GL_FRAMEBUFFER, bufATarget[nextBuf].fbo);
						glViewport(0, 0, size.width, size.height);
						glUseProgram(bufAProg.program);
						bindCommonUniforms(bufAProg, size, float(sTime), dt, frameCounter, params40, spd, sr,
							isReset || !hasBufAHistory, true, emptyCh, emptyConn, prevBuf, prevBuf, Texture{}, 0, 0.f, cachedDoc.cvProbeSource);
						MapState::fullscreenQuad();
						bufAFront = nextBuf;
						hasBufAHistory = true;
					}
					curBufA = bufATarget[bufAFront].texture;
				}
			}
			const int nextImg = cachedDoc.imageFeedback ? (1 - imgFront) : 0;
			const bool imgResized = imgTarget[nextImg].texture.size != size ||
				(cachedDoc.imageFeedback && imgTarget[imgFront].texture.size != size);
			if (imgTarget[nextImg].resize(size, GL_RGBA16F) &&
				(!cachedDoc.imageFeedback || imgTarget[imgFront].resize(size, GL_RGBA16F))) {
				if (cachedDoc.imageFeedback && (isReset || !hasImgHistory || imgResized)) {
					clearTarget(imgTarget[imgFront]);
					if (imgResized) hasImgHistory = false;
				} else if (!cachedDoc.imageFeedback) {
					imgTarget[1].release();
					if (imgFront != 0) { imgFront = 0; hasImgHistory = false; }
				}
				if (imageProg.program && (!hold || !hasImgHistory || docChanged || imgResized)) {
					const Texture prevImg = (cachedDoc.imageFeedback && hasImgHistory) ? imgTarget[imgFront].texture : Texture{};
					glBindFramebuffer(GL_FRAMEBUFFER, imgTarget[nextImg].fbo);
					glViewport(0, 0, size.width, size.height);
					glUseProgram(imageProg.program);
					bindCommonUniforms(imageProg, size, float(sTime), dt, frameCounter, params40, spd, sr,
						isReset || !hasImgHistory, bufAActive, emptyCh, emptyConn, curBufA, prevImg, Texture{}, 0, 0.f, cachedDoc.cvProbeSource);
					MapState::fullscreenQuad();
					imgFront = nextImg;
					hasImgHistory = true;
				}
				curImg = imgTarget[imgFront].texture;
			}
		} else {
			bufAActive = cachedDoc.bufferAEnabled && !cachedDoc.bufferACode.empty() && hasBufAHistory;
			if (bufAActive) curBufA = bufATarget[bufAFront].texture;
			if (hasImgHistory) curImg = imgTarget[imgFront].texture;
		}

		runCvPass(m, float(sTime), dt, sr, spd, params40, isReset, bufAActive, emptyCh, emptyConn, curBufA, curImg);
		lastShaderTime = sTime;
		if (!hold) ++frameCounter;
		publishStatus(m, sTime);
	}
};

// Monospace GLSL code editor overlay with Image / Buffer A / CV / Sound tabs & line-number gutter.
struct ShaderCodeField : ui::TextField {
	struct Row { int start, end, lineNum; bool continuation; };
	std::vector<Row> rows;
	int scrollFirst = 0;
	int visibleRows = 1;
	static constexpr float kPitch = 16.5f;
	static constexpr float kGutter = 36.f;
	int lastCursor = -1;
	float lastWidth = 0.f;
	float lastHeight = 0.f;
	std::string prevText;
	std::vector<std::vector<std::pair<float, int>>> stops;
	std::vector<NVGglyphPosition> glyphScratch;
	std::shared_ptr<window::Font> monoFont;
	std::function<void()> onApplyShortcut;

	int scrollLimit() const { return std::max(0, int(rows.size()) - visibleRows); }
	void setScroll(int v) { scrollFirst = std::clamp(v, 0, scrollLimit()); }

	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS || e.action == GLFW_REPEAT) {
			if (e.key == GLFW_KEY_TAB && (e.mods & RACK_MOD_MASK) == 0) {
				insertText("    ");
				e.consume(this);
				return;
			}
			if ((e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER) && (e.mods & RACK_MOD_MASK) == RACK_MOD_CTRL) {
				if (onApplyShortcut) onApplyShortcut();
				e.consume(this);
				return;
			}
		}
		ui::TextField::onSelectKey(e);
	}

	void reflow(NVGcontext* vg) {
		rows.clear();
		const char* base = text.c_str();
		const int sz = int(text.size());
		const float maxW = std::max(60.f, box.size.x - kGutter - 18.f);
		int lineNo = 1;
		for (int pos = 0; pos <= sz;) {
			auto nl = text.find('\n', pos);
			int end = nl == std::string::npos ? sz : int(nl);
			if (pos == end) {
				rows.push_back({pos, pos, lineNo, false});
			} else {
				bool cont = false;
				while (pos < end) {
					NVGtextRow r;
					int next = end;
					if (nvgTextBreakLines(vg, base + pos, base + end, maxW, &r, 1) && r.next > base + pos)
						next = int(r.next - base);
					rows.push_back({pos, next, lineNo, cont});
					pos = next;
					cont = true;
				}
			}
			++lineNo;
			if (nl == std::string::npos) break;
			pos = end + 1;
		}
		prevText = text;
		lastWidth = box.size.x;
	}

	int getTextPosition(math::Vec pos) override {
		if (stops.empty()) return 0;
		const int idx = std::clamp(int((pos.y - 6.f) / kPitch), 0, int(stops.size()) - 1);
		const auto& row = stops[idx];
		for (size_t i = 1; i < row.size(); ++i)
			if (pos.x < (row[i - 1].first + row[i].first) * 0.5f) return row[i - 1].second;
		return row.back().second;
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		nvgSave(vg);
		nvgIntersectScissor(vg, 0, 0, box.size.x, box.size.y);

		// Background & line-number gutter
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0, 0, box.size.x, box.size.y, 4.f);
		nvgFillColor(vg, rgb(0x121214));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRect(vg, 0, 0, kGutter, box.size.y);
		nvgFillColor(vg, rgb(0x1a1a1d));
		nvgFill(vg);

		if (!monoFont) monoFont = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		nvgFontFaceId(vg, (monoFont ? monoFont : APP->window->uiFont)->handle);
		nvgFontSize(vg, 12.5f);
		nvgTextLetterSpacing(vg, 0.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);

		const bool changed = rows.empty() || prevText != text || lastWidth != box.size.x;
		if (changed) reflow(vg);
		visibleRows = std::max(1, int((box.size.y - 12.f) / kPitch));
		int active = int(std::upper_bound(rows.begin(), rows.end(), cursor,
			[](int c, const Row& r) { return c < r.start; }) - rows.begin()) - 1;
		active = std::clamp(active, 0, std::max(0, int(rows.size()) - 1));
		if (changed || cursor != lastCursor || lastHeight != box.size.y) {
			setScroll(std::clamp(scrollFirst, active - visibleRows + 1, active));
			lastCursor = cursor;
			lastHeight = box.size.y;
		} else {
			setScroll(scrollFirst);
		}

		stops.clear();
		const char* base = text.c_str();
		const float textX = kGutter + 8.f;
		auto fillRect = [&](float x, float y, float w, NVGcolor col) {
			nvgBeginPath(vg);
			nvgRect(vg, x, y, w, kPitch);
			nvgFillColor(vg, col);
			nvgFill(vg);
		};

		const int endRow = std::min(int(rows.size()), scrollFirst + visibleRows);
		for (int i = scrollFirst; i < endRow; ++i) {
			const auto& row = rows[i];
			const float y = 6.f + (i - scrollFirst) * kPitch;
			if (i == active) fillRect(kGutter, y, box.size.x - kGutter, rgb(0x1d1d21));
			if (!row.continuation) {
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, i == active ? brandRed(true) : rgb(0x6e6e74));
				const std::string ln = std::to_string(row.lineNum);
				nvgText(vg, kGutter - 6.f, y + kPitch * 0.5f, ln.c_str(), nullptr);
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			}

			auto xAt = [&](int pos) {
				pos = std::clamp(pos, row.start, row.end);
				return textX + nvgTextBounds(vg, 0, 0, base + row.start, base + pos, nullptr);
			};

			auto& rowStops = stops.emplace_back();
			const size_t need = size_t(row.end - row.start + 1);
			if (glyphScratch.size() < need) glyphScratch.resize(need);
			int n = nvgTextGlyphPositions(vg, textX, 0, base + row.start, base + row.end, glyphScratch.data(), int(need));
			for (int j = 0; j < n; ++j) rowStops.emplace_back(glyphScratch[j].x, int(glyphScratch[j].str - base));
			rowStops.emplace_back(xAt(row.end), row.end);

			if (selection != cursor) {
				const float a = xAt(std::min(cursor, selection));
				const float b = xAt(std::max(cursor, selection));
				if (b > a) fillRect(a, y, b - a, rgb(0x793342));
			}

			nvgFillColor(vg, rgb(0xeeeeee));
			if (row.start < row.end)
				nvgText(vg, textX, y + kPitch * 0.5f, base + row.start, base + row.end);
			if (i == active && APP->event->getSelectedWidget() == this)
				fillRect(xAt(cursor), y, 1.5f, brandRed(true));
		}

		// Minimal scrollbar on right edge
		const int lim = scrollLimit();
		if (lim > 0) {
			const float trackH = box.size.y - 8.f;
			const float thumbH = std::max(24.f, trackH * float(visibleRows) / float(rows.size()));
			const float thumbY = 4.f + (trackH - thumbH) * float(scrollFirst) / float(lim);
			nvgBeginPath(vg);
			nvgRoundedRect(vg, box.size.x - 8.f, thumbY, 5.f, thumbH, 2.5f);
			nvgFillColor(vg, rgb(0x707076));
			nvgFill(vg);
		}
		nvgRestore(vg);
	}
};

struct ShaderCultEditor : ui::MenuOverlay {
	struct Card : widget::OpaqueWidget {
		ShaderCultEditor* owner = nullptr;
		void onHoverScroll(const HoverScrollEvent& e) override {
			if (owner && owner->handleScroll(e)) e.consume(this);
			else OpaqueWidget::onHoverScroll(e);
		}
		void draw(const DrawArgs& args) override {
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 6.f);
			nvgFillColor(args.vg, rgb(0x232326));
			nvgFill(args.vg);
			OpaqueWidget::draw(args);
			if (owner) owner->drawHeaderAndStatus(args.vg);
		}
	};

	int64_t moduleId = -1;
	ShaderCultDoc draft;
	bool fileImported = false;
	bool filePathEdited = false;
	std::function<void(const std::string&)> onExportedFile;
	int activeTab = 0; // 0=Image, 1=Buffer A, 2=CV, 3=Sound
	float wheel = 0.f;
	bool focusField = true;
	std::string infoMsg;

	widget::ZoomWidget* viewport = new widget::ZoomWidget;
	Card* card = new Card;
	ShaderCodeField* field = new ShaderCodeField;
	Choice* tabBtns[4]{};
	Choice* btnCancel = nullptr;
	Choice* btnApply = nullptr;
	Choice* btnApplyClose = nullptr;
	Choice* btnLoadFile = nullptr;
	Choice* btnSaveFile = nullptr;

	static Choice* makeBtn(widget::Widget* parent, math::Rect r, std::function<std::string()> label, std::function<void()> fn) {
		auto* b = new Choice;
		b->box = r;
		b->label = std::move(label);
		b->open = std::move(fn);
		b->menuIndicator = false;
		parent->addChild(b);
		return b;
	}

	std::string& tabCode(int t) {
		return t == 0 ? draft.imageCode : t == 1 ? draft.bufferACode : t == 2 ? draft.cvCode : draft.soundCode;
	}

	void switchTab(int nextTab) {
		if (nextTab == activeTab) return;
		tabCode(activeTab) = field->text;
		activeTab = nextTab;
		field->setText(tabCode(activeTab));
		field->cursor = 0;
		field->selection = 0;
		field->setScroll(0);
		APP->event->setSelectedWidget(field);
	}

	void applyDraft(bool closeAfter) {
		tabCode(activeTab) = field->text;
		if (draft.imageCode.size() > 65536 || draft.bufferACode.size() > 65536 ||
			draft.cvCode.size() > 65536 || draft.soundCode.size() > 65536) {
			infoMsg = "Pass exceeds 64 KiB limit";
			return;
		}
		if (auto* m = sc::findModule<ShaderCult>(moduleId)) {
			// Merge code edits onto latest live doc so concurrent menu/panel toggles aren't clobbered.
			ShaderCultDoc merged = m->getDoc();
			const bool hadBufACode = !merged.bufferACode.empty();
			merged.imageCode = draft.imageCode;
			merged.bufferACode = draft.bufferACode;
			merged.cvCode = draft.cvCode;
			merged.soundCode = draft.soundCode;
			if (fileImported) {
				merged.bufferAEnabled = draft.bufferAEnabled;
				merged.imageFeedback = draft.imageFeedback;
			} else if (!draft.bufferACode.empty() && !hadBufACode) {
				merged.bufferAEnabled = true;
			}
			if (filePathEdited) {
				merged.filePath = draft.filePath;
				merged.name = draft.name;
				if (onExportedFile && !draft.filePath.empty())
					onExportedFile(draft.filePath);
			}
			fileImported = false;
			filePathEdited = false;
			m->editDoc(merged, "edit shader code");
			infoMsg = "Applied (compiling on next render)";
		}
		if (closeAfter) requestDelete();
	}

	bool handleScroll(const HoverScrollEvent& e) {
		if (!e.scrollDelta.y) return false;
		wheel += e.scrollDelta.y;
		int delta = int(wheel / ShaderCodeField::kPitch);
		wheel -= delta * ShaderCodeField::kPitch;
		field->setScroll(field->scrollFirst - delta);
		return true;
	}

	void drawHeaderAndStatus(NVGcontext* vg) {
		static constexpr const char* hints[4] = {
			"Image: void mainImage(out vec4 fragColor, in vec2 fragCoord) · iChannel0..3, iBufferA, iFeedback, iParam[0..39]",
			"Buffer A: persistent 16F ping-pong pass · reads previous frame via iBufferA · feeds Image & BUF A out",
			"CV Pass (optional): float mainCV(int ch) -> 0..31 for Shader Cult CV outputs · leave empty for auto-probe",
			"Sound Pass (optional): vec2 mainSound(int samp, float time) -> stereo L/R audio (±5 V, 48 kHz)"
		};
		nvgSave(vg);
		nvgIntersectScissor(vg, 12.f, 0.f, std::max(0.f, card->box.size.x - 24.f), card->box.size.y);
		drawText(vg, {14.f, 44.f}, hints[activeTab], 10.f, NVG_ALIGN_LEFT, rgb(0xb0b0b6));

		// Live compiler error / status bar above bottom buttons
		std::string statusLine = infoMsg;
		bool isErr = false;
		if (auto* m = sc::findModule<ShaderCult>(moduleId)) {
			std::lock_guard<std::mutex> lock(m->statusMutex);
			const std::string& err = activeTab == 0 ? m->status.imageError
				: activeTab == 1 ? m->status.bufferAError
				: activeTab == 2 ? m->status.cvError : m->status.soundError;
			if (!err.empty()) {
				statusLine = "GLSL Error: " + err;
				isErr = true;
			} else if (statusLine.empty()) {
				statusLine = "OK · Ctrl+Enter to apply";
			}
		}
		drawText(vg, {14.f, card->box.size.y - 47.f}, statusLine, 10.5f, NVG_ALIGN_LEFT,
			isErr ? brandRed(true) : rgb(0x8be2b8), "ShareTechMono-Regular.ttf");
		nvgRestore(vg);
	}

	void arrange(float w, float h) {
		const float tabW = 104.f;
		for (int i = 0; i < 4; ++i) tabBtns[i]->box = {{12.f + i * (tabW + 6.f), 10.f}, {tabW, 22.f}};
		btnLoadFile->box = {{w - 208.f, 10.f}, {94.f, 22.f}};
		btnSaveFile->box = {{w - 108.f, 10.f}, {96.f, 22.f}};
		field->box = {{12.f, 56.f}, {w - 24.f, h - 114.f}};
		btnCancel->box = {{12.f, h - 34.f}, {84.f, 24.f}};
		btnApply->box = {{w - 224.f, h - 34.f}, {100.f, 24.f}};
		btnApplyClose->box = {{w - 118.f, h - 34.f}, {106.f, 24.f}};
	}

	explicit ShaderCultEditor(ShaderCult* m, std::function<void(const std::string&)> onExported = {})
		: moduleId(m->id), draft(m->getDoc()), onExportedFile(std::move(onExported)) {
		card->owner = this;
		card->box.size = {720.f, 460.f};
		addChild(viewport);
		viewport->addChild(card);

		static constexpr const char* tabNames[4] = {"Image", "Buffer A", "CV", "Sound"};
		for (int i = 0; i < 4; ++i) {
			tabBtns[i] = makeBtn(card, {{0, 0}, {100, 22}}, [this, i] {
				std::string s = tabNames[i];
				if (i == activeTab) s = "• " + s;
				else if (i > 0 && !tabCode(i).empty()) s += " *";
				return s;
			}, [this, i] { switchTab(i); });
		}

		btnLoadFile = makeBtn(card, {{0, 0}, {94, 22}}, [] { return "Import .glsl"; }, [this] {
			auto* filters = osdialog_filters_parse("GLSL Shader:glsl,frag,fs,txt");
			char* path = osdialog_file(OSDIALOG_OPEN, nullptr, nullptr, filters);
			osdialog_filters_free(filters);
			if (!path) return;
			std::string p(path);
			std::free(path);
			std::string err;
			ShaderCultDoc next = draft;
			if (readShaderCultFileBounded(p, next, err)) {
				next.filePath = p;
				next.name = std::filesystem::u8path(p).stem().u8string();
				draft = std::move(next);
				fileImported = true;
				filePathEdited = true;
				field->setText(tabCode(activeTab));
				field->cursor = 0;
				field->selection = 0;
				field->setScroll(0);
				infoMsg = "Loaded & linked: " + std::filesystem::u8path(p).filename().u8string();
			} else {
				infoMsg = err;
			}
		});

		btnSaveFile = makeBtn(card, {{0, 0}, {96, 22}}, [] { return "Export .glsl"; }, [this] {
			auto* filters = osdialog_filters_parse("GLSL Shader:glsl,frag");
			char* path = osdialog_file(OSDIALOG_SAVE, nullptr, "shader.glsl", filters);
			osdialog_filters_free(filters);
			if (!path) return;
			std::string p(path);
			std::free(path);
			tabCode(activeTab) = field->text;
			std::ofstream f(std::filesystem::u8path(p), std::ios::binary);
			const std::string out = serializeShaderCultFile(draft);
			f.write(out.data(), std::streamsize(out.size()));
			f.flush();
			f.close();
			if (!f.fail()) {
				draft.filePath = p;
				draft.name = std::filesystem::u8path(p).stem().u8string();
				filePathEdited = true;
				infoMsg = "Exported (click Apply to link)";
			} else {
				infoMsg = "Export failed";
			}
		});

		field->multiline = true;
		field->onApplyShortcut = [this] { applyDraft(false); };
		field->setText(draft.imageCode);
		field->cursor = 0;
		field->selection = 0;
		card->addChild(field);

		btnCancel = makeBtn(card, {{0, 0}, {84, 24}}, [] { return "Close"; }, [this] { requestDelete(); });
		btnApply = makeBtn(card, {{0, 0}, {100, 24}}, [] { return "Compile"; }, [this] { applyDraft(false); });
		btnApplyClose = makeBtn(card, {{0, 0}, {106, 24}}, [] { return "Apply & Close"; }, [this] { applyDraft(true); });
	}

	void fit(math::Vec available) {
		if (available.x <= 0.f || available.y <= 0.f) return;
		float zoom = std::clamp(available.x / 1180.f, 1.15f, 1.85f);
		zoom = std::min({zoom, available.x * 0.94f / 640.f, available.y * 0.92f / 360.f});
		const float w = std::floor(available.x * 0.94f / zoom + 0.001f);
		const float h = std::floor(available.y * 0.92f / zoom + 0.001f);
		viewport->setZoom(zoom);
		card->box.size = {w, h};
		viewport->box.size = card->box.size.mult(zoom);
		viewport->box.pos = available.minus(viewport->box.size).mult(0.5f).round();
		arrange(w, h);
	}

	void step() override {
		ui::MenuOverlay::step();
		fit(box.size);
		if (focusField) {
			APP->event->setSelectedWidget(field);
			focusField = false;
		}
	}
};

struct ShaderCultPanel : EvaluationPanel<VideoNode, ShaderCultState> {
	double nextFilePoll = 0.0;
	std::filesystem::file_time_type lastFileWrite{};
	std::string watchedPath;
	bool hasWatchedTime = false;
	bool watchedFileMissing = false;

	struct MomentaryRoundButton : app::Switch {
		MomentaryRoundButton() {
			momentary = true;
			box.size = Vec(24, 24);
		}
		void draw(const DrawArgs& args) override {
			auto* vg = args.vg;
			const bool lit = getParamQuantity() && getParamQuantity()->getValue() > 0.5f;
			nvgBeginPath(vg);
			nvgCircle(vg, 12, 12, 10.5f);
			nvgFillPaint(vg, nvgLinearGradient(vg, 0, 1, 0, 23, themed(0xd5d5d4, 0x535354), themed(0xacacad, 0x262626)));
			nvgFill(vg);
			nvgStrokeColor(vg, themed(0x747474, 0x151515));
			nvgStrokeWidth(vg, .75f);
			nvgStroke(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, 12, 12, 3.2f);
			nvgFillColor(vg, lit ? brandRed() : themed(0x777777, 0x909090));
			nvgFill(vg);
		}
	};

	struct StatusDisplay : widget::TransparentWidget {
		ShaderCult* source = nullptr;
		StatusDisplay(Vec pos, Vec size, ShaderCult* m) : source(m) { box = {pos, size}; }
		void draw(const DrawArgs& args) override {
			auto* vg = args.vg;
			nvgSave(vg);
			nvgIntersectScissor(vg, 0, 0, box.size.x, box.size.y);
			std::string title = "Signal Plasma";
			std::string sub = "OK · 1-Pass";
			bool hasErr = false;
			bool watching = false;
			std::string badges;
			if (source) {
				title = source->getDisplayName();
				if (title.empty()) title = "Custom Shader";
				watching = source->hasFilePathAtomic.load(std::memory_order_relaxed);
				const int banks = source->expanderBanks.load(std::memory_order_relaxed);
				if (source->bufferAEnabledAtomic.load(std::memory_order_relaxed)) badges += "2-PASS ";
				if (source->imageFeedbackAtomic.load(std::memory_order_relaxed)) badges += "FB ";
				if (banks > 0) badges += string::f("+%d CV ", banks * 8);
				if (source->hasCustomSoundAtomic.load(std::memory_order_relaxed)) badges += "SND";

				std::lock_guard<std::mutex> lock(source->statusMutex);
				if (!source->status.imageError.empty()) {
					sub = "IMG: " + source->status.imageError;
					hasErr = true;
				} else if (!source->status.bufferAError.empty()) {
					sub = "BUFA: " + source->status.bufferAError;
					hasErr = true;
				} else if (!source->status.cvError.empty()) {
					sub = "CV: " + source->status.cvError;
					hasErr = true;
				} else if (!source->status.soundError.empty()) {
					sub = "SND: " + source->status.soundError;
					hasErr = true;
				} else if (!source->status.fileError.empty()) {
					sub = source->status.fileError;
					hasErr = true;
				} else {
					sub = string::f("OK · t=%.1fs · F=%d", source->status.shaderTime, source->status.frameCount);
				}
			}

			drawText(vg, {8.f, 10.5f}, title, 10.f, NVG_ALIGN_LEFT, rgb(0xf4f3ef), "Nunito-Bold.ttf");
			if (!badges.empty()) {
				drawText(vg, {box.size.x - (watching ? 20.f : 8.f), 10.5f}, badges, 8.f, NVG_ALIGN_RIGHT,
					brandRed(true), "ShareTechMono-Regular.ttf");
			}
			if (watching) {
				nvgBeginPath(vg);
				nvgCircle(vg, box.size.x - 10.f, 10.5f, 3.2f);
				nvgFillColor(vg, rgb(0x20e6c1));
				nvgFill(vg);
			}
			drawText(vg, {8.f, 24.5f}, sub, 8.8f, NVG_ALIGN_LEFT,
				hasErr ? brandRed(true) : rgb(0xa8e0c4), "ShareTechMono-Regular.ttf");
			nvgRestore(vg);
		}
	};

	struct CenterBadge : widget::TransparentWidget {
		ShaderCult* source = nullptr;
		CenterBadge(Vec pos, Vec size, ShaderCult* m) : source(m) { box = {pos, size}; }
		void draw(const DrawArgs& args) override {
			auto* vg = args.vg;
			const int banks = source ? source->expanderBanks.load(std::memory_order_relaxed) : 0;
			const bool snd = source && source->soundConnected.load(std::memory_order_relaxed);
			const bool bufA = source && source->bufferAEnabledAtomic.load(std::memory_order_relaxed);
			drawText(vg, {box.size.x * 0.5f, 15.f}, bufA ? "2-PASS" : "1-PASS", 8.5f, NVG_ALIGN_CENTER,
				bufA ? brandRed(true) : rgb(0xd0d0d4), "ShareTechMono-Regular.ttf");
			const std::string line2 = banks > 0 ? string::f("EXP +%d", banks * 8) : (snd ? "AUDIO" : "GLSL");
			drawText(vg, {box.size.x * 0.5f, 31.f}, line2, 8.f, NVG_ALIGN_CENTER,
				(banks > 0 || snd) ? rgb(0x20e6c1) : rgb(0x88888e), "ShareTechMono-Regular.ttf");
		}
	};

	static Choice* actionButton(Panel& panel, math::Rect r, std::function<std::string()> label,
		std::function<void()> onClick, bool menu = false) {
		auto* b = new Choice;
		b->box = r;
		b->label = std::move(label);
		b->open = std::move(onClick);
		b->menuIndicator = menu;
		panel.addChild(b);
		return b;
	}

	void syncWatchedFile(const std::string& p) {
		watchedPath = p;
		watchedFileMissing = false;
		std::error_code ec;
		lastFileWrite = std::filesystem::last_write_time(std::filesystem::u8path(p), ec);
		hasWatchedTime = !ec;
	}

	void openEditor() {
		auto* m = static_cast<ShaderCult*>(module);
		if (!m || m->id < 0 || APP->scene->getFirstDescendantOfType<ShaderCultEditor>()) return;
		const int64_t id = m->id;
		APP->scene->addChild(new ShaderCultEditor(m, [id](const std::string& exportedPath) {
			if (auto* p = findPanel(id)) p->syncWatchedFile(exportedPath);
		}));
	}

	void linkGlslFile() {
		auto* m = static_cast<ShaderCult*>(module);
		if (!m) return;
		auto* filters = osdialog_filters_parse("GLSL Shader:glsl,frag,fs,txt");
		char* path = osdialog_file(OSDIALOG_OPEN, nullptr, nullptr, filters);
		osdialog_filters_free(filters);
		if (!path) return;
		std::string p(path);
		std::free(path);
		loadFromPath(p, true);
	}

	void exportGlslFile() {
		auto* m = static_cast<ShaderCult*>(module);
		if (!m) return;
		auto* filters = osdialog_filters_parse("GLSL Shader:glsl,frag");
		char* path = osdialog_file(OSDIALOG_SAVE, nullptr, "shader_cult.glsl", filters);
		osdialog_filters_free(filters);
		if (!path) return;
		std::string p(path);
		std::free(path);
		ShaderCultDoc d = m->getDoc();
		std::ofstream f(std::filesystem::u8path(p), std::ios::binary);
		const std::string out = serializeShaderCultFile(d);
		f.write(out.data(), std::streamsize(out.size()));
		if (f.good()) {
			d.filePath = p;
			d.name = std::filesystem::u8path(p).stem().u8string();
			m->editDoc(d, "export shader file");
			syncWatchedFile(p);
		}
	}

	static void toggleBufferA(ShaderCult* mod) {
		if (!mod) return;
		auto d = mod->getDoc();
		d.bufferAEnabled = !d.bufferAEnabled;
		if (d.bufferAEnabled && d.bufferACode.empty()) {
			d.bufferACode =
				"// Buffer A · persistent previous frame via iBufferA\n"
				"void mainImage(out vec4 fragColor, in vec2 fragCoord) {\n"
				"    vec2 uv = fragCoord / iResolution.xy;\n"
				"    vec4 prev = texture(iBufferA, uv) * 0.96;\n"
				"    vec4 src = iChannelConnected.x > 0.5 ? texture(iChannel0, uv) : vec4(0.0);\n"
				"    fragColor = max(prev, src);\n"
				"}\n";
		}
		mod->editDoc(d, "toggle Buffer A");
	}

	void loadFromPath(const std::string& p, bool pushUndo) {
		auto* m = static_cast<ShaderCult*>(module);
		if (!m || p.empty()) return;
		std::error_code ec;
		const auto fpath = std::filesystem::u8path(p);
		const auto mt = std::filesystem::last_write_time(fpath, ec);
		if (ec) {
			watchedFileMissing = true;
			std::lock_guard<std::mutex> lock(m->statusMutex);
			m->status.fileError = "File missing (using embedded source)";
			return;
		}
		// Always record mtime so oversized/unreadable files are not re-read every 250 ms.
		watchedFileMissing = false;
		watchedPath = p;
		lastFileWrite = mt;
		hasWatchedTime = true;

		ShaderCultDoc d = m->getDoc();
		std::string err;
		if (!readShaderCultFileBounded(p, d, err)) {
			std::lock_guard<std::mutex> lock(m->statusMutex);
			m->status.fileError = err;
			return;
		}
		d.filePath = p;
		d.name = fpath.stem().u8string();
		if (pushUndo) m->editDoc(d, "load shader file");
		else m->setDoc(d);
	}

	void openPresetMenu() {
		auto* m = static_cast<ShaderCult*>(module);
		if (!m) return;
		const int64_t id = m->id;
		ui::Menu* menu = createMenu();
		menu->addChild(createMenuLabel("Starter shaders"));
		const auto& presets = shaderCultPresets();
		for (int i = 0; i < int(presets.size()); ++i) {
			menu->addChild(createMenuItem(presets[i].name, presets[i].bufferAEnabled ? "2-Pass" : "",
				[id, i] {
					if (auto* mod = sc::findModule<ShaderCult>(id)) {
						mod->editDoc(shaderCultDocFromPreset(i), "select shader preset");
						mod->triggerReset();
					}
				}));
		}
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Blank Shadertoy template", "", [id] {
			if (auto* mod = sc::findModule<ShaderCult>(id)) {
				ShaderCultDoc d;
				d.name = "Untitled";
				d.imageCode =
					"void mainImage(out vec4 fragColor, in vec2 fragCoord) {\n"
					"    vec2 uv = fragCoord / iResolution.xy;\n"
					"    vec3 col = 0.5 + 0.5 * cos(iTime + uv.xyx + vec3(0.0, 2.0, 4.0));\n"
					"    fragColor = vec4(col, 1.0);\n"
					"}\n";
				mod->editDoc(d, "blank shader");
				mod->triggerReset();
			}
		}));
	}

	static ShaderCultPanel* findPanel(int64_t id) {
		return (APP && APP->scene && APP->scene->rack)
			? dynamic_cast<ShaderCultPanel*>(APP->scene->rack->getModule(id)) : nullptr;
	}

	void openFileMenu() {
		auto* m = static_cast<ShaderCult*>(module);
		if (!m) return;
		const int64_t id = m->id;
		ui::Menu* menu = createMenu();
		const std::string fp = m->getFilePath();
		menu->addChild(createMenuItem("Link .glsl file (hot-reload)\u2026", "", [id] {
			if (auto* p = findPanel(id)) p->linkGlslFile();
		}));
		menu->addChild(createMenuItem("Export & link .glsl\u2026", "", [id] {
			if (auto* p = findPanel(id)) p->exportGlslFile();
		}));
		if (!fp.empty()) {
			menu->addChild(new ui::MenuSeparator);
			menu->addChild(createMenuLabel(std::filesystem::u8path(fp).filename().u8string()));
			menu->addChild(createMenuItem("Reload now", "", [id, fp] {
				if (auto* p = findPanel(id)) p->loadFromPath(fp, false);
			}));
			menu->addChild(createMenuItem("Unlink file (keep embedded code)", "", [id] {
				if (auto* mod = sc::findModule<ShaderCult>(id)) {
					auto nd = mod->getDoc();
					nd.filePath.clear();
					mod->editDoc(nd, "unlink shader file");
				}
			}));
		}
	}

	explicit ShaderCultPanel(ShaderCult* m) : EvaluationPanel(m, 24, "Shader Cult") {
		// Top glass status display (y=44..78)
		addChild(new Section({{inset, 44.f}, {336.f, 34.f}}, Section::Glass));
		addChild(new StatusDisplay({inset, 44.f}, {336.f, 34.f}, m));

		// Action button strip (y=82..102)
		actionButton(*this, {{12.f, 82.f}, {80.f, 20.f}}, [] { return "EDIT"; }, [this] { openEditor(); });
		actionButton(*this, {{97.f, 82.f}, {80.f, 20.f}}, [] { return "PRESET"; }, [this] { openPresetMenu(); }, true);
		actionButton(*this, {{182.f, 82.f}, {80.f, 20.f}}, [m] {
			return (m && m->hasFilePathAtomic.load(std::memory_order_relaxed)) ? "FILE •" : "FILE";
		}, [this] { openFileMenu(); }, true);
		actionButton(*this, {{268.f, 82.f}, {80.f, 20.f}}, [m] {
			return (m && m->bufferAEnabledAtomic.load(std::memory_order_relaxed)) ? "BUF A ON" : "BUF A OFF";
		}, [id = m ? m->id : -1] {
			toggleBufferA(sc::findModule<ShaderCult>(id));
		});

		// Two 5-row CV parameter banks (y=108..278, row pitch 34 px)
		addChild(new Section({{12.f, 108.f}, {164.f, 170.f}}, Section::Controls, 5));
		addChild(new Section({{184.f, 108.f}, {164.f, 170.f}}, Section::Controls, 5));

		auto accentFn = []() -> const sc::AccentSpec& { return sc::kSignalCultRed; };
		constexpr float rowY[5] = {125.f, 159.f, 193.f, 227.f, 261.f};

		// Left bank: P1..P4 + SPEED
		static constexpr const char* leftLabels[5] = {"P1", "P2", "P3", "P4", "SPEED"};
		const int leftParamIds[5] = {ShaderCult::P1, ShaderCult::P2, ShaderCult::P3, ShaderCult::P4, ShaderCult::SPEED};
		const int leftCvInIds[5] = {ShaderCult::P1_IN, ShaderCult::P2_IN, ShaderCult::P3_IN, ShaderCult::P4_IN, ShaderCult::SPEED_IN};
		for (int r = 0; r < 5; ++r) {
			const int pid = leftParamIds[r];
			addInput(createInputCentered<CvPort>({31.f, rowY[r]}, m, leftCvInIds[r]));
			sc::ui::addCvKnobPair(*this, {62.f, rowY[r]}, m, pid, ShaderCult::P1_CV + pid,
				[m, pid] { return m ? m->knobVisual(pid) : sc::ui::CvKnobVisualState{}; }, accentFn);
			addChild(new Caption({84.f, rowY[r]}, leftLabels[r], NVG_ALIGN_LEFT));
		}

		// Right bank: P5..P8 + RST / HOLD row
		static constexpr const char* rightLabels[4] = {"P5", "P6", "P7", "P8"};
		for (int r = 0; r < 4; ++r) {
			const int pid = ShaderCult::P5 + r;
			addInput(createInputCentered<CvPort>({203.f, rowY[r]}, m, ShaderCult::P5_IN + r));
			sc::ui::addCvKnobPair(*this, {234.f, rowY[r]}, m, pid, ShaderCult::P1_CV + pid,
				[m, pid] { return m ? m->knobVisual(pid) : sc::ui::CvKnobVisualState{}; }, accentFn);
			addChild(new Caption({256.f, rowY[r]}, rightLabels[r], NVG_ALIGN_LEFT));
		}

		// Row 4 right: RST trigger jack + momentary RST param button (Take-recorded) + HOLD toggle
		addInput(createInputCentered<CvPort>({203.f, rowY[4]}, m, ShaderCult::RST_IN));
		addParam(createParamCentered<MomentaryRoundButton>({234.f, rowY[4]}, m, ShaderCult::RST_BUTTON));
		addChild(new Caption({251.f, rowY[4]}, "RST", NVG_ALIGN_LEFT));
		addParam(createParamCentered<MapSwitch>({292.f, rowY[4]}, m, ShaderCult::HOLD_BUTTON));
		addChild(new Caption({309.f, rowY[4]}, "HOLD", NVG_ALIGN_LEFT));

		// Bottom I/O bar (symmetric: 134 px left video inputs, 56 px center glass, 134 px right outputs)
		inputSection(4);
		videoIn(ShaderCult::CH0, 0, "CH 0");
		videoIn(ShaderCult::CH1, 1, "CH 1");
		videoIn(ShaderCult::CH2, 2, "CH 2");
		videoIn(ShaderCult::CH3, 3, "CH 3");

		addChild(new Section({{152.f, ioTop}, {56.f, ioHeight}}, Section::Glass));
		addChild(new CenterBadge({152.f, ioTop}, {56.f, ioHeight}, m));

		outputSection(4);
		videoOutput(ShaderCult::OUT_BUFA, 0, 4, "BUF A");
		videoOutput(ShaderCult::OUT_VIDEO, 1, 4, "OUT");
		signalOut(ShaderCult::OUT_AUDIO_L, 2, 4, "L");
		signalOut(ShaderCult::OUT_AUDIO_R, 3, 4, "R");
	}

	void step() override {
		EvaluationPanel::step();
		auto* m = static_cast<ShaderCult*>(module);
		if (!m) return;
		const double now = APP->window->getFrameTime();
		if (now < nextFilePoll) return;
		nextFilePoll = now + 0.25;
		if (!m->hasFilePathAtomic.load(std::memory_order_relaxed)) {
			watchedPath.clear();
			hasWatchedTime = false;
			watchedFileMissing = false;
			std::lock_guard<std::mutex> lock(m->statusMutex);
			m->status.fileError.clear();
			return;
		}
		const std::string fp = m->getFilePath();
		if (fp.empty()) {
			watchedPath.clear();
			hasWatchedTime = false;
			watchedFileMissing = false;
			std::lock_guard<std::mutex> lock(m->statusMutex);
			m->status.fileError.clear();
			return;
		}
		std::error_code ec;
		const auto fpath = std::filesystem::u8path(fp);
		const auto mt = std::filesystem::last_write_time(fpath, ec);
		if (ec) {
			watchedFileMissing = true;
			std::lock_guard<std::mutex> lock(m->statusMutex);
			m->status.fileError = "File missing (using embedded source)";
			return;
		}
		if (fp != watchedPath && !watchedFileMissing) {
			watchedPath = fp;
			lastFileWrite = mt;
			hasWatchedTime = true;
			return;
		}
		if (watchedFileMissing || !hasWatchedTime || mt != lastFileWrite) {
			loadFromPath(fp, false);
		}
	}

	void draw(const DrawArgs& args) override {
		EvaluationPanel::draw(args);
		// Keep GPU CV & Sound passes running in headless mode (when no Monitor/Video consumer calls renderNode).
		if (auto* m = static_cast<ShaderCult*>(module)) {
			if (!m->isBypassed()) {
				const double now = APP->window->getFrameTime();
				if (renderer.lastVideoRenderWallTime < 0.0) {
					renderer.lastVideoRenderWallTime = now;
				} else if (now - renderer.lastVideoRenderWallTime > 0.5) {
					if (m->cvOutMask.load(std::memory_order_relaxed) != 0) {
						renderer.pumpHeadlessCv(*m);
					}
					if (m->soundConnected.load(std::memory_order_relaxed)) {
						Texture emptyCh[4]{};
						int emptyConn[4]{0, 0, 0, 0};
						renderer.pumpSound(*m, emptyCh, emptyConn);
					}
				}
			}
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		EvaluationPanel::appendContextMenu(menu);
		auto* m = static_cast<ShaderCult*>(module);
		if (!m) return;
		const int64_t id = m->id;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Open GLSL editor\u2026", "", [id] {
			if (auto* p = findPanel(id)) p->openEditor();
		}));
		menu->addChild(createMenuItem("Link .glsl file (hot-reload)\u2026", "", [id] {
			if (auto* p = findPanel(id)) p->linkGlslFile();
		}));
		menu->addChild(createMenuItem("Export & link .glsl\u2026", "", [id] {
			if (auto* p = findPanel(id)) p->exportGlslFile();
		}));
		menu->addChild(new ui::MenuSeparator);
		const auto d = m->getDoc();
		menu->addChild(createCheckMenuItem("Enable Buffer A (2-Pass)", "",
			[id] { auto* mod = sc::findModule<ShaderCult>(id); return mod && mod->bufferAEnabledAtomic.load(std::memory_order_relaxed); },
			[id] { toggleBufferA(sc::findModule<ShaderCult>(id)); }));
		menu->addChild(createCheckMenuItem("Image 1-frame feedback (iFeedback)", "",
			[id] { auto* mod = sc::findModule<ShaderCult>(id); return mod && mod->imageFeedbackAtomic.load(std::memory_order_relaxed); },
			[id] {
				if (auto* mod = sc::findModule<ShaderCult>(id)) {
					auto nd = mod->getDoc();
					nd.imageFeedback = !nd.imageFeedback;
					mod->editDoc(nd, "toggle image feedback");
				}
			}));
		menu->addChild(createMenuItem("Clear buffers & reset time", "", [id] {
			if (auto* mod = sc::findModule<ShaderCult>(id)) mod->triggerReset();
		}));
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("Auto-CV probe source (when CV tab empty)",
			d.cvProbeSource == 0 ? "Image" : "Buffer A", [id](ui::Menu* sub) {
				sub->addChild(createCheckMenuItem("Image", "",
					[id] { auto* mod = sc::findModule<ShaderCult>(id); return mod && mod->getDoc().cvProbeSource == 0; },
					[id] { if (auto* mod = sc::findModule<ShaderCult>(id)) { auto nd = mod->getDoc(); nd.cvProbeSource = 0; mod->editDoc(nd, "CV probe source"); } }));
				sub->addChild(createCheckMenuItem("Buffer A", "",
					[id] { auto* mod = sc::findModule<ShaderCult>(id); return mod && mod->getDoc().cvProbeSource == 1; },
					[id] { if (auto* mod = sc::findModule<ShaderCult>(id)) { auto nd = mod->getDoc(); nd.cvProbeSource = 1; mod->editDoc(nd, "CV probe source"); } }));
			}));
	}
};

} // namespace video
