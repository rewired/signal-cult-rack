#pragma once

#include "shader_rite_presets.hpp"
#include "map_panel.hpp"
#include "shader_rite_audio.hpp"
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

// Channel 1 feeds the first row. Later rows can override their matching
// channel with a dedicated patch cable. A mono cable never fans out.
inline float shaderBankVoltage(rack::engine::Input* bank, int i, bool& connected) {
    if (bank[i].isConnected()) {
        connected = true;
        return bank[i].getVoltage();
    }
    connected = i < bank[0].getChannels();
    return connected ? bank[0].getVoltage(i) : 0.f;
}

// Chainable expander messages between ShaderRite (leftmost host) and up to 4 ShaderRiteCV sidecars.
inline constexpr int kShaderRiteMaxBanks = 4;
inline constexpr int kShaderRiteOnboardParams = 8;
inline constexpr int kShaderRiteTotalParams = kShaderRiteOnboardParams + kShaderRiteMaxBanks * 8; // 40
inline constexpr int kShaderRiteMaxCvOuts = kShaderRiteMaxBanks * 8; // 32

struct ShaderRiteUpMsg {
	uint64_t magic = 0;
	int bankCount = 0;
	float params[kShaderRiteMaxCvOuts]{}; // Banks 1..4 (P9..P40), normalized 0..1
	uint32_t cvOutMask = 0;               // Bit k = bank output k has a cable connected
	static constexpr uint64_t kMagic = 0x5343534843555031ull; // "SCSHCUP1"
};

struct ShaderRiteDownMsg {
	uint64_t magic = 0;
	int bankIndex = 0;                       // 1..4 = docked bank, 0 = undocked
	float cvOutputs[kShaderRiteMaxCvOuts]{}; // Computed shader CV values for channels 0..31
	bool hasCustomCv = false;
	static constexpr uint64_t kMagic = 0x5343534843444E31ull; // "SCSHCDN1"
};

struct ShaderRiteStatus {
	std::string imageError;
	std::array<std::string, 4> bufferErrors;
	std::string firstBufferError() const {
		for (int i = 0; i < 4; ++i)
			if (!bufferErrors[i].empty()) return std::string(riteBufferNames[i]) + ": " + bufferErrors[i];
		return {};
	}
	std::string cvError;
	std::string soundError;
	std::string fileError;
	bool imageOk = false;
	bool cvOk = false;
	bool soundOk = false;
	int frameCount = 0;
	double shaderTime = 0.0;
};

struct ShaderRite : StyledModule {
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
	ShaderRiteDoc doc = shaderRiteDocFromPreset(0);
	std::atomic<uint64_t> docRevision{1};
	std::atomic<bool> bufferAEnabledAtomic{false};
	std::atomic<int> passCount{1};
	std::atomic<bool> imageFeedbackAtomic{false};
	std::atomic<bool> hasFilePathAtomic{false};
	std::atomic<bool> hasCustomCvAtomic{false};
	std::atomic<bool> hasCustomSoundAtomic{false};
	dsp::ClockDivider uiDivider;

	mutable std::mutex statusMutex;
	ShaderRiteStatus status;

	// Live CV visuals for onboard knobs (P1..P8 + SPEED)
	std::array<std::atomic<bool>, kKnobCount> knobConnected{};
	std::array<std::atomic<float>, kKnobCount> knobVolts{};

	// Timed values for deterministic Recorder offline replay
	std::array<TimedValue<float>, kShaderRiteTotalParams> paramValues;
	TimedValue<float> speedValue{1.f};
	TimedValue<double> shaderTime{0.0}, elapsedTime{0.0};
	TimedValue<unsigned> resets{0};
	TimedValue<bool> frozen{false};

	// Expander telemetry & CV outputs from GL thread
	std::atomic<int> expanderBanks{0};
	std::atomic<uint32_t> cvOutMask{0};
	std::array<std::atomic<float>, kShaderRiteMaxCvOuts> cvOutputValues{};

	// Audio output state
	std::atomic<bool> soundConnected{false};
	std::atomic<float> sampleRateAtomic{48000.f};
	ShaderRiteAudioRing audioRing;
	float lastAudioL = 0.f, lastAudioR = 0.f;

	// Engine-thread transport state
	sc::SchmittGate resetGate;
	bool prevRstButton = false;
	std::atomic<unsigned> manualResetSerial{0};
	unsigned lastManualReset = 0;
	unsigned resetCount = 0;
	double clockAccum = 0.0, elapsedAccum = 0.0;
	ShaderRiteUpMsg upBuf[2]{};
	RiteSample audioIn[2]{};
	RiteHistory history;

	ShaderRite() {
		leftExpander.producerMessage = &audioIn[0];
		leftExpander.consumerMessage = &audioIn[1];
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, 0);
		for (int i = 0; i < 8; ++i) {
			const std::string pName = string::f("Param %d", i + 1);
			configParam(P1 + i, 0.f, 1.f, 0.5f, pName, "%", 0.f, 100.f);
			configParam(P1_CV + i, -1.f, 1.f, 0.f, pName + " CV influence", "%", 0.f, 100.f);
			configInput(P1_IN + i, pName + (i ? " CV" : " CV (poly channels 1-8)"));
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
		for (int i = 0; i < kShaderRiteMaxCvOuts; ++i) {
			paramValues[kShaderRiteOnboardParams + i].store(0.f, std::memory_order_relaxed);
			cvOutputValues[i].store(0.f, std::memory_order_relaxed);
		}
		syncDocAtomics(doc);
		uiDivider.setDivision(16);
	}

