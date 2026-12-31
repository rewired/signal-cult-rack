#pragma once

#include "broken_fm_audio.hpp"

namespace video {

inline constexpr std::array brokenFmControls{
	EffectControl{"FREQUENCY", "Carrier frequency", .5f, 30.f, 8.f, " cycles/100 px"},
	EffectControl{"PHASE DEPTH", "Phase depth", 0.f, 4.f, .8f, " turns"},
	EffectControl{"SCAN ANGLE", "Scan angle", -180.f, 180.f, 0.f, "°"},
	EffectControl{"LINE WIDTH", "Line width", .25f, 5.f, 1.2f, " px"},
	EffectControl{"MIX", "Wet mix", 0.f, 1.f, 1.f, "%", 100.f},
	EffectControl{"FM DEV", "FM deviation", -12.f, 12.f, 4.f, " cycles/100 px"},
};
inline const std::vector<std::string> brokenFmSources{"Luma", "Inverted luma", "Edges", "Local contrast", "Luma + edges"};
inline const std::vector<std::string> brokenFmRender{"Lines", "Waveform"};
inline const std::vector<std::string> brokenFmModes{"PM", "FM"};
inline const std::vector<std::string> brokenFmCarriers{"Preset", "Sine", "Triangle", "Saw", "Square", "Noise", "Table", "Audio"};
inline const std::vector<std::string> brokenFmColors{"Preset", "Mono", "Input color", "RGB phase"};
inline const std::vector<std::string> brokenFmFeedbackModels{"Preset", "Sequential", "Finite"};
inline const std::vector<std::string> brokenFmRouting{"Preset", "Phase", "Modulation"};
inline const std::vector<std::string> brokenFmDropoutStages{"Preset", "Modulator", "Signal loop", "Output"};

enum FmAdvanced {
	CARRIER_PHASE, PWM, LINE_SOFT, MOD_GAIN, LUMA_GAIN, LUMA_BIAS, THRESHOLD, THRESHOLD_SOFT,
	RGB_OFFSET, BLACK, GAMMA, BRIGHTNESS, CONTRAST, EDGE_GAIN, LOCAL_CONTRAST, NOISE_DETAIL,
	INSTABILITY, PHASE_JITTER, SIGNAL_NOISE, FREQ_DRIFT, X_DRIFT, Y_DRIFT, LINE_JITTER, DRIFT_RATE,
	DROPOUT, TEAR, FEEDBACK_AMOUNT, FEEDBACK_DECAY, FEEDBACK_SHIFT, FEEDBACK_ANGLE, FEEDBACK_PHASE, PERSISTENCE,
	ADVANCED_COUNT
};

struct FmAdvancedControl {
	const char* key;
	EffectControl control;
};

inline constexpr std::array<FmAdvancedControl, ADVANCED_COUNT> brokenFmAdvanced{{
	{"carrierPhase", {"PHASE", "Carrier phase", -1.f, 1.f, 0.f, " turns"}},
	{"pwm", {"PWM", "Pulse width", .05f, .95f, .5f, "%", 100.f}},
	{"lineSoftness", {"SOFT", "Line softness", 0.f, 3.f, .75f, " px"}},
	{"modulationGain", {"MOD G", "Modulation gain", 0.f, 3.f, 1.f, "×"}},
	{"lumaGain", {"LUMA G", "Luma gain", 0.f, 3.f, 1.f, "×"}},
	{"lumaBias", {"LUMA B", "Luma bias", -1.f, 1.f, 0.f}},
	{"modThreshold", {"GATE", "Modulation gate", 0.f, 1.f, 0.f}},
	{"modSoftness", {"GATE S", "Gate softness", 0.f, 1.f, .1f}},
	{"rgbPhaseOffset", {"RGB Φ", "RGB phase offset", 0.f, .5f, .035f, " turns"}},
	{"blackLevel", {"BLACK", "Black level", -.5f, .5f, 0.f}},
	{"signalGamma", {"GAMMA", "Signal gamma", .25f, 4.f, 1.f}},
	{"brightness", {"BRIGHT", "Brightness", 0.f, 3.f, 1.f, "×"}},
	{"contrast", {"CONT", "Contrast", .25f, 4.f, 1.f, "×"}},
	{"edgeGain", {"EDGE G", "Edge gain", 0.f, 8.f, 2.5f, "×"}},
	{"localContrastGain", {"LOCAL", "Local contrast gain", 0.f, 8.f, 4.f, "×"}},
	{"noiseDetail", {"DETAIL", "Carrier noise detail", .25f, 8.f, 2.f, "×"}},
	{"instability", {"INSTAB", "Instability", 0.f, 1.f, 0.f, "%", 100.f}},
	{"phaseJitter", {"Φ JIT", "Phase jitter", 0.f, 1.f, 0.f, " turns"}},
	{"signalNoise", {"NOISE", "Broadband signal noise", 0.f, 1.f, 0.f, " turns"}},
	{"frequencyDrift", {"F DRFT", "Frequency drift", 0.f, 8.f, 0.f, " cycles/100 px"}},
	{"horizontalDrift", {"X DRFT", "Horizontal drift", 0.f, 120.f, 0.f, " px"}},
	{"verticalDrift", {"Y DRFT", "Vertical drift", 0.f, 120.f, 0.f, " px"}},
	{"lineJitter", {"L JIT", "Line jitter", 0.f, 40.f, 0.f, " px"}},
	{"driftRate", {"RATE", "Drift rate", .01f, 5.f, .22f, " Hz"}},
	{"dropout", {"DROP", "Dropout", 0.f, 1.f, 0.f, "%", 100.f}},
	{"lineTear", {"TEAR", "Scanline tear", 0.f, 120.f, 0.f, " px"}},
	{"feedbackAmount", {"FB", "Feedback amount", 0.f, 1.f, 0.f, "%", 100.f}},
	{"feedbackDecay", {"DECAY", "Feedback decay at 60 fps", 0.f, .99f, .9f, "%", 100.f}},
	{"feedbackDisplacement", {"SHIFT", "Feedback displacement at 60 fps", 0.f, 64.f, 0.f, " px"}},
	{"feedbackDisplacementAngle", {"FB ANG", "Feedback displacement angle", -180.f, 180.f, 0.f, "°"}},
	{"feedbackPhase", {"FB Φ", "Feedback phase", -1.f, 1.f, 0.f, " turns"}},
	{"phosphorPersistence", {"GLOW", "Phosphor half-life", 0.f, 3000.f, 0.f, " ms"}},
}};

struct BrokenFmPreset {
	std::string id;
	std::string name;
	std::array<float, brokenFmControls.size()> knobs{};
	std::array<float, ADVANCED_COUNT> advanced{};
	BrokenFmDraw draw;
	int feedbackWindow = 4;
	bool frequencyModulation = false;
	bool preview = false;
};

inline const std::vector<BrokenFmPreset>& brokenFmPresets() {
	static const auto presets = [] {
		std::vector<BrokenFmPreset> result;
		const std::string folder = asset::plugin(pluginInstance, "res/broken-fm/presets/");
		using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
		const Json index(json_load_file((folder + "index.json").c_str(), 0, nullptr), json_decref);
		size_t i;
		json_t* entry;
		json_array_foreach(index.get(), i, entry) {
			const char* id = json_string_value(json_object_get(entry, "id"));
			const char* file = json_string_value(json_object_get(entry, "file"));
			if (!id || !file)
				continue;
			const Json document(json_load_file((folder + file).c_str(), 0, nullptr), json_decref);
			const char* name = json_string_value(json_object_get(document.get(), "name"));
			json_t* params = json_object_get(document.get(), "parameters");
			if (!name || !json_is_object(params))
				continue;
			const auto number = [params](const char* key, float fallback = 0.f) {
				json_t* value = json_object_get(params, key);
				return json_is_number(value) ? static_cast<float>(json_number_value(value)) : fallback;
			};
			const auto option = [params](const char* key, std::initializer_list<const char*> names) {
				const char* value = json_string_value(json_object_get(params, key));
				const auto it = std::find_if(names.begin(), names.end(),
					[value](const char* name) { return value && std::strcmp(value, name) == 0; });
				return static_cast<int>(it - names.begin());
			};

			BrokenFmPreset preset;
			preset.id = id;
			preset.name = name;
			preset.knobs = {number("frequency", 8.f), number("phaseDepth", .8f),
				number("scanAngle"), number("lineWidth", 1.2f), 1.f, number("frequencyDeviation", 4.f)};
			preset.frequencyModulation = option("mode", {"pm", "fm"}) == 1;
			for (size_t i = 0; i < brokenFmAdvanced.size(); ++i)
				preset.advanced[i] = number(brokenFmAdvanced[i].key, brokenFmAdvanced[i].control.initial);
			auto& draw = preset.draw;
			const int wavetable = option("wavetable", {"harmonic", "folded", "formant"});
			draw.waveform = {2.f, number("seed"), static_cast<float>(wavetable)};
			draw.jitter = {0.f, number("lineJitterScale", 2.f), number("lineJitterSpeed", 7.f), number("timeJitter")};
			draw.cuts[1] = number("dropoutAngle") * 0.017453293f;
			draw.routing = {option("dropoutStage", {"modulator", "signal-loop", "output"}),
				option("feedbackInjection", {"phase", "modulation"}), option("feedbackModel", {"sequential", "finite"})};
			preset.feedbackWindow = clamp(static_cast<int>(number("feedbackWindow", 4.f)), 1, 8);
			draw.modes = {
				option("modSource", {"luma", "inverted-luma", "edges", "local-contrast", "luma-edges"}),
				option("signalRender", {"line", "waveform"}),
				option("carrierShape", {"sine", "triangle", "saw", "square", "noise", "wavetable", "audio"}),
				option("colorMode", {"mono", "input-color", "rgb-phase"}),
			};
			const bool usesMatrix = (number("audioAmount1") != 0.f && option("audioSource1", {"off"}) != 0)
				|| (number("audioAmount2") != 0.f && option("audioSource2", {"off"}) != 0)
				|| (number("audioAmount3") != 0.f && option("audioSource3", {"off"}) != 0)
				|| (number("audioAmount4") != 0.f && option("audioSource4", {"off"}) != 0);
			preset.preview = (draw.modes[2] == 5 && wavetable == 3) || number("timeJitter") || usesMatrix;
			result.push_back(std::move(preset));
		}
		return result;
	}();
	return presets;
}

struct BrokenFm : ResettableEffect<PresetCvModule<brokenFmControls.size() + ADVANCED_COUNT>> {
	enum { FREQUENCY, PHASE_DEPTH, ANGLE, LINE_WIDTH, MIX, SOURCE, RENDER, FM_DEVIATION, MODE, CARRIER,
		FIRST_ADVANCED, COLOR = FIRST_ADVANCED + ADVANCED_COUNT, FEEDBACK_MODEL, INJECTION, DROPOUT_STAGE, PARAMS };
	enum { VIDEO, MODULATION, FIRST_CV, FM_CV = FIRST_CV + 5, AUDIO, FIRST_ADVANCED_CV,
		RESET = FIRST_ADVANCED_CV + ADVANCED_COUNT, INPUTS };
	inline static constexpr std::array knobParams{FREQUENCY, PHASE_DEPTH, ANGLE, LINE_WIDTH, MIX, FM_DEVIATION};
	static constexpr int deviationControl = knobParams.size() - 1;
	dsp::ClockDivider sampleControls;
	std::atomic<const BrokenFmPreset*> preset{nullptr};
	BrokenFmAudio audio;

	BrokenFm() {
		config(PARAMS, INPUTS, 1, 0);
		configInput(VIDEO, "Video");
		configInput(MODULATION, "Modulation video");
		configInput(AUDIO, "Audio carrier (±5 V)");
		configInput(RESET, "Reset feedback, afterglow and animation trigger");
		configOutput(0, "Video");
		configBypass(VIDEO, 0);
		for (size_t i = 0; i < brokenFmControls.size(); ++i) {
			const auto& knob = brokenFmControls[i];
			configParam(knobParams[i], knob.min, knob.max, knob.initial, knob.name, knob.unit, 0.f, knob.displayScale);
			configInput(FIRST_CV + i, std::string(knob.name) + " CV");
		}
		for (size_t i = 0; i < brokenFmAdvanced.size(); ++i) {
			const auto& knob = brokenFmAdvanced[i].control;
			configParam(FIRST_ADVANCED + i, knob.min, knob.max, knob.initial, knob.name, knob.unit, 0.f, knob.displayScale);
			configInput(FIRST_ADVANCED_CV + i, std::string(knob.name) + " CV");
		}
		configSwitch(SOURCE, 0.f, brokenFmSources.size() - 1, 0.f, "Modulation source", brokenFmSources);
		configSwitch(RENDER, 0.f, brokenFmRender.size() - 1, 0.f, "Rendering", brokenFmRender);
		configSwitch(MODE, 0.f, 1.f, 0.f, "Modulation mode", brokenFmModes);
		configSwitch(CARRIER, 0.f, brokenFmCarriers.size() - 1, 0.f, "Carrier shape", brokenFmCarriers);
		configSwitch(COLOR, 0.f, brokenFmColors.size() - 1, 0.f, "Color mode", brokenFmColors);
		configSwitch(FEEDBACK_MODEL, 0.f, brokenFmFeedbackModels.size() - 1, 0.f, "Feedback model", brokenFmFeedbackModels);
		configSwitch(INJECTION, 0.f, brokenFmRouting.size() - 1, 0.f, "Feedback injection", brokenFmRouting);
		configSwitch(DROPOUT_STAGE, 0.f, brokenFmDropoutStages.size() - 1, 0.f, "Dropout stage", brokenFmDropoutStages);
		sampleControls.setDivision(16);
	}