	void syncDocAtomics(const ShaderRiteDoc& d) {
		bufferAEnabledAtomic.store(d.active(0), std::memory_order_relaxed);
		passCount.store(d.passes(), std::memory_order_relaxed);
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

	ShaderRiteDoc getDoc() const {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc;
	}

	void setDoc(const ShaderRiteDoc& next) {
		ShaderRiteDoc clean = next;
		clean.name = sanitizeShaderUtf8(clean.name);
		clean.filePath = sanitizeShaderUtf8(clean.filePath);
		clean.imageCode = sanitizeShaderUtf8(clean.imageCode);
		clean.commonCode = sanitizeShaderUtf8(clean.commonCode);
		for (auto& code : clean.bufferCode) code = sanitizeShaderUtf8(code);
		clean.cvCode = sanitizeShaderUtf8(clean.cvCode);
		clean.soundCode = sanitizeShaderUtf8(clean.soundCode);
		{
			std::lock_guard<std::mutex> lock(docMutex);
			if (doc.soundCode != clean.soundCode || doc.commonCode != clean.commonCode) audioRing.requestClear();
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

	void editDoc(const ShaderRiteDoc& next, const std::string& actionName = "edit shader") {
		ShaderRiteDoc before = getDoc();
		if (before == next) return;
		setDoc(next);
		sc::pushPropertyAction<ShaderRite, ShaderRiteDoc>(this, actionName, before, next,
			[](ShaderRite* m, const ShaderRiteDoc& d) { m->setDoc(d); });
	}

	void triggerReset() {
		manualResetSerial.fetch_add(1, std::memory_order_relaxed);
		audioRing.requestClear();
	}

	void onReset(const ResetEvent& e) override {
		StyledModule::onReset(e);
		setDoc(shaderRiteDocFromPreset(0));
		triggerReset();
	}

	void onExpanderChange(const ExpanderChangeEvent& e) override {
		StyledModule::onExpanderChange(e);
		routingChanged();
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
		if (history.count) history.clear();
		if (soundConnected.load(std::memory_order_relaxed)) {
			soundConnected.store(false, std::memory_order_release);
			audioRing.requestClear();
		}
		audioRing.consumeClearIfPending();
		expanderBanks.store(0, std::memory_order_relaxed);
		cvOutMask.store(0, std::memory_order_relaxed);
		for (int i = kShaderRiteOnboardParams; i < kShaderRiteTotalParams; ++i)
			paramValues[i].store(0.f, std::memory_order_relaxed);
		lastAudioL = 0.f;
		lastAudioR = 0.f;
		outputs[OUT_AUDIO_L].setVoltage(0.f);
		outputs[OUT_AUDIO_R].setVoltage(0.f);
		if (rightExpander.module && rightExpander.module->model &&
			rightExpander.module->model->plugin == pluginInstance &&
			rightExpander.module->model->slug == "ShaderRiteCV" &&
			rightExpander.module->leftExpander.producerMessage) {
			auto* down = static_cast<ShaderRiteDownMsg*>(rightExpander.module->leftExpander.producerMessage);
			*down = ShaderRiteDownMsg{};
			rightExpander.module->leftExpander.messageFlipRequested = true;
		}
	}

	void process(const ProcessArgs& args) override {
		if (sampleRateAtomic.load(std::memory_order_relaxed) != args.sampleRate) {
			sampleRateAtomic.store(args.sampleRate, std::memory_order_relaxed);
			audioRing.requestClear();
		}
		const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
		const bool uiTick = uiDivider.process();

		// Onboard P1..P8
		for (int i = 0; i < 8; ++i) {
			bool conn;
			const float v = shaderBankVoltage(&inputs[P1_IN], i, conn);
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

		// Read chained right ShaderRiteCV expanders (up to 4 banks; ignore bypassed neighbor)
		int banks = 0;
		uint32_t outMask = 0;
		const bool hasRightCv = rightExpander.module && rightExpander.module->model &&
			rightExpander.module->model->plugin == pluginInstance &&
			rightExpander.module->model->slug == "ShaderRiteCV";
		if (hasRightCv && !rightExpander.module->isBypassed() && rightExpander.consumerMessage) {
			const auto* msg = static_cast<const ShaderRiteUpMsg*>(rightExpander.consumerMessage);
			if (msg->magic == ShaderRiteUpMsg::kMagic && msg->bankCount > 0) {
				banks = clamp(msg->bankCount, 0, kShaderRiteMaxBanks);
				outMask = msg->cvOutMask;
				for (int i = 0; i < banks * 8; ++i)
					paramValues[kShaderRiteOnboardParams + i].store(msg->params[i], std::memory_order_relaxed);
			}
		}
		for (int i = banks * 8; i < kShaderRiteMaxCvOuts; ++i)
			paramValues[kShaderRiteOnboardParams + i].store(0.f, std::memory_order_relaxed);
		expanderBanks.store(banks, std::memory_order_relaxed);
		cvOutMask.store(outMask, std::memory_order_relaxed);

		// Forward CV outputs + bank index downstream into expander chain
		if (hasRightCv && rightExpander.module->leftExpander.producerMessage) {
			auto* down = static_cast<ShaderRiteDownMsg*>(rightExpander.module->leftExpander.producerMessage);
			down->magic = ShaderRiteDownMsg::kMagic;
			down->bankIndex = 1;
			down->hasCustomCv = hasCustomCvAtomic.load(std::memory_order_relaxed);
			for (int i = 0; i < kShaderRiteMaxCvOuts; ++i)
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
		const auto& sample = *static_cast<const RiteSample*>(leftExpander.consumerMessage);
		auto* source = leftExpander.module;
		if (source && source->model && source->model->plugin == pluginInstance &&
			source->model->slug == "ShaderRiteAudio" && !source->isBypassed() &&
			sample.frame == args.frame - 1 && sample.source == source->id) {
			if (hold) history.paused = true;
			else history.push(sample, args.sampleRate);
		} else if (history.count) history.clear();
		if (rstTrig || rstBtnEdge || manRst != lastManualReset) {
			lastManualReset = manRst;
			history.clear();
			clockAccum = elapsedAccum = 0.0;
			resets.store(++resetCount, std::memory_order_relaxed);
			audioRing.requestClear();
		} else if (!hold) {
			elapsedAccum += 1.0 / double(args.sampleRate);
			clockAccum += double(speedValue.live.load(std::memory_order_relaxed)) * double(args.sampleTime);
		}
		elapsedTime.store(elapsedAccum, std::memory_order_relaxed);
		shaderTime.store(clockAccum, std::memory_order_relaxed);

		// Stereo audio output from GPU mainSound() ring buffer
		const bool audConn = outputs[OUT_AUDIO_L].isConnected() || outputs[OUT_AUDIO_R].isConnected();
		if (soundConnected.load(std::memory_order_relaxed) != audConn) {
			soundConnected.store(audConn, std::memory_order_release);
			if (!audConn) audioRing.requestClear();
		}
		if (audioRing.consumeClearIfPending()) lastAudioL = lastAudioR = 0.f;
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
			for (int i = 0; i < kShaderRiteTotalParams; ++i) paramValues[i].sampleAt(args.frame);
			speedValue.sampleAt(args.frame);
			shaderTime.sampleAt(args.frame);
			elapsedTime.sampleAt(args.frame);
			resets.sampleAt(args.frame);
			frozen.sampleAt(args.frame);
			history.sampleAt(args.frame);
		}
	}

	json_t* dataToJson() override {
		json_t* root = StyledModule::dataToJson();
		const ShaderRiteDoc d = getDoc();
		json_object_set_new(root, "name", json_string(d.name.c_str()));
		json_object_set_new(root, "filePath", json_string(d.filePath.c_str()));
		json_object_set_new(root, "imageCode", json_string(d.imageCode.c_str()));
		json_object_set_new(root, "commonCode", json_string(d.commonCode.c_str()));
		for (int i = 0; i < 4; ++i) {
			const auto key = string::f("buffer%c", 'A'+i);
			json_object_set_new(root, (key+"Code").c_str(), json_string(d.bufferCode[i].c_str()));
			json_object_set_new(root, (key+"Enabled").c_str(), json_boolean(d.enabled[i]));
			json_object_set_new(root, (key+"Feedback").c_str(), json_boolean(d.feedback[i]));
		}
		json_object_set_new(root, "cvCode", json_string(d.cvCode.c_str()));
		json_object_set_new(root, "soundCode", json_string(d.soundCode.c_str()));
		json_object_set_new(root, "imageFeedback", json_boolean(d.imageFeedback));
		json_object_set_new(root, "cvProbeSource", json_integer(d.cvProbeSource));
		return root;
	}

	void dataFromJson(json_t* root) override {
		StyledModule::dataFromJson(root);
		if (!root) return;
		ShaderRiteDoc d = json_object_get(root, "imageCode") ? ShaderRiteDoc{} : shaderRiteDocFromPreset(0);
		auto readStr = [&](const char* key, std::string& dst, size_t maxLen) {
			json_t* v = json_object_get(root, key);
			if (json_is_string(v) && json_string_length(v) <= maxLen)
				dst = json_string_value(v);
		};
		readStr("name", d.name, 256);
		readStr("filePath", d.filePath, 4096);
		readStr("imageCode", d.imageCode, kShaderPassBytes);
		readStr("commonCode", d.commonCode, kShaderPassBytes);
		for (int i = 0; i < 4; ++i) {
			const auto key = string::f("buffer%c", 'A'+i);
			readStr((key+"Code").c_str(), d.bufferCode[i], kShaderPassBytes);
			const auto* on = json_object_get(root, (key+"Enabled").c_str());
			d.enabled[i] = !d.bufferCode[i].empty() && (!json_is_boolean(on) || json_boolean_value(on));
			if (auto* fb = json_object_get(root, (key+"Feedback").c_str()); json_is_boolean(fb))
				d.feedback[i] = json_boolean_value(fb);
		}
		readStr("cvCode", d.cvCode, kShaderPassBytes);
		readStr("soundCode", d.soundCode, kShaderPassBytes);
		if (json_t* v = json_object_get(root, "imageFeedback"); json_is_boolean(v))
			d.imageFeedback = json_boolean_value(v);
		if (json_t* v = json_object_get(root, "cvProbeSource"); json_is_integer(v))
			d.cvProbeSource = clamp(int(json_integer_value(v)), 0, 4);
		setDoc(d);
	}
};

// Dynamic GLSL program compiler & uniform cache for Shader Rite passes.
struct ShaderRiteProgram {
	GLuint program = 0;
	bool attempted = false;
	std::string lastError;
	std::string compiledSource, compiledCommon;

	GLint uResolution = -1, uTime = -1, uElapsed = -1, uTimeDelta = -1, uFrame = -1;
	GLint uMouse = -1, uSampleRate = -1, uChannelRes = -1, uChannelTime = -1, uDate = -1, uChannelConn = -1;
	GLint uChannel[4]{-1, -1, -1, -1};
	GLint uBuffers[4]{-1,-1,-1,-1}, uHasBuffers[4]{-1,-1,-1,-1};
	GLint uAutoProbe = -1, uFeedback = -1, uImage = -1;
	GLint uParamArr = -1;
	GLint audioTex = -1, peak = -1, rms = -1, gates = -1, bpm = -1, beat = -1, docked = -1;
	GLint uParamSingle[8]{-1, -1, -1, -1, -1, -1, -1, -1};
	GLint uSpeed = -1, uReset = -1, uSoundOffset = -1, uSoundTimeOffset = -1, uProbeSource = -1;

	~ShaderRiteProgram() { release(); }

	void release() {
		if (program && glfwGetCurrentContext()) glDeleteProgram(program);
		program = 0;
		attempted = false;
		compiledSource.clear();
		compiledCommon.clear();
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
uniform float iElapsed;
#define SC_HAS_ELAPSED 1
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
uniform sampler2D iBufferA, iBufferB, iBufferC, iBufferD;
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
uniform int uHasBufferA, uHasBufferB, uHasBufferC, uHasBufferD;
uniform int uSoundSampleOffset;
uniform float uSoundTimeOffset;
uniform int uProbeSource;
#define texture2D texture
)GLSL";

	static constexpr const char* kPreamble120 = R"GLSL(#version 120
varying vec2 uv;
uniform vec3 iResolution;
uniform float iTime;
uniform float iElapsed;
#define SC_HAS_ELAPSED 1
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
uniform sampler2D iBufferA, iBufferB, iBufferC, iBufferD;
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
uniform int uHasBufferA, uHasBufferB, uHasBufferC, uHasBufferD;
uniform int uSoundSampleOffset;
uniform float uSoundTimeOffset;
uniform int uProbeSource;
#define texture texture2D
)GLSL";

	static constexpr const char* kAudioInputs = R"GLSL(uniform sampler2D iAudio;
uniform vec2 iPeak, iRMS;
uniform float iGate[6], iBPM, iBeat, iAudioConnected;
vec2 iWave(float age) { return texture(iAudio,vec2(age,1.0/6.0)).rg; }
vec2 iSpectrum(float hz) { return texture(iAudio,vec2(hz*2.0/iSampleRate+0.5/1024.0,0.5)).rg; }
vec2 iHistory(float age) { return texture(iAudio,vec2(age,5.0/6.0)).rg; }
#line 0
)GLSL";

	enum class Kind { Image, Buffer, Cv, Sound };

	static constexpr const char* kDefaultAutoCv = R"GLSL(
uniform sampler2D scAutoProbe;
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
	if (uProbeSource > 0) {
		if (ch < 8) {
			if (ch == 0) return scSampleLuma(scAutoProbe, vec2(0.5, 0.5));
			vec4 avg = scGridAvg(scAutoProbe, vec2(0.0), vec2(1.0));
			if (ch == 1) return clamp(avg.r, 0.0, 1.0);
			if (ch == 2) return clamp(avg.g, 0.0, 1.0);
			if (ch == 3) return clamp(avg.b, 0.0, 1.0);
			if (ch == 4) return scSampleLuma(scAutoProbe, vec2(0.25, 0.75));
			if (ch == 5) return scSampleLuma(scAutoProbe, vec2(0.75, 0.75));
			if (ch == 6) return scSampleLuma(scAutoProbe, vec2(0.25, 0.25));
			return scSampleLuma(scAutoProbe, vec2(0.75, 0.25));
		}
		float x = (float(colIdx) + 0.5) / 8.0;
		float y = (float(ch / 8) + 0.5) / 4.0;
		return scSampleLuma(scAutoProbe, vec2(x, y));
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
	bool compileIfChanged(const std::string& userCode, Kind kind, const std::string& common = {}, bool forceWrapper = false) {
		static const std::string autoCv(kDefaultAutoCv);
		const auto& effective = (kind == Kind::Cv && userCode.empty()) ? autoCv : userCode;
		if (!forceWrapper && attempted && effective == compiledSource && common == compiledCommon) return program != 0;
		if (effective.empty()) {
			release();
			return false;
		}

		const bool use130 = GLEW_VERSION_3_0 != 0;
		const std::string pre = preprocessUserGlsl(effective);
		std::string frag = use130 ? kPreamble130 : kPreamble120;
		frag += kAudioInputs;
		if (!common.empty()) {
			frag += "#line 1 1\n";
			frag += preprocessUserGlsl(common);
			frag += "\n#line 1 0\n";
		}
		frag += pre;
		frag += "\n";

		const bool hasMain = !forceWrapper && hasGlslFunction(pre, "main");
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

		// A conditional main() may have been removed by the driver preprocessor.
		if (!prog && hasMain && pre.find('#') != std::string::npos &&
				(hasGlslFunction(pre, "mainImage") || hasGlslFunction(pre, "mainCV") || hasGlslFunction(pre, "mainSound")))
			return compileIfChanged(userCode, kind, common, true);
		attempted = true;
		compiledSource = effective;
		compiledCommon = common;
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
		uElapsed = loc("iElapsed");
		uTimeDelta = loc("iTimeDelta");
		uFrame = loc("iFrame");
		uMouse = loc("iMouse");
		audioTex = loc("iAudio");
		peak = loc("iPeak");
		rms = loc("iRMS");
		gates = loc("iGate[0]");
		bpm = loc("iBPM");
		beat = loc("iBeat");
		docked = loc("iAudioConnected");
		uSampleRate = loc("iSampleRate");
		uChannelRes = loc("iChannelResolution[0]");
		uChannelTime = loc("iChannelTime[0]");
		uDate = loc("iDate");
		uChannelConn = loc("iChannelConnected");
		uChannel[0] = loc("iChannel0");
		uChannel[1] = loc("iChannel1");
		uChannel[2] = loc("iChannel2");
		uChannel[3] = loc("iChannel3");
		for (int i = 0; i < 4; ++i) {
			uBuffers[i] = loc(string::f("iBuffer%c", 'A'+i).c_str());
			uHasBuffers[i] = loc(string::f("uHasBuffer%c", 'A'+i).c_str());
		}
		uAutoProbe = loc("scAutoProbe");
		uFeedback = loc("iFeedback");
		uImage = loc("iImage");
		uParamArr = loc("iParam[0]");
		for (int i = 0; i < 8; ++i) uParamSingle[i] = loc(("uParam" + std::to_string(i)).c_str());
		uSpeed = loc("uSpeed");
		uReset = loc("uReset");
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

struct ShaderRiteState : SampledState {
	static constexpr int outputCount = 2; // 0 = OUT (Image), 1 = BUF A (Buffer A)
	bool accepts(int port) const { return port >= 0 && port < 4; }

	ShaderRiteProgram imageProg, cvProg, soundProg;
	struct BufferPass {
		ShaderRiteProgram shader;
		RenderTarget targets[2];
		int front = 0;
		bool valid = false;
		bool feedback = true;

		Texture current() const { return valid ? targets[front].texture : Texture{}; }
		void release() {
			shader.release();
			for (auto& target : targets) target.release();
			valid = false;
			front = 0;
		}
		bool prepare(Size size, bool persist) {
			if (feedback != persist || targets[front].texture.size != size) {
				valid = false;
				front = 0;
			}
			feedback = persist;
			if (!persist) targets[1].release();
			return targets[0].resize(size, GL_RGBA16F) && (!persist || targets[1].resize(size, GL_RGBA16F));
		}
	};
	BufferPass buffers[4];
	RenderTarget imgTarget[2];
	RenderTarget cvTarget;
	RenderTarget soundTarget;
	GrayExpansion bypassExpansion;
	GLuint blackTex = 0, analysisTex = 0;
	std::unique_ptr<RiteAnalysis> analysis;
	uint64_t lastAudio = 0;
	float gateValues[6]{}, tempo = 0, beat = 0;

	void updateAudio(ShaderRite& m) {
		const auto& h = m.history;
		const auto cursor = h.cursor.load(std::memory_order_acquire);
		if (!cursor) { lastAudio = 0; return; }
		if (lastAudio == cursor) return;
		if (!analysis) analysis = std::make_unique<RiteAnalysis>();
		if (!analysis->update(h, cursor, m.sampleRateAtomic.load(std::memory_order_relaxed))) {
			lastAudio = 0;
			WARN("Shader Rite Audio capture history expired");
			return;
		}
		for (int i = 0; i < 6; ++i) gateValues[i] = h.gates[i].load(std::memory_order_relaxed);
		tempo = h.bpm.load(std::memory_order_relaxed);
		beat = float(h.beat.load(std::memory_order_relaxed));
		glActiveTexture(GL_TEXTURE7);
		if (!analysisTex) {
			glGenTextures(1, &analysisTex);
			glBindTexture(GL_TEXTURE_2D, analysisTex);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, RiteAnalysis::width, 3, 0, GL_RGBA, GL_FLOAT, nullptr);
		}
		glBindTexture(GL_TEXTURE_2D, analysisTex);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, RiteAnalysis::width, 3, GL_RGBA, GL_FLOAT, analysis->pixels);
		lastAudio = cursor;
	}
	GLuint cvPbo[2]{0, 0};
	int cvPboWrite = 0;
	bool cvPboPrimed = false;
	float soundReadBuf[1024 * 4]{};

	int imgFront = 0;
	bool hasImgHistory = false;
	bool pendingVideoDocSync = false;
	uint64_t seenDocRev = 0;
	unsigned seenReset = 0;
	uint32_t soundGeneration = 0;
	double lastPump = -1.;
	double pumpInterval = .1;
	int frameCounter = 0;
	double lastRenderTime = std::numeric_limits<double>::quiet_NaN();
	double lastShaderTime = 0.0;
	VideoProgram liveProgram;
	uint64_t soundSampleCursor = 0;
	ShaderRiteDoc cachedDoc;
	Frame cachedOut{}, cachedBufA{};

	~ShaderRiteState() override {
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
			glBufferData(GL_PIXEL_PACK_BUFFER, kShaderRiteMaxCvOuts * 4 * sizeof(float), nullptr, GL_STREAM_READ);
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
		for (auto& pass : buffers) pass.valid = false;
		hasImgHistory = false;
		cvPboPrimed = false;
		frameCounter = 0;
		lastRenderTime = std::numeric_limits<double>::quiet_NaN();
		lastShaderTime = 0.0;
	}

	void releaseState() override {
		liveProgram.release();
		imageProg.release();
		for (auto& pass : buffers) pass.release();
		cvProg.release();
		soundProg.release();
		for (auto& t : imgTarget) t.release();
		cvTarget.release();
		soundTarget.release();
		bypassExpansion.expand.reset();
		if (cvPbo[0] || cvPbo[1]) { glDeleteBuffers(2, cvPbo); cvPbo[0] = cvPbo[1] = 0; }
		if (analysisTex) { glDeleteTextures(1, &analysisTex); analysisTex = 0; }
		lastAudio = 0;
		if (blackTex) { glDeleteTextures(1, &blackTex); blackTex = 0; }
		cachedOut = {};
		cachedBufA = {};
		pendingVideoDocSync = false;
		seenDocRev = 0;
		resetVideo();
	}

	void bindCommonUniforms(const ShaderRiteProgram& p, Size res, float sTime, float elapsed, float dt, int frame,
		const float params40[kShaderRiteTotalParams], float speed, float sampleRate, bool isReset,
		const Texture channels[4], const int chanConn[4], Texture fbTex, Texture imgTex,
		int soundOffset, float soundTimeOffset, int writing = 4) {
		if (p.uResolution >= 0) glUniform3f(p.uResolution, float(res.width), float(res.height), 1.f);
		if (p.uTime >= 0) glUniform1f(p.uTime, sTime);
		if (p.uElapsed >= 0) glUniform1f(p.uElapsed, elapsed);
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
		if (p.uParamArr >= 0) glUniform1fv(p.uParamArr, kShaderRiteTotalParams, params40);
		for (int i = 0; i < 8; ++i)
			if (p.uParamSingle[i] >= 0) glUniform1f(p.uParamSingle[i], params40[i]);
		if (p.uSpeed >= 0) glUniform1f(p.uSpeed, speed);
		if (p.uReset >= 0) glUniform1i(p.uReset, isReset ? 1 : 0);
		if (p.uSoundOffset >= 0) glUniform1i(p.uSoundOffset, soundOffset);
		if (p.uSoundTimeOffset >= 0) glUniform1f(p.uSoundTimeOffset, soundTimeOffset);
		const int probeSource = cachedDoc.cvProbeSource;
		if (p.uProbeSource >= 0) glUniform1i(p.uProbeSource, probeSource);

		auto bindTex = [&](GLint loc, int unit, GLuint texId) {
			if (loc < 0) return;
			glActiveTexture(GL_TEXTURE0 + unit);
			glBindTexture(GL_TEXTURE_2D, texId ? texId : blackTex);
			glUniform1i(loc, unit);
		};
		for (int i = 0; i < 4; ++i) bindTex(p.uChannel[i], i, channels[i].id);
		// Earlier passes have swapped. Self and later passes still point at last frame.
		// With feedback off, never sample the single target currently being written.
		static constexpr int units[4] = {4, 8, 9, 10};
		for (int i = 0; i < 4; ++i) {
			const auto& pass = buffers[i];
			const GLuint id = (i < writing || pass.feedback) ? pass.current().id : 0;
			if (p.uHasBuffers[i] >= 0) glUniform1i(p.uHasBuffers[i], pass.shader.program != 0);
			bindTex(p.uBuffers[i], units[i], id);
			if (probeSource == i+1) bindTex(p.uAutoProbe, units[i], id);
		}
		bindTex(p.uFeedback, 5, fbTex.id);
		bindTex(p.uImage, 6, imgTex.id);
		const float zero[6]{};
		bindTex(p.audioTex, 7, lastAudio ? analysisTex : blackTex);
		if (p.docked >= 0) glUniform1f(p.docked, lastAudio ? 1.f : 0.f);
		if (p.peak >= 0) glUniform2fv(p.peak, 1, lastAudio ? analysis->peak : zero);
		if (p.rms >= 0) glUniform2fv(p.rms, 1, lastAudio ? analysis->rms : zero);
		if (p.gates >= 0) glUniform1fv(p.gates, 6, lastAudio ? gateValues : zero);
		if (p.bpm >= 0) glUniform1f(p.bpm, lastAudio ? tempo : 0.f);
		if (p.beat >= 0) glUniform1f(p.beat, lastAudio ? beat : 0.f);
	}

	bool syncShaders(ShaderRite& m) {
		const uint64_t rev = m.docRevision.load(std::memory_order_acquire);
		if (rev != seenDocRev) {
			cachedDoc = m.getDoc();
			seenDocRev = rev;
			pendingVideoDocSync = true;
			cvPboPrimed = false;
			imageProg.compileIfChanged(cachedDoc.imageCode, ShaderRiteProgram::Kind::Image, cachedDoc.commonCode);
			for (int i = 0; i < 4; ++i) {
				if (cachedDoc.active(i))
					buffers[i].shader.compileIfChanged(cachedDoc.bufferCode[i], ShaderRiteProgram::Kind::Buffer, cachedDoc.commonCode);
				else
					buffers[i].release();
			}
			if (m.cvOutMask.load(std::memory_order_relaxed) != 0 || !cachedDoc.cvCode.empty())
				cvProg.compileIfChanged(cachedDoc.cvCode, ShaderRiteProgram::Kind::Cv, cachedDoc.commonCode);
			else
				cvProg.release();
			if (!cachedDoc.soundCode.empty())
				soundProg.compileIfChanged(cachedDoc.soundCode, ShaderRiteProgram::Kind::Sound, cachedDoc.commonCode);
			else
				soundProg.release();
			return true;
		}
		return false;
	}

	void publishStatus(ShaderRite& m, double sTime) {
		std::lock_guard<std::mutex> lock(m.statusMutex);
		m.status.imageError = imageProg.lastError;
		for (int i = 0; i < 4; ++i) m.status.bufferErrors[i] = buffers[i].shader.lastError;
		m.status.cvError = cvProg.lastError;
		m.status.soundError = soundProg.lastError;
		m.status.imageOk = imageProg.program != 0 && imageProg.lastError.empty();
		m.status.cvOk = cvProg.program != 0 && cvProg.lastError.empty();
		m.status.soundOk = soundProg.program != 0 && soundProg.lastError.empty();
		m.status.frameCount = frameCounter;
		m.status.shaderTime = sTime;
	}

	// Render stereo audio blocks on the GL thread when L/R audio jacks are patched.
	void pumpSound(ShaderRite& m, const Texture channels[4], const int chanConn[4]) {
		if (!m.soundConnected.load(std::memory_order_relaxed) || m.isBypassed() || m.frozen.load(std::memory_order_relaxed))
			return;
		const auto generation = m.audioRing.generation.load(std::memory_order_acquire);
		if (m.audioRing.isClearPending() || cachedDoc.soundCode.empty() || !soundProg.program) return;
		if (generation != soundGeneration) {
			soundGeneration = generation;
			soundSampleCursor = 0;
			lastPump = -1.;
			pumpInterval = .1;
		}
		constexpr uint32_t kChunk = ShaderRiteAudioRing::chunk;
		const float sr = std::max(1.f, m.sampleRateAtomic.load(std::memory_order_relaxed));
		const double now = APP->window->getFrameTime();
		if (lastPump >= 0. && now > lastPump)
			pumpInterval = std::min(.2, std::max(now - lastPump, pumpInterval * .95));
		lastPump = now;
		const auto targetBuffered = ShaderRiteAudioRing::target(sr, pumpInterval);
		if (m.audioRing.available() >= targetBuffered || m.audioRing.freeSpace() < kChunk) return;

		ScopedGlState glState;
		ensureBlackTexture();
		updateAudio(m);
		if (!soundTarget.resize({int(kChunk), 1}, GL_RGBA32F) && !soundTarget.resize({int(kChunk), 1}, GL_RGBA16F))
			return;

		float params40[kShaderRiteTotalParams]{};
		for (int i = 0; i < kShaderRiteTotalParams; ++i)
			params40[i] = m.paramValues[i].load(std::memory_order_relaxed);
		const float spd = m.speedValue.load(std::memory_order_relaxed);
		const float sTime = float(m.shaderTime.load(std::memory_order_relaxed));
		Texture imgTex = hasImgHistory ? imgTarget[imgFront].texture : Texture{};

		int chunks = 0;
		ScopedPixelPack pack(0);
		while (chunks < int(ShaderRiteAudioRing::kCap / kChunk) && !m.audioRing.isClearPending() &&
			m.audioRing.available() < targetBuffered && m.audioRing.freeSpace() >= kChunk) {
			glBindFramebuffer(GL_FRAMEBUFFER, soundTarget.fbo);
			glViewport(0, 0, int(kChunk), 1);
			glUseProgram(soundProg.program);
			const int sampOff = int(soundSampleCursor & 0x7FFFFFFFull);
			const float timeOff = float(double(soundSampleCursor) / double(sr));
			bindCommonUniforms(soundProg, {int(kChunk), 1}, sTime, float(m.elapsedTime.load(std::memory_order_relaxed)), float(kChunk) / sr,
				frameCounter, params40, spd, sr, false,
				channels, chanConn, imgTex, imgTex, sampOff, timeOff);
			MapState::fullscreenQuad();
			glReadPixels(0, 0, int(kChunk), 1, GL_RGBA, GL_FLOAT, soundReadBuf);
			if (!m.audioRing.pushStereo(soundReadBuf, kChunk, generation)) break;
			soundSampleCursor += kChunk;
			++chunks;
		}
	}

	Frame renderNode(const RenderContext& context, int output) override {
		auto& m = *static_cast<ShaderRite*>(module);
		if (output < 0 || output >= outputCount) return {};
		if (m.isBypassed()) {
			return output == 0 ? bypassExpansion.forward(readVideo(getInput(ShaderRite::CH0), context), targets[0]) : Frame{};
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
			chFrames[i] = readSampledVideo(getInput(ShaderRite::CH0 + i), context);
			if (chFrames[i].error) return chFrames[i];
			channels[i] = chFrames[i].texture;
			chanConn[i] = channels[i].id != 0 ? 1 : 0;
		}

		const Size size = (context.format.size.width > 0 && context.format.size.height > 0) ? context.format.size
			: (channels[0].id ? channels[0].size : Size{1280, 720});

		ScopedGlState glState;
		ensureBlackTexture();
		updateAudio(m);
		const bool docChanged = syncShaders(m) || pendingVideoDocSync;

		const bool isReset = std::isnan(lastRenderTime) || context.time < lastRenderTime || curRstRev != seenReset;
		const bool hold = m.frozen.load(std::memory_order_relaxed);
		const float elapsed = float(m.elapsedTime.load(std::memory_order_relaxed));
		const double sTime = m.shaderTime.load(std::memory_order_relaxed);
		const float dt = isReset ? (1.f / float(std::max(1.0, context.format.rate.fps())))
			: float(std::clamp(sTime - lastShaderTime, -1.0, 1.0));

		if (isReset) {
			seenReset = curRstRev;
			frameCounter = 0;
			for (auto& pass : buffers) pass.valid = false;
			hasImgHistory = false;
			cvPboPrimed = false;
		}

		float params40[kShaderRiteTotalParams]{};
		for (int i = 0; i < kShaderRiteTotalParams; ++i)
			params40[i] = m.paramValues[i].load(std::memory_order_relaxed);
		const float spd = m.speedValue.load(std::memory_order_relaxed);
		const float sr = m.sampleRateAtomic.load(std::memory_order_relaxed);

		// Preflight every target before drawing so allocation failures cannot
		// partially advance the pipeline and a resize invalidates all old reads.
		for (int i = 0; i < 4; ++i) {
			auto& pass = buffers[i];
			if (pass.shader.program && !pass.prepare(size, cachedDoc.feedback[i]))
				return {{}, "Cannot allocate shader buffer"};
		}

		// Image (single FBO when imageFeedback is off to save 50% VRAM; ping-pong when feedback is on)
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

		for (int i = 0; i < 4; ++i) {
			auto& pass = buffers[i];
			if (!pass.shader.program || (hold && pass.valid)) continue;
			const int next = pass.feedback ? 1 - pass.front : 0;
			const Texture previous = pass.feedback ? pass.current() : Texture{};
			glBindFramebuffer(GL_FRAMEBUFFER, pass.targets[next].fbo);
			glViewport(0, 0, size.width, size.height);
			glUseProgram(pass.shader.program);
			bindCommonUniforms(pass.shader, size, float(sTime), elapsed, dt, frameCounter, params40, spd, sr,
				!pass.valid, channels, chanConn, previous, Texture{}, 0, 0.f, i);
			MapState::fullscreenQuad();
			++stats.passes;
			pass.front = next;
			pass.valid = true;
		}

		if (imageProg.program) {
			if (!hold || !hasImgHistory || docChanged || imgResized) {
				const Texture prevImg = (cachedDoc.imageFeedback && hasImgHistory) ? imgTarget[imgFront].texture : Texture{};
				glBindFramebuffer(GL_FRAMEBUFFER, imgTarget[nextImg].fbo);
				glViewport(0, 0, size.width, size.height);
				glUseProgram(imageProg.program);
				bindCommonUniforms(imageProg, size, float(sTime), elapsed, dt, frameCounter, params40, spd, sr,
					isReset || !hasImgHistory, channels, chanConn, prevImg, Texture{}, 0, 0.f);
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

		// Optional tiny 32x1 CV Output Pass using 2-slot async PBO readback in live mode (synchronous offline)
		if (m.cvOutMask.load(std::memory_order_relaxed) != 0) {
			const Texture curImg = imgTarget[imgFront].texture;
			runCvPass(m, float(sTime), elapsed, dt, sr, spd, params40, isReset, channels, chanConn, curImg, context.offline);
		} else {
			cvPboPrimed = false;
		}

		// Optional Sound ring refill (live only; offline Recorder uses recorded audio)
		if (!context.offline && m.soundConnected.load(std::memory_order_relaxed)) {
			pumpSound(m, channels, chanConn);
		}

		pendingVideoDocSync = false;
		lastRenderTime = context.time;
		lastShaderTime = sTime;
		if (!hold) ++frameCounter;
		publishStatus(m, sTime);

		cachedOut = {imgTarget[imgFront].texture, nullptr, contentVersion()};
		cachedBufA = buffers[0].valid
			? Frame{buffers[0].current(), nullptr, contentVersion()}
			: Frame{};
		return output == 0 ? cachedOut : cachedBufA;
	}

	void runCvPass(ShaderRite& m, float sTime, float elapsed, float dt, float sr, float spd,
		const float params40[kShaderRiteTotalParams], bool isReset,
		const Texture channels[4], const int chanConn[4], Texture curImg, bool offline) {
		if (!cvProg.attempted) cvProg.compileIfChanged(cachedDoc.cvCode, ShaderRiteProgram::Kind::Cv, cachedDoc.commonCode);
		if (cvProg.program &&
			(cvTarget.resize({kShaderRiteMaxCvOuts, 1}, GL_RGBA32F) || cvTarget.resize({kShaderRiteMaxCvOuts, 1}, GL_RGBA16F))) {
			glBindFramebuffer(GL_FRAMEBUFFER, cvTarget.fbo);
			glViewport(0, 0, kShaderRiteMaxCvOuts, 1);
			glUseProgram(cvProg.program);
			bindCommonUniforms(cvProg, {kShaderRiteMaxCvOuts, 1}, sTime, elapsed, dt, frameCounter, params40, spd, sr,
				isReset, channels, chanConn, curImg, curImg, 0, 0.f);
			MapState::fullscreenQuad();

			if (!offline) ensureCvPbos();
			if (!offline && cvPbo[0] && cvPbo[1]) {
				ScopedPixelPack pack(cvPbo[cvPboWrite]);
				glReadPixels(0, 0, kShaderRiteMaxCvOuts, 1, GL_RGBA, GL_FLOAT, nullptr);
				if (cvPboPrimed) {
					glBindBuffer(GL_PIXEL_PACK_BUFFER, cvPbo[1 - cvPboWrite]);
					const auto* mapped = static_cast<const float*>(glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY));
					if (mapped) {
						for (int i = 0; i < kShaderRiteMaxCvOuts; ++i) {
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
				cvPboPrimed = false;
				ScopedPixelPack pack(0);
				float readCv[kShaderRiteMaxCvOuts * 4]{};
				glReadPixels(0, 0, kShaderRiteMaxCvOuts, 1, GL_RGBA, GL_FLOAT, readCv);
				for (int i = 0; i < kShaderRiteMaxCvOuts; ++i) {
					float v = readCv[i * 4];
					if (!std::isfinite(v)) v = 0.f;
					m.cvOutputValues[i].store(v, std::memory_order_relaxed);
				}
			}
		}
	}


};

// Monospace GLSL code editor overlay with Image / Common / Buffer A-D / CV / Sound tabs & line-number gutter.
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

struct ShaderRiteEditor : ui::MenuOverlay {
	struct Card : widget::OpaqueWidget {
		ShaderRiteEditor* owner = nullptr;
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
	ShaderRiteDoc draft, base;
	bool fileImported = false;
	bool filePathEdited = false;
	std::function<void(const std::string&)> onExportedFile;
	int activeTab = 0; // 0=Image, 1=Common, 2..5=Buffer A..D, 6=CV, 7=Sound
	float wheel = 0.f;
	bool focusField = true;
	std::string infoMsg;

	widget::ZoomWidget* viewport = new widget::ZoomWidget;
	Card* card = new Card;
	ShaderCodeField* field = new ShaderCodeField;
	Choice* tabBtns[8]{};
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
		if (t == 0) return draft.imageCode;
		if (t == 1) return draft.commonCode;
		if (t < 6) return draft.bufferCode[t-2];
		return t == 6 ? draft.cvCode : draft.soundCode;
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
		if (!validShaderPassSizes(draft)) {
			infoMsg = "Pass exceeds 64 KiB limit";
			return;
		}
		if (auto* m = sc::findModule<ShaderRite>(moduleId)) {
			// Merge code edits onto latest live doc so concurrent menu/panel toggles aren't clobbered.
			ShaderRiteDoc merged = m->getDoc();
			if (fileImported) {
				if (!(merged == base)) { infoMsg = "Source changed. Reopen before importing."; return; }
				merged = draft;
			} else if (!mergeShaderEdits(base, draft, merged)) {
				infoMsg = "Pass changed externally. Copy edits and reopen.";
				return;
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
			base = draft = m->getDoc();
			if (field->text != tabCode(activeTab)) field->setText(tabCode(activeTab));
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
		static constexpr const char* hints[8] = {
			"Image: mainImage(out vec4 color, in vec2 pixel) / iBufferA..D current frame / iFeedback previous Image",
			"Common: shared functions and constants for every pass / no mainImage / compiler source 1",
			"A: iFeedback = previous A / B,C,D previous / BUF A jack",
			"B: iFeedback = previous B / A current / C,D previous",
			"C: iFeedback = previous C / A,B current / D previous",
			"D: iFeedback = previous D / A,B,C current",
			"CV: float mainCV(int ch) / channels 0..31 / leave empty for auto-probe",
			"Sound: vec2 mainSound(int samp, float time) / stereo L/R audio"
		};
		nvgSave(vg);
		nvgIntersectScissor(vg, 12.f, 0.f, std::max(0.f, card->box.size.x - 24.f), card->box.size.y);
		drawText(vg, {14.f, 44.f}, hints[activeTab], 10.f, NVG_ALIGN_LEFT, rgb(0xb0b0b6));

		// Live compiler error / status bar above bottom buttons
		std::string statusLine = infoMsg;
		bool isErr = false;
		if (auto* m = sc::findModule<ShaderRite>(moduleId)) {
			std::lock_guard<std::mutex> lock(m->statusMutex);
			const auto& status = m->status;
			std::string err = activeTab == 0 ? status.imageError :
				activeTab == 1 ? status.firstBufferError() :
				activeTab < 6 ? status.bufferErrors[activeTab-2] :
				activeTab == 6 ? status.cvError : status.soundError;
			if (activeTab == 1 && err.empty())
				err = !status.imageError.empty() ? status.imageError : !status.cvError.empty() ? status.cvError : status.soundError;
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
		const float tabW = (w - 24.f - 7.f*4.f) / 8.f;
		for (int i = 0; i < 8; ++i) tabBtns[i]->box = {{12.f + i * (tabW + 4.f), 10.f}, {tabW, 22.f}};
		btnLoadFile->box = {{102.f, h - 34.f}, {94.f, 24.f}};
		btnSaveFile->box = {{202.f, h - 34.f}, {96.f, 24.f}};
		field->box = {{12.f, 56.f}, {w - 24.f, h - 114.f}};
		btnCancel->box = {{12.f, h - 34.f}, {84.f, 24.f}};
		btnApply->box = {{w - 224.f, h - 34.f}, {100.f, 24.f}};
		btnApplyClose->box = {{w - 118.f, h - 34.f}, {106.f, 24.f}};
	}

	explicit ShaderRiteEditor(ShaderRite* m, std::function<void(const std::string&)> onExported = {})
		: moduleId(m->id), draft(m->getDoc()), base(draft), onExportedFile(std::move(onExported)) {
		card->owner = this;
		card->box.size = {720.f, 460.f};
		addChild(viewport);
		viewport->addChild(card);

		static constexpr const char* tabNames[8] = {"Image", "Common", "Buffer A", "Buffer B", "Buffer C", "Buffer D", "CV", "Sound"};
		for (int i = 0; i < 8; ++i) {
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
			ShaderRiteDoc next = draft;
			if (readShaderRiteFileBounded(p, next, err)) {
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
			auto out = draft;
			auto* live = sc::findModule<ShaderRite>(moduleId);
			if (!live) return;
			if (fileImported && !(live->getDoc() == base)) { infoMsg = "Source changed. Reopen before exporting."; return; }
			if (!fileImported) {
				out = live->getDoc();
				if (!mergeShaderEdits(base, draft, out)) { infoMsg = "Pass changed externally"; return; }
			}
			if (writeShaderRiteFile(p, out, infoMsg)) {
				draft.filePath = p;
				draft.name = std::filesystem::u8path(p).stem().u8string();
				filePathEdited = true;
				infoMsg = "Exported (click Apply to link)";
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

struct ShaderRitePanel : EvaluationPanel<VideoNode, ShaderRiteState> {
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
		ShaderRite* source = nullptr;
		StatusDisplay(Vec pos, Vec size, ShaderRite* m) : source(m) { box = {pos, size}; }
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
				const int passes = source->passCount.load(std::memory_order_relaxed);
				if (passes > 1) badges += string::f("%d-PASS ", passes);
				if (source->imageFeedbackAtomic.load(std::memory_order_relaxed)) badges += "FB ";
				if (banks > 0) badges += string::f("+%d CV ", banks * 8);
				if (source->hasCustomSoundAtomic.load(std::memory_order_relaxed)) badges += "SND";

				std::lock_guard<std::mutex> lock(source->statusMutex);
				if (!source->status.imageError.empty()) {
					sub = "IMG: " + source->status.imageError;
					hasErr = true;
				} else if (auto error = source->status.firstBufferError(); !error.empty()) {
					sub = error;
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
		ShaderRite* source = nullptr;
		CenterBadge(Vec pos, Vec size, ShaderRite* m) : source(m) { box = {pos, size}; }
		void draw(const DrawArgs& args) override {
			auto* vg = args.vg;
			const int banks = source ? source->expanderBanks.load(std::memory_order_relaxed) : 0;
			const bool snd = source && source->soundConnected.load(std::memory_order_relaxed);
			const int passes = source ? source->passCount.load(std::memory_order_relaxed) : 1;
			drawText(vg, {box.size.x * 0.5f, 15.f}, string::f("%d-PASS", passes), 8.5f, NVG_ALIGN_CENTER,
				passes > 1 ? brandRed(true) : rgb(0xd0d0d4), "ShareTechMono-Regular.ttf");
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
		auto* m = static_cast<ShaderRite*>(module);
		if (!m || m->id < 0 || APP->scene->getFirstDescendantOfType<ShaderRiteEditor>()) return;
		const int64_t id = m->id;
		APP->scene->addChild(new ShaderRiteEditor(m, [id](const std::string& exportedPath) {
			if (auto* p = findPanel(id)) p->syncWatchedFile(exportedPath);
		}));
	}

	void linkGlslFile() {
		auto* m = static_cast<ShaderRite*>(module);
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
		auto* m = static_cast<ShaderRite*>(module);
		if (!m) return;
		auto* filters = osdialog_filters_parse("GLSL Shader:glsl,frag");
		char* path = osdialog_file(OSDIALOG_SAVE, nullptr, "shader_rite.glsl", filters);
		osdialog_filters_free(filters);
		if (!path) return;
		std::string p(path);
		std::free(path);
		ShaderRiteDoc d = m->getDoc();
		std::string error;
		if (!writeShaderRiteFile(p, d, error)) {
			std::lock_guard<std::mutex> lock(m->statusMutex);
			m->status.fileError = error;
			return;
		}
		d.filePath = p;
		d.name = std::filesystem::u8path(p).stem().u8string();
		m->editDoc(d, "export shader file");
		syncWatchedFile(p);
	}

	static void toggleBuffer(ShaderRite* mod, int i) {
		if (!mod) return;
		auto d = mod->getDoc();
		d.enabled[i] = !d.enabled[i];
		if (d.enabled[i] && d.bufferCode[i].empty()) {
			d.bufferCode[i] =
				"// Read the previous frame of this pass when feedback is enabled\n"
				"void mainImage(out vec4 fragColor, in vec2 fragCoord) {\n"
				"    vec2 uv = fragCoord / iResolution.xy;\n"
				"    vec4 prev = texture(iFeedback, uv) * 0.96;\n"
				"    vec4 src = iChannelConnected.x > 0.5 ? texture(iChannel0, uv) : vec4(0.0);\n"
				"    fragColor = max(prev, src);\n"
				"}\n";
		}
		mod->editDoc(d, std::string("toggle ") + riteBufferNames[i]);
	}

	void loadFromPath(const std::string& p, bool pushUndo) {
		auto* m = static_cast<ShaderRite*>(module);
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
		ShaderRiteDoc d = m->getDoc();
		std::string err;
		if (!readShaderRiteFileBounded(p, d, err, nullptr, !pushUndo)) {
			// A temporary lock may disappear without changing the last-write timestamp.
			if (!pushUndo) nextFilePoll = APP->window->getFrameTime() + 1.;
			std::lock_guard<std::mutex> lock(m->statusMutex);
			m->status.fileError = err;
			return;
		}
		watchedFileMissing = false;
		watchedPath = p;
		lastFileWrite = mt;
		hasWatchedTime = true;
		d.filePath = p;
		d.name = fpath.stem().u8string();
		if (pushUndo) m->editDoc(d, "load shader file");
		else m->setDoc(d);
	}

	void openPresetMenu() {
		auto* m = static_cast<ShaderRite*>(module);
		if (!m) return;
		const int64_t id = m->id;
		ui::Menu* menu = createMenu();
		menu->addChild(createMenuLabel("Starter shaders"));
		const auto& presets = shaderRitePresets();
		for (int i = 0; i < int(presets.size()); ++i) {
			menu->addChild(createMenuItem(presets[i].name, presets[i].extra[0][0] ? "5-Pass" : presets[i].bufferAEnabled ? "2-Pass" : "",
				[id, i] {
					if (auto* mod = sc::findModule<ShaderRite>(id)) {
						mod->editDoc(shaderRiteDocFromPreset(i), "select shader preset");
						mod->triggerReset();
					}
				}));
		}
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Blank Shadertoy template", "", [id] {
			if (auto* mod = sc::findModule<ShaderRite>(id)) {
				ShaderRiteDoc d;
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

	static ShaderRitePanel* findPanel(int64_t id) {
		return (APP && APP->scene && APP->scene->rack)
			? dynamic_cast<ShaderRitePanel*>(APP->scene->rack->getModule(id)) : nullptr;
	}

	void openFileMenu() {
		auto* m = static_cast<ShaderRite*>(module);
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
				if (auto* mod = sc::findModule<ShaderRite>(id)) {
					auto nd = mod->getDoc();
					nd.filePath.clear();
					mod->editDoc(nd, "unlink shader file");
				}
			}));
		}
	}

	explicit ShaderRitePanel(ShaderRite* m) : EvaluationPanel(m, 24, "Shader Rite") {
		// Top glass status display (y=44..78)
		addChild(new Section({{inset, 44.f}, {336.f, 34.f}}, Section::Glass));
		addChild(new StatusDisplay({inset, 44.f}, {336.f, 34.f}, m));

		// Action button strip (y=80..104)
		actionButton(*this, {{12.f, 80.f}, {24.f, 24.f}}, [] { return "EDIT"; }, [this] { openEditor(); })->symbol("edit", true);
		actionButton(*this, {{42.f, 80.f}, {127.f, 24.f}}, [] { return "Presets"; }, [this] { openPresetMenu(); }, true)->symbol("library_books");
		actionButton(*this, {{175.f, 80.f}, {96.f, 24.f}}, [m] {
			return (m && m->hasFilePathAtomic.load(std::memory_order_relaxed)) ? "File •" : "File";
		}, [this] { openFileMenu(); }, true)->symbol("folder_open");
		actionButton(*this, {{277.f, 80.f}, {71.f, 24.f}}, [m] {
			return (m && m->bufferAEnabledAtomic.load(std::memory_order_relaxed)) ? "BUF A ON" : "BUF A OFF";
		}, [id = m ? m->id : -1] {
			toggleBuffer(sc::findModule<ShaderRite>(id), 0);
		});

		// Two 5-row CV parameter banks (y=108..278, row pitch 34 px)
		addChild(new Section({{12.f, 108.f}, {164.f, 170.f}}, Section::Controls, 5));
		addChild(new Section({{184.f, 108.f}, {164.f, 170.f}}, Section::Controls, 5));

		auto accentFn = []() -> const sc::AccentSpec& { return sc::kSignalCultRed; };
		constexpr float rowY[5] = {125.f, 159.f, 193.f, 227.f, 261.f};

		// Left bank: P1..P4 + SPEED
		static constexpr const char* leftLabels[5] = {"P1", "P2", "P3", "P4", "SPEED"};
		const int leftParamIds[5] = {ShaderRite::P1, ShaderRite::P2, ShaderRite::P3, ShaderRite::P4, ShaderRite::SPEED};
		const int leftCvInIds[5] = {ShaderRite::P1_IN, ShaderRite::P2_IN, ShaderRite::P3_IN, ShaderRite::P4_IN, ShaderRite::SPEED_IN};
		for (int r = 0; r < 5; ++r) {
			const int pid = leftParamIds[r];
			addInput(createInputCentered<CvPort>({31.f, rowY[r]}, m, leftCvInIds[r]));
			auto knobs = sc::ui::addCvKnobPair(*this, {149.f, rowY[r]}, m, pid, ShaderRite::P1_CV + pid,
				[m, pid] { return m ? m->knobVisual(pid) : sc::ui::CvKnobVisualState{}; }, accentFn);
			registerCvRow(getInput(leftCvInIds[r]), 149.f, knobs);
			addChild(new Caption({49.f, rowY[r]}, leftLabels[r], NVG_ALIGN_LEFT));
		}

		// Right bank: P5..P8 + RST / HOLD row
		static constexpr const char* rightLabels[4] = {"P5", "P6", "P7", "P8"};
		for (int r = 0; r < 4; ++r) {
			const int pid = ShaderRite::P5 + r;
			addInput(createInputCentered<CvPort>({203.f, rowY[r]}, m, ShaderRite::P5_IN + r));
			auto knobs = sc::ui::addCvKnobPair(*this, {321.f, rowY[r]}, m, pid, ShaderRite::P1_CV + pid,
				[m, pid] { return m ? m->knobVisual(pid) : sc::ui::CvKnobVisualState{}; }, accentFn);
			registerCvRow(getInput(ShaderRite::P5_IN + r), 321.f, knobs);
			addChild(new Caption({221.f, rowY[r]}, rightLabels[r], NVG_ALIGN_LEFT));
		}

		// Row 4 right: RST trigger jack + momentary RST param button (Take-recorded) + HOLD toggle
		addInput(createInputCentered<CvPort>({203.f, rowY[4]}, m, ShaderRite::RST_IN));
		addParam(createParamCentered<MomentaryRoundButton>({234.f, rowY[4]}, m, ShaderRite::RST_BUTTON));
		addChild(new Caption({251.f, rowY[4]}, "RST", NVG_ALIGN_LEFT));
		addParam(createParamCentered<MapSwitch>({292.f, rowY[4]}, m, ShaderRite::HOLD_BUTTON));
		addChild(new Caption({309.f, rowY[4]}, "HOLD", NVG_ALIGN_LEFT));

		// Bottom I/O bar (symmetric: 134 px left video inputs, 56 px center glass, 134 px right outputs)
		inputSection(4);
		videoIn(ShaderRite::CH0, 0, "CH 0");
		videoIn(ShaderRite::CH1, 1, "CH 1");
		videoIn(ShaderRite::CH2, 2, "CH 2");
		videoIn(ShaderRite::CH3, 3, "CH 3");

		addChild(new Section({{152.f, ioTop}, {56.f, ioHeight}}, Section::Glass));
		addChild(new CenterBadge({152.f, ioTop}, {56.f, ioHeight}, m));

		outputSection(4);
		videoOutput(ShaderRite::OUT_BUFA, 0, 4, "BUF A");
		videoOutput(ShaderRite::OUT_VIDEO, 1, 4, "OUT");
		signalOut(ShaderRite::OUT_AUDIO_L, 2, 4, "L");
		signalOut(ShaderRite::OUT_AUDIO_R, 3, 4, "R");
	}

	void step() override {
		EvaluationPanel::step();
		auto* m = static_cast<ShaderRite*>(module);
		if (!m) return;
		const double now = APP->window->getFrameTime();
		// Rack steps offscreen modules too. Use the same project clock, graph and
		// outlet cache as Monitor, never a second simulation on panel redraw.
		if (!m->isBypassed() && APP->window->win && glfwGetCurrentContext() == APP->window->win &&
				(m->cvOutMask.load(std::memory_order_relaxed) ||
				 (m->soundConnected.load(std::memory_order_acquire) && m->hasCustomSoundAtomic.load(std::memory_order_relaxed)))) {
			ScopedGlState guard;
			if (renderer.liveProgram.initialize())
				render(RenderContext{renderer.liveProgram, now}, 0);
		}
		if (now < nextFilePoll) return;
		nextFilePoll = now + 0.25;
		if (!m->hasFilePathAtomic.load(std::memory_order_relaxed)) {
			watchedPath.clear();
			hasWatchedTime = false;
			watchedFileMissing = false;
			return;
		}
		const std::string fp = m->getFilePath();
		if (fp.empty()) return;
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

	void appendContextMenu(ui::Menu* menu) override {
		EvaluationPanel::appendContextMenu(menu);
		auto* m = static_cast<ShaderRite*>(module);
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
		for (int i = 0; i < 4; ++i) {
			menu->addChild(createSubmenuItem(riteBufferNames[i],
				!d.active(i) ? "Off" : d.feedback[i] ? "On + feedback" : "On", [id, i](ui::Menu* sub) {
					sub->addChild(createCheckMenuItem("Enable pass", "",
						[id, i] { auto* mod = sc::findModule<ShaderRite>(id); return mod && mod->getDoc().active(i); },
						[id, i] { toggleBuffer(sc::findModule<ShaderRite>(id), i); }));
					sub->addChild(createCheckMenuItem("1-frame feedback (iFeedback)", "",
						[id, i] { auto* mod = sc::findModule<ShaderRite>(id); return mod && mod->getDoc().feedback[i]; },
						[id, i] {
							if (auto* mod = sc::findModule<ShaderRite>(id)) {
								auto next = mod->getDoc();
								next.feedback[i] = !next.feedback[i];
								mod->editDoc(next, std::string("toggle feedback for ") + riteBufferNames[i]);
							}
						}));
				}));
		}
		menu->addChild(createCheckMenuItem("Image 1-frame feedback (iFeedback)", "",
			[id] { auto* mod = sc::findModule<ShaderRite>(id); return mod && mod->imageFeedbackAtomic.load(std::memory_order_relaxed); },
			[id] {
				if (auto* mod = sc::findModule<ShaderRite>(id)) {
					auto nd = mod->getDoc();
					nd.imageFeedback = !nd.imageFeedback;
					mod->editDoc(nd, "toggle image feedback");
				}
			}));
		menu->addChild(createMenuItem("Clear buffers & reset time", "", [id] {
			if (auto* mod = sc::findModule<ShaderRite>(id)) mod->triggerReset();
		}));
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("Auto-CV probe source (when CV tab empty)",
			d.cvProbeSource == 0 ? "Image" : riteBufferNames[d.cvProbeSource-1], [id](ui::Menu* sub) {
				for (int i = 0; i <= 4; ++i)
					sub->addChild(createCheckMenuItem(i ? riteBufferNames[i-1] : "Image", "",
						[id, i] { auto* mod = sc::findModule<ShaderRite>(id); return mod && mod->getDoc().cvProbeSource == i; },
						[id, i] {
							if (auto* mod = sc::findModule<ShaderRite>(id)) {
								auto next = mod->getDoc();
								next.cvProbeSource = i;
								mod->editDoc(next, "CV probe source");
							}
						}));
			}));
	}
};

} // namespace video