	void processVideo(const ProcessArgs&) override {
		effectReset.process(getInput(RESET));
		audio.record(getInput(AUDIO));
		if (!sampleControls.process())
			return;
		for (size_t i = 0; i < brokenFmControls.size(); ++i) {
			const auto& knob = brokenFmControls[i];
			cv[i].update(getParam(knobParams[i]).getValue(), getInput(FIRST_CV + i),
				(knob.max - knob.min) / 10.f, knob.min, knob.max, knobParams[i] == ANGLE);
		}
		for (size_t i = 0; i < brokenFmAdvanced.size(); ++i) {
			const auto& knob = brokenFmAdvanced[i].control;
			cv[brokenFmControls.size() + i].update(getParam(FIRST_ADVANCED + i).getValue(),
				getInput(FIRST_ADVANCED_CV + i), (knob.max - knob.min) / 10.f, knob.min, knob.max,
				i == CARRIER_PHASE || i == FEEDBACK_PHASE || i == FEEDBACK_ANGLE);
		}
	}

	float value(int i) { return cv[i].value(getParam(knobParams[i]).getValue()); }
	float advanced(int i) { return cv[brokenFmControls.size() + i].value(getParam(FIRST_ADVANCED + i).getValue()); }
	int choice(int i) {
		const int maximum = static_cast<int>(getParamQuantity(i)->getMaxValue());
		return clamp(static_cast<int>(std::round(getParam(i).getValue())), 0, maximum);
	}

	int carrierShape(const BrokenFmPreset* selected) {
		const int carrier = choice(CARRIER);
		return clamp(carrier ? carrier - 1 : (selected ? selected->draw.modes[2] : 0), 0, 6);
	}

	int usePresetChoice(int param, int fallback) {
		const int i = choice(param);
		return i ? i - 1 : fallback;
	}

	bool parameterLocked(int param) const override {
		// Selectors interrupt the one-to-one mapping between parameters and CV controls.
		for (size_t i = 0; i < knobParams.size(); ++i)
			if (param == knobParams[i]) return cv[i].locked.load(std::memory_order_relaxed);
		return param >= FIRST_ADVANCED && param < COLOR &&
			cv[brokenFmControls.size() + param - FIRST_ADVANCED].locked.load(std::memory_order_relaxed);
	}

	void loadAdvanced(const BrokenFmPreset* selected) {
		for (size_t i = 0; i < brokenFmAdvanced.size(); ++i)
			setPresetControl(FIRST_ADVANCED + i, selected ? selected->advanced[i] : brokenFmAdvanced[i].control.initial,
				brokenFmControls.size() + i);
		for (int param = COLOR; param < PARAMS; ++param)
			getParamQuantity(param)->setValue(0.f);
	}

	void applyPreset(const BrokenFmPreset* selected) {
		for (size_t i = 0; i < brokenFmControls.size(); ++i)
			setPresetControl(knobParams[i], selected ? selected->knobs[i] : brokenFmControls[i].initial, i);
		getParamQuantity(SOURCE)->setValue(selected ? selected->draw.modes[0] : 0);
		getParamQuantity(RENDER)->setValue(selected ? selected->draw.modes[1] : 0);
		getParamQuantity(MODE)->setValue(selected && selected->frequencyModulation ? 1.f : 0.f);
		getParamQuantity(CARRIER)->setValue(0.f);
		loadAdvanced(selected);
		preset.store(selected);
	}

	json_t* dataToJson() override {
		json_t* data = PresetCvModule::dataToJson();
		json_object_set_new(data, "advancedControls", json_true());
		if (const auto* selected = preset.load())
			json_object_set_new(data, "preset", json_string(selected->id.c_str()));
		return data;
	}

	void dataFromJson(json_t* data) override {
		PresetCvModule::dataFromJson(data);
		const char* id = json_string_value(json_object_get(data, "preset"));
		const auto& presets = brokenFmPresets();
		const auto it = std::find_if(presets.begin(), presets.end(), [id](const BrokenFmPreset& item) {
			return id && item.id == id;
		});
		const auto* selected = it == presets.end() ? nullptr : &*it;
		if (!json_is_true(json_object_get(data, "advancedControls")))
			loadAdvanced(selected);
		preset.store(selected);
	}

	void onReset(const ResetEvent& event) override {
		ResettableEffect::onReset(event);
		preset.store(nullptr);
	}
};

#ifdef SC_CHAIN_PROFILE
inline thread_local bool profilingFm = false;
#endif

struct BrokenFmState : SampledState {
	bool samplesOnly(int port) const override {
		return SampledState::samplesOnly(port) && static_cast<BrokenFm*>(module)->value(BrokenFm::MIX)!=0.f;
	}
	VideoProgram prefix, seed, carrier, tapProgram, historyProgram, persistenceProgram, mixProgram;

	static const VideoProgram& specialized(const RenderContext& context, VideoProgram& program, Pass pass) {
		return program.initialize(fragmentSource, int(pass)) ? program : context.program;
	}

	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port < 2; }
	BrokenFmAudioTexture audioTexture;
	std::array<RenderTarget, 8> history;
	std::array<RenderTarget, 2> taps;
	std::array<RenderTarget, 2> phosphor;
	RenderTarget wet;
	Size historySize;
	Size phosphorSize;
	int historyHead = 0;
	int historyCount = 0;
	int phosphorHead = -1;
	int idlePhosphor=0;
	bool historyFinite = false;
	double memoryTime = std::numeric_limits<double>::quiet_NaN();
	double animationOrigin = 0.;
	const BrokenFmPreset* previousPreset = nullptr;

	void clearMemory() {
		historyCount = 0;
		historyHead = 0;
		phosphorHead = -1;
		memoryTime = std::numeric_limits<double>::quiet_NaN();
	}

	void resetVideo() override {
		clearMemory();
		animationOrigin = std::numeric_limits<double>::quiet_NaN();
	}

	void setAdvanced(BrokenFm& effect, BrokenFmDraw& draw, double time) {
		auto v = [&effect](int i) { return effect.advanced(i); };
		draw.modulation = {v(LUMA_GAIN), v(LUMA_BIAS), v(EDGE_GAIN), v(LOCAL_CONTRAST)};
		draw.phase = {v(CARRIER_PHASE), v(MOD_GAIN), v(THRESHOLD), v(THRESHOLD_SOFT)};
		draw.carrier = {v(LINE_SOFT), v(PWM), v(RGB_OFFSET), effect.value(BrokenFm::MIX)};
		draw.grade = {v(BLACK), v(CONTRAST), v(GAMMA), v(BRIGHTNESS)};
		draw.waveform[0] = v(NOISE_DETAIL);
		draw.instability = {static_cast<float>(std::fmod(time, 16384.0)), v(INSTABILITY), v(PHASE_JITTER), v(SIGNAL_NOISE)};
		draw.drift = {v(FREQ_DRIFT), v(X_DRIFT), v(Y_DRIFT), v(DRIFT_RATE)};
		draw.jitter[0] = v(LINE_JITTER);
		draw.cuts[0] = v(DROPOUT);
		draw.cuts[2] = v(TEAR);
		const float angle = v(FEEDBACK_ANGLE) * 0.017453293f;
		const float displacement = v(FEEDBACK_SHIFT);
		draw.feedback = {v(FEEDBACK_AMOUNT), v(FEEDBACK_PHASE),
			std::cos(angle) * displacement, std::sin(angle) * displacement};
		draw.modes[3] = effect.usePresetChoice(BrokenFm::COLOR, draw.modes[3]);
		draw.routing[0] = effect.usePresetChoice(BrokenFm::DROPOUT_STAGE, draw.routing[0]);
		draw.routing[1] = effect.usePresetChoice(BrokenFm::INJECTION, draw.routing[1]);
		draw.routing[2] = effect.usePresetChoice(BrokenFm::FEEDBACK_MODEL, draw.routing[2]);
	}

	bool prepareFeedback(const RenderContext& context, Size size, BrokenFmDraw& draw, int window, float decay) {
		const bool finite = draw.routing[2] == 1;
		if (historySize != size || historyFinite != finite || draw.feedback[0] == 0.f) {
			for (auto& target : history)
				target.release();
			for (auto& target : taps)
				target.release();
			historyCount = 0;
			historyHead = 0;
			historySize = size;
			historyFinite = finite;
		}
		if (!historyCount)
			return true;
		if (!finite) {
			draw.history = history[(historyHead + 1) % 2].texture;
			return true;
		}
		const int used = std::min(historyCount, window);
		float total = 0.f;
		for (int i = 0; i < used; ++i)
			total += std::pow(decay, i);
		for (int i = 0; i < used; ++i) {
			auto& target = taps[i % 2];
			if (!target.resize(size, GL_RG16F))
				return false;
			glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
			glViewport(0, 0, size.width, size.height);
			const Texture tap = history[(historyHead + 7 - i) % 8].texture;
			specialized(context, tapProgram, Pass::FmHistoryTap).draw(Pass::FmHistoryTap, size, tap, draw.history, 0,
				draw.feedback[2] * (i + 1), draw.feedback[3] * (i + 1), 0.f, std::pow(decay, i) / total);
			draw.history = target.texture;
		}
		return true;
	}

	Texture integrateFm(const RenderContext& context, Texture image, Texture modulation,
		float angle, bool angleCv, BrokenFmDraw& draw) {
		const Size size = image.size;
		const auto field = scanField(size, angle, angleCv);
		const Size atlas = field.size;
		draw.fm[0] = atlas.width;
		draw.fm[1] = atlas.height;
		draw.fm[2] = field.step;

		auto* front = &targets[1];
		auto* back = &targets[2];
		const bool wet = draw.routing[1] == 1 && draw.history.id;
		const GLint format = wet ? GL_RG32F : GL_R32F;
		if (!front->resize(atlas, format) || !back->resize(atlas, format))
			return {};
		glViewport(0, 0, atlas.width, atlas.height);
		glBindFramebuffer(GL_FRAMEBUFFER, front->fbo);
		specialized(context, seed, Pass::BrokenFmSeed).draw(Pass::BrokenFmSeed, size, image, modulation, 0, 0.f, 0.f, angle, 0.f, {}, {}, &draw);
#ifdef SC_CHAIN_PROFILE
		struct ProfileScan {
			ProfileScan() { profilingFm = true; }
			~ProfileScan() { profilingFm = false; }
		} profile;
#endif
		// Exact integer reads from the R32F/RG32F atlas. Keep the two binary
		// additions in their original order when paired scan is enabled.
		static constexpr char scanSource[] = R"GLSL(#version 130
uniform sampler2D image;
uniform vec3 controls;
uniform float extra;
vec2 stepAt(ivec2 p, int stride) {
	vec2 x = texelFetch(image, p, 0).rg;
	if (p.x >= stride)
		x += texelFetch(image, p - ivec2(stride, 0), 0).rg;
	return x;
}
void main() {
	ivec2 p = ivec2(gl_FragCoord.xy);
	int stride = int(extra);
	vec2 sum = stepAt(p, stride);
	if (controls.x > 0. && p.x >= 2 * stride)
		sum += stepAt(p - ivec2(2 * stride, 0), stride);
	gl_FragColor = vec4(sum, 0., 1.);
}
)GLSL";
		const auto& scan = GLEW_VERSION_3_0 && prefix.initialize(scanSource) ? prefix : context.program;
		return runScanPrefix(scan, front, back, wet);
	}

	Frame renderNode(const RenderContext& context, int) override {
		auto* effect = static_cast<BrokenFm*>(module);
		const Frame image = readSampledVideo(getInput(BrokenFm::VIDEO), context);
		const float mix = effect->value(BrokenFm::MIX);
		if (!image.texture.id || image.error || effect->isBypassed() || mix == 0.f) {
			clearMemory();
			return GrayExpansion{}.forward(image,targets[0]);
		}
		const Frame modulation = readSampledVideo(getInput(BrokenFm::MODULATION), context);
		if (modulation.error)
			return modulation;

		const Size size = image.texture.size;
		auto& target = targets[0];
		if (!target.resize(size, GL_RGBA16))
			return {{}, "Could not allocate the video frame"};
		const auto* preset = effect->preset.load();
		auto draw = preset ? preset->draw : BrokenFmDraw{};
		const bool fm = effect->choice(BrokenFm::MODE) == 1;
		const float angle = effect->value(BrokenFm::ANGLE) * 0.017453293f;
		draw.modes[0] = effect->choice(BrokenFm::SOURCE);
		draw.modes[1] = effect->choice(BrokenFm::RENDER);
		draw.modes[2] = effect->carrierShape(preset);
		draw.fm[3] = effect->value(BrokenFm::deviationControl);
		if (!std::isfinite(animationOrigin))
			animationOrigin = context.time;
		const double elapsedAnimation = context.time - animationOrigin;
		setAdvanced(*effect, draw, elapsedAnimation);
		if (previousPreset != preset) {
			clearMemory();
			previousPreset = preset;
		}
		const double elapsed = std::isfinite(memoryTime) ? std::max(0.0, context.time - memoryTime) : 1.0 / 60.0;
		memoryTime = context.time;
		const float decay = effect->advanced(FEEDBACK_DECAY);
		if (!prepareFeedback(context, size, draw, preset ? preset->feedbackWindow : 4, decay))
			return {{}, "Could not allocate FM feedback"};
		Texture integral;
		if (fm && draw.fm[3] != 0.f && draw.phase[1] != 0.f) {
			integral = integrateFm(context, image.texture, modulation.texture, angle,
				effect->cv[BrokenFm::ANGLE].connected.load(std::memory_order_relaxed), draw);
			if (!integral.id)
				return {{}, "Could not allocate the FM scan field"};
		} else if (!fm) {
			targets[1].release();
			targets[2].release();
		}
		Texture audio;
		if (draw.modes[2] == 6) {
			audio = audioTexture.upload(effect->audio);
			draw.audio = {static_cast<float>(audio.size.width), static_cast<float>(audio.size.height),
				static_cast<float>(std::fmod(elapsedAnimation, 4.0))};
		}
		const float persistence = effect->advanced(PERSISTENCE);
		RenderTarget* emission = &target;
		if (persistence > 0.f) {
			idlePhosphor=0;
			if (!wet.resize(size, GL_RGBA16))
				return {{}, "Could not allocate FM phosphor signal"};
			emission = &wet;
			draw.carrier[3] = 1.f;
		} else {
			if(idlePhosphor<30 && ++idlePhosphor==30){
				for (auto& buffer : phosphor) buffer.release();
				wet.release();
			}
			phosphorHead = -1;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, emission->fbo);
		glViewport(0, 0, size.width, size.height);
		const float frequency = effect->value(BrokenFm::FREQUENCY);
		const float depth = effect->value(BrokenFm::PHASE_DEPTH);
		specialized(context, carrier, Pass::BrokenFm).draw(Pass::BrokenFm, size, image.texture, modulation.texture, fm, frequency, depth, angle,
			effect->value(BrokenFm::LINE_WIDTH), integral, audio, &draw);
		if (draw.feedback[0] > 0.f) {
			auto& write = history[historyHead];
			if (!write.resize(size, GL_RG16F))
				return {{}, "Could not allocate FM history frame"};
			const float frameDelta = static_cast<float>(elapsed * 60.0);
			if (draw.routing[2] == 0) {
				draw.feedback[2] *= frameDelta;
				draw.feedback[3] *= frameDelta;
			}
			glBindFramebuffer(GL_FRAMEBUFFER, write.fbo);
			glViewport(0, 0, size.width, size.height);
			specialized(context, historyProgram, Pass::FmHistory).draw(Pass::FmHistory, size, image.texture, modulation.texture, fm, frequency, depth, angle,
				std::pow(decay, frameDelta), integral, audio, &draw);
			const int capacity = draw.routing[2] == 1 ? 8 : 2;
			historyHead = (historyHead + 1) % capacity;
			historyCount = std::min(historyCount + 1, capacity);
		}
		if (persistence > 0.f) {
			if (phosphorSize != size) {
				phosphorSize = size;
				phosphorHead = -1;
			}
			const int next = phosphorHead == 0 ? 1 : 0;
			auto& write = phosphor[next];
			if (!write.resize(size, GL_RGBA16))
				return {{}, "Could not allocate FM afterglow frame"};
			glBindFramebuffer(GL_FRAMEBUFFER, write.fbo);
			glViewport(0, 0, size.width, size.height);
			const Texture prior = phosphorHead >= 0 ? phosphor[phosphorHead].texture : Texture{};
			const float retention = static_cast<float>(std::exp2(-1000.0 * elapsed / persistence));
			specialized(context, persistenceProgram, Pass::FmPersistence).draw(Pass::FmPersistence, size, wet.texture, prior, 0, 0.f, 0.f, 0.f, retention);
			phosphorHead = next;
			if (mix == 1.f)
				return {write.texture, nullptr};
			glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
			specialized(context, mixProgram, Pass::FmMix).draw(Pass::FmMix, size, image.texture, write.texture, 0, 0.f, 0.f, 0.f, mix);
		}
		return {target.texture, nullptr};
	}

	void releaseState() override {
		prefix.release();
		seed.release();
		carrier.release();
		tapProgram.release();
		historyProgram.release();
		persistenceProgram.release();
		mixProgram.release();
		audioTexture.release();
		for (auto& target : history)
			target.release();
		for (auto& target : taps)
			target.release();
		for (auto& target : phosphor)
			target.release();
		wet.release();
		clearMemory();
	}
};

struct BrokenFmPanel : EvaluationPanel<VideoNode, BrokenFmState> {
	using Adapter = EvaluationPanel<VideoNode, BrokenFmState>;
	BrokenFmPanel(BrokenFm* effect) : Adapter(effect, 48, "Broken FM", "broken-fm") {
		controlBank(inset, 216.f, 5, "SCAN / FM");
		for (int i = 0; i < BrokenFm::deviationControl; ++i)
			cvRow<LockableCvKnob>(effect, i, BrokenFm::FIRST_CV + i, effect ? &effect->cv[i] : nullptr, i, brokenFmControls[i].caption, 1.f, 0.f, bodyTop, i == 4 ? 104.f : 156.f);
		cvRow<LockableCvKnob>(effect, BrokenFm::FM_DEVIATION, BrokenFm::FM_CV,
			effect ? &effect->cv[BrokenFm::deviationControl] : nullptr, 4,
			brokenFmControls[BrokenFm::deviationControl].caption, 1.f, 106.f, bodyTop, 110.f);
		selectionButton(*this, Vec(12, lowerChoiceY - choicePitch), Vec(97, choiceHeight), [effect] {
			return brokenFmSources[effect ? effect->choice(BrokenFm::SOURCE) : 0];
		}, [effect] { if (effect) parameterMenu(effect, BrokenFm::SOURCE, brokenFmSources); });
		selectionButton(*this, Vec(113, lowerChoiceY - choicePitch), Vec(72, choiceHeight), [effect] {
			if (effect && effect->carrierShape(effect->preset.load()) == 6)
				return brokenFmRender[1];
			return brokenFmRender[effect ? effect->choice(BrokenFm::RENDER) : 0];
		}, [effect] {
			if (effect && effect->carrierShape(effect->preset.load()) != 6)
				parameterMenu(effect, BrokenFm::RENDER, brokenFmRender);
		});
		selectionButton(*this, Vec(189, lowerChoiceY - choicePitch), Vec(39, choiceHeight), [effect] {
			return brokenFmModes[effect ? effect->choice(BrokenFm::MODE) : 0];
		}, [effect] { if (effect) parameterMenu(effect, BrokenFm::MODE, brokenFmModes); });
		selectionButton(*this, Vec(12, lowerChoiceY), Vec(147, choiceHeight), [effect] {
			const auto* preset = effect ? effect->preset.load() : nullptr;
			if (!preset)
				return std::string("Factory presets");
			return preset->name;
		}, [this] { if (module) presetMenu(createMenu()); })->symbol("library_books");
		selectionButton(*this, Vec(163, lowerChoiceY), Vec(65, choiceHeight), [effect] {
			return brokenFmCarriers[effect ? effect->carrierShape(effect->preset.load()) + 1 : 1];
		}, [effect] { if (effect) parameterMenu(effect, BrokenFm::CARRIER, brokenFmCarriers); });
		inputSection(4);
		videoIn(BrokenFm::VIDEO);
		videoIn(BrokenFm::MODULATION, 1, "MOD");
		signalIn(BrokenFm::AUDIO, 2, "IN", "AUDIO");
		resetIn(effect, BrokenFm::RESET, 3);
		videoOut();
		const float left = 2.f * inset + portGroupWidth(4);
		const float right = box.size.x - 2.f * inset - portGroupWidth(1);
		constexpr float gap = 9.f;
		const float width = (right - left - 3.f * gap) / 4.f;
		const float step = width + gap;
		addSwitch(effect, BrokenFm::COLOR, left, width, "COLOR MODE", brokenFmColors);
		addSwitch(effect, BrokenFm::FEEDBACK_MODEL, left + step, width, "FEEDBACK MODEL", brokenFmFeedbackModels);
		addSwitch(effect, BrokenFm::INJECTION, left + 2.f * step, width, "FEEDBACK INJECTION", brokenFmRouting);
		addSwitch(effect, BrokenFm::DROPOUT_STAGE, left + 3.f * step, width, "DROPOUT STAGE", brokenFmDropoutStages);

		const char* columns[] = {"CARRIER / MODULATION", "COLOR / LUMA", "INSTABILITY", "DROPOUT / MEMORY"};
		constexpr float advancedLeft = 228.f;
		const float columnWidth = columnPitch(4, advancedLeft);
		for (int column = 0; column < 4; ++column) {
			const float x = advancedLeft + columnWidth * column;
			controlBank(x + inset, columnWidth - inset, 8, columns[column]);
			for (int row = 0; row < 8; ++row) {
				const int i = column * 8 + row;
				cvRow<LockableCvKnob>(effect, BrokenFm::FIRST_ADVANCED + i, BrokenFm::FIRST_ADVANCED_CV + i,
					effect ? &effect->cv[brokenFmControls.size() + i] : nullptr, row,
					brokenFmAdvanced[i].control.caption, 1.f, x);
			}
		}
	}

	void addSwitch(BrokenFm* effect, int param, float x, float width, const char* heading, const std::vector<std::string>& choices) {
		selectionButton(*this, Vec(x, footerChoiceY), Vec(width, choiceHeight), [effect, param, &choices] {
			return choices[effect ? effect->choice(param) : 0];
		}, [effect, param, &choices] { if (effect) parameterMenu(effect, param, choices); });
		addChild(new Caption(Vec(x + width / 2.f, portLabelY), heading));
	}

	void selectPreset(const BrokenFmPreset* selected) {
		auto* effect = static_cast<BrokenFm*>(module);
		auto* change = new history::ModuleChange;
		change->name = "load Broken FM preset";
		change->moduleId = module->id;
		change->oldModuleJ = toJson();
		effect->applyPreset(selected);
		change->newModuleJ = toJson();
		APP->history->push(change);
	}

	void presetMenu(ui::Menu* menu) {
		if (!module) return;
		const int64_t id = module->id;
		auto findSelf = [id]() -> BrokenFmPanel* {
			auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
			return dynamic_cast<BrokenFmPanel*>(w);
		};
		menu->addChild(createMenuItem("Initialize Broken FM", "", [findSelf] {
			if (auto* self = findSelf()) self->selectPreset(nullptr);
		}));
		const auto addGroup = [id, findSelf, menu](const char* label, bool fm) {
			menu->addChild(createSubmenuItem(label, "", [id, findSelf, fm](ui::Menu* sub) {
				for (const auto& preset : brokenFmPresets()) {
					if (preset.frequencyModulation != fm)
						continue;
					const auto* item = &preset;
					sub->addChild(createCheckMenuItem(preset.name, preset.preview ? "Preview" : "",
						[id, item] {
							auto* m = sc::findModule<BrokenFm>(id);
							return m && m->preset.load() == item;
						},
						[findSelf, item] {
							if (auto* self = findSelf()) self->selectPreset(item);
						}));
				}
			}));
		};
		addGroup("Phase modulation", false);
		addGroup("Frequency modulation", true);
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		if (!module) return;
		const int64_t id = module->id;
		auto findSelf = [id]() -> BrokenFmPanel* {
			auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
			return dynamic_cast<BrokenFmPanel*>(w);
		};
		menu->addChild(createSubmenuItem("Broken FM presets", "", [findSelf](ui::Menu* sub) {
			if (auto* self = findSelf()) self->presetMenu(sub);
		}));
		menu->addChild(createMenuItem("Clear feedback and afterglow", "", [findSelf] {
			if (auto* self = findSelf()) self->renderer.clearMemory();
		}));
	}
};

} // namespace video
