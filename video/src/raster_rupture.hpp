#pragma once

#include <filesystem>
#include <fstream>
#include <sstream>

namespace video {

struct RuptureControl {
	const char* key;
	EffectControl control;
};

inline constexpr std::array ruptureControls{
	RuptureControl{"tearAmount", {"TEAR", "Tear amount", 0.f, 1.f, .68f}},
	RuptureControl{"bandScale", {"BANDS", "Band density", 8.f, 220.f, 96.f}},
	RuptureControl{"tearComplexity", {"LAYERS", "Tear complexity", 0.f, 1.f, .76f}},
	RuptureControl{"directionAngle", {"ANGLE", "Rupture direction", -180.f, 180.f, 0.f, "°"}},
	RuptureControl{"crossAmount", {"CROSS", "Cross rupture", 0.f, 1.f, 0.f}},
	RuptureControl{"smearLength", {"SMEAR", "Smear length", 0.f, .5f, .19f}},
	RuptureControl{"waveAmount", {"WAVE", "Wave distortion", 0.f, .08f, .018f}},
	RuptureControl{"feedback", {"FB", "Feedback persistence", 0.f, .995f, .91f}},
	RuptureControl{"feedbackDrift", {"DRIFT", "Feedback drift", -.08f, .08f, -.006f}},
	RuptureControl{"threshold", {"INK TH", "Ink threshold", 0.f, 1.f, .5f}},
	RuptureControl{"surfaceDamage", {"DAMAGE", "Surface damage", 0.f, 1.f, .64f}},
	RuptureControl{"fiberAmount", {"FIBER", "Dry fiber", 0.f, 1.f, .72f}},
	RuptureControl{"microDetail", {"DETAIL", "Micro detail", 0.f, 1.f, .78f}},
	RuptureControl{"detailRecovery", {"PHOTO", "Photo detail", 0.f, 1.f, .68f}},
	RuptureControl{"microEchoes", {"ECHO", "Micro echoes", 0.f, 1.f, .72f}},
	RuptureControl{"echoDecay", {"E DECAY", "Echo degeneration", 0.f, 1.f, .58f}},
	RuptureControl{"glitchGrain", {"DIRT", "Rupture dirt", 0.f, 1.f, .76f}},
	RuptureControl{"erosionHardness", {"EROSION", "Erosion hardness", 0.f, 1.f, .84f}},
	RuptureControl{"accentAmount", {"ACCENT", "Accent signal", 0.f, 1.f, .48f}},
	RuptureControl{"accentBloom", {"BLOOM", "Ruptured bloom", 0.f, 1.f, .54f}},
	RuptureControl{"bloomSpread", {"SPREAD", "Bloom spread", 0.f, 1.f, .38f}},
	RuptureControl{"xeroxStrips", {"STRIPS", "Xerox strips", 0.f, 1.f, .46f}},
	RuptureControl{"xeroxGenerations", {"COPIES", "Copy generations", 1.f, 6.f, 3.f}},
	RuptureControl{"xeroxDrift", {"OFFSET", "Copy misregister", 0.f, .08f, .014f}},
	RuptureControl{"xeroxDecay", {"X DECAY", "Copy degeneration", 0.f, 1.f, .64f}},
	RuptureControl{"flowInfluence", {"MOTION", "Frame-difference influence", 0.f, 1.f, .34f}},
	RuptureControl{"evolution", {"SPEED", "Evolution rate", 0.f, 4.f, 1.f, "×"}},
	RuptureControl{"seed", {"SEED", "Random seed", 0.f, 9999.f, 71.f}},
	RuptureControl{"amount", {"MIX", "Wet mix", 0.f, 1.f, 1.f, "%", 100.f}},
};

inline constexpr std::array<const char*, 9> ruptureRoutes{
	"Global effect", "Tear generation", "Displacement", "Smear source", "Feedback write",
	"Feedback read", "Surface damage", "Accent color", "Motion influence",
};
inline constexpr std::array<const char*, 9> ruptureRouteLabels{
	"GLOBAL", "TEAR", "DISP", "SMEAR", "FB W", "FB R", "SURFACE", "ACCENT", "MOTION",
};
inline constexpr std::array<float, 9> ruptureDefaultInfluence{.82f, 1.f, .88f, .74f, .9f, -.72f, -.55f, .68f, .62f};
inline constexpr uint32_t ruptureDefaultInk = 0xe8e4d8;
inline constexpr uint32_t ruptureDefaultAccent = 0xff2638;
inline const std::vector<std::string> ruptureStyles{"Transmission", "Xerox", "Dry ink", "Thermal", "Motion"};
inline constexpr std::array<std::string_view, 5> ruptureStyleKeys{"transmission", "xerox", "dry-ink", "thermal", "motion"};
inline const std::vector<std::string> ruptureFalloff{"External mask", "Source as mask", "No mask"};
inline const std::vector<std::string> ruptureChannels{"Luminance", "Red", "Green", "Blue", "Alpha"};
inline const std::vector<std::string> ruptureViews{"Effect", "Mask", "Source"};

inline bool ruptureColor(const std::string& value, uint32_t& result) {
	if (value.size() != 7 || value.front() != '#')
		return false;
	uint32_t parsed = 0;
	const auto converted = std::from_chars(value.data() + 1, value.data() + value.size(), parsed, 16);
	if (converted.ec != std::errc{} || converted.ptr != value.data() + value.size())
		return false;
	result = parsed;
	return true;
}

struct RupturePreset {
	std::string id;
	std::string name;
	std::array<float, ruptureControls.size()> effects{};
	std::array<std::array<float, 2>, ruptureRoutes.size()> mask{};
	uint32_t ink = ruptureDefaultInk;
	uint32_t accent = ruptureDefaultAccent;
	int style = 0;
};

inline bool decodeRupturePreset(json_t* item, RupturePreset& preset) {
	const char* name = json_string_value(json_object_get(item, "name"));
	preset.name = name && *name ? name : "Untitled";
	auto* data = json_object_get(item, "params");
	for (size_t i = 0; i < ruptureControls.size(); ++i) {
		const auto& field = ruptureControls[i];
		auto* value = json_object_get(data, field.key);
		if (!json_is_number(value))
			return false;
		const double setting = json_number_value(value);
		if (!std::isfinite(setting) || setting < field.control.min - .000001 || setting > field.control.max + .000001)
			return false;
		preset.effects[i] = clamp(static_cast<float>(setting), field.control.min, field.control.max);
	}
	auto* mask = json_object_get(item, "routes");
	if (json_array_size(mask) != ruptureRoutes.size())
		return false;
	for (size_t i = 0; i < ruptureRoutes.size(); ++i) {
		auto* route = json_array_get(mask, i);
		if (json_is_number(route)) {
			preset.mask[i] = {static_cast<float>(json_number_value(route)), 0.f};
		} else if (json_array_size(route) == 4) {
			for (size_t j = 0; j < 4; ++j) {
				auto* cell = json_array_get(route, j);
				const double value = json_number_value(cell);
				if (!json_is_number(cell) || (value != -1. && value != 0. && value != 1.))
					return false;
			}
			const float first = json_number_value(json_array_get(route, 0));
			preset.mask[i] = {first != 0.f ? first : -static_cast<float>(json_number_value(json_array_get(route, 1))), 0.f};
		} else {
			auto* amount = json_array_get(route, 0);
			auto* angle = json_array_get(route, 1);
			if (json_array_size(route) != 2 || !json_is_number(amount) || !json_is_number(angle))
				return false;
			preset.mask[i] = {static_cast<float>(json_number_value(amount)), static_cast<float>(json_number_value(angle))};
		}
		const auto [amount, angle] = preset.mask[i];
		if (!std::isfinite(amount) || !std::isfinite(angle) || std::abs(amount) > 1.f || std::abs(angle) > 90.f)
			return false;
	}
	if (auto* colors = json_object_get(item, "colors")) {
		const char* ink = json_string_value(json_object_get(colors, "ink"));
		const char* accent = json_string_value(json_object_get(colors, "accent"));
		if (!ink || !accent || !ruptureColor(ink, preset.ink) || !ruptureColor(accent, preset.accent))
			return false;
	}
	const char* style = json_string_value(json_object_get(item, "style"));
	if (!style)
		return false;
	const auto found = std::find(ruptureStyleKeys.begin(), ruptureStyleKeys.end(), style);
	if (found == ruptureStyleKeys.end())
		return false;
	preset.style = found - ruptureStyleKeys.begin();
	return true;
}

inline const std::vector<RupturePreset>& rupturePresets() {
	static const auto presets = [] {
		std::vector<RupturePreset> list;
		using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
		const auto path = asset::plugin(pluginInstance, "res/raster-rupture/presets.json");
		const Json root(json_load_file(path.c_str(), 0, nullptr), json_decref);
		size_t index;
		json_t* item;
		json_array_foreach(root.get(), index, item) {
			const char* id = json_string_value(json_object_get(item, "id"));
			RupturePreset preset;
			if (id && decodeRupturePreset(item, preset)) {
				preset.id = id;
				list.push_back(std::move(preset));
			}
		}
		return list;
	}();
	return presets;
}

inline constexpr int ruptureEffectCount = ruptureControls.size();
inline constexpr int ruptureCvCount = ruptureEffectCount + 2 * ruptureRoutes.size();

struct RasterRupture : PresetCvModule<ruptureCvCount> {
	enum { BAND_DENSITY = 1, DIRECTION = 3, DAMAGE = 10, COPIES = 22, EVOLUTION = 26, SEED, AMOUNT };
	enum { STYLE = ruptureCvCount, MASK_SOURCE, MASK_CHANNEL, INVERT, VIEW, PARAMS };
	enum { VIDEO, MASK, RESET, FIRST_CV, INK_COLOR = FIRST_CV + ruptureCvCount, INPUTS };

	dsp::ClockDivider sampleControls;
	dsp::SchmittTrigger resetTrigger;
	std::atomic<unsigned> revision{0};
	std::atomic<const RupturePreset*> preset{nullptr};
	std::atomic<uint32_t> ink{ruptureDefaultInk};
	std::atomic<uint32_t> accentColor{ruptureDefaultAccent};
	TimedValue<double> position{0.0};
	void snapshotMotion(int64_t frame) override { position.sampleAt(frame); }
	double time = 0.0;

	RasterRupture() {
		config(PARAMS, INPUTS, 1, 0);
		configInput(VIDEO, "Video");
		configInput(MASK, "Mask video");
		configInput(RESET, "Reset feedback, frame history and animation trigger");
		configInput(INK_COLOR, "Ink color video (alpha blends with stored ink)");
		configOutput(0, "Video");
		configBypass(VIDEO, 0);
		for (int i = 0; i < ruptureEffectCount; ++i) {
			const auto& knob = ruptureControls[i].control;
			configParam(i, knob.min, knob.max, knob.initial, knob.name, knob.unit, 0.f, knob.displayScale)
				->snapEnabled = stepped(i);
			configInput(FIRST_CV + i, std::string(knob.name) + " CV");
		}
		for (size_t i = 0; i < ruptureRoutes.size(); ++i) {
			const int index = ruptureEffectCount + 2 * i;
			const std::string route = ruptureRoutes[i];
			configParam(index, -1.f, 1.f, ruptureDefaultInfluence[i], route + " mask influence", "%", 0.f, 100.f);
			configParam(index + 1, -90.f, 90.f, 0.f, route + " mask angle", "°");
			configInput(FIRST_CV + index, route + " mask influence CV");
			configInput(FIRST_CV + index + 1, route + " mask angle CV");
		}
		configSwitch(STYLE, 0, ruptureStyles.size() - 1, 0, "Character", ruptureStyles);
		configSwitch(MASK_SOURCE, 0, ruptureFalloff.size() - 1, 0, "Mask source", ruptureFalloff);
		configSwitch(MASK_CHANNEL, 0, ruptureChannels.size() - 1, 0, "Mask channel", ruptureChannels);
		configSwitch(INVERT, 0, 1, 0, "Invert mask", {"Normal", "Inverted"});
		configSwitch(VIEW, 0, ruptureViews.size() - 1, 0, "Monitor view", ruptureViews);
		sampleControls.setDivision(16);
	}

	static bool stepped(int param) { return param == BAND_DENSITY || param == COPIES || param == SEED; }

	void processVideo(const ProcessArgs& args) override {
		if (resetTrigger.process(getInput(RESET).getVoltage(), .1f, 1.f)) {
			time = 0.;
			position.store(0., std::memory_order_relaxed);
			revision.fetch_add(1, std::memory_order_relaxed);
		}
		if (!sampleControls.process())
			return;
		for (int i = 0; i < ruptureCvCount; ++i) {
			auto* q = getParamQuantity(i);
			cv[i].update(getParam(i).getValue(), getInput(FIRST_CV + i),
				(q->getMaxValue() - q->getMinValue()) / 10.f, q->getMinValue(), q->getMaxValue(), i == DIRECTION, stepped(i));
		}
		time += value(EVOLUTION) * sampleControls.getDivision() * static_cast<double>(args.sampleTime);
		position.store(time, std::memory_order_relaxed);
	}

	float value(int i) { return cv[i].value(getParam(i).getValue()); }
	int choice(int i) {
		return clamp(static_cast<int>(std::round(getParam(i).getValue())), 0,
			static_cast<int>(getParamQuantity(i)->getMaxValue()));
	}

	void applyPreset(const RupturePreset& selected, bool factory) {
		for (int i = 0; i < ruptureEffectCount; ++i)
			setPresetControl(i, selected.effects[i], i);
		for (size_t i = 0; i < selected.mask.size(); ++i) {
			const int index = ruptureEffectCount + 2 * i;
			setPresetControl(index, selected.mask[i][0], index);
			setPresetControl(index + 1, selected.mask[i][1], index + 1);
		}
		getParamQuantity(STYLE)->setValue(selected.style);
		ink.store(selected.ink);
		accentColor.store(selected.accent);
		preset.store(factory ? &selected : nullptr);
		revision.fetch_add(1, std::memory_order_relaxed);
	}

	json_t* dataToJson() override {
		auto* root = PresetCvModule::dataToJson();
		json_object_set_new(root, "ink", json_integer(ink.load()));
		json_object_set_new(root, "accent", json_integer(accentColor.load()));
		if (const auto* selected = preset.load())
			json_object_set_new(root, "preset", json_string(selected->id.c_str()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		PresetCvModule::dataFromJson(root);
		auto readColor = [root](const char* key, uint32_t fallback) {
			auto* value = json_object_get(root, key);
			return json_is_integer(value) ? static_cast<uint32_t>(json_integer_value(value)) & 0xffffff : fallback;
		};
		ink.store(readColor("ink", ruptureDefaultInk));
		accentColor.store(readColor("accent", ruptureDefaultAccent));
		const char* id = json_string_value(json_object_get(root, "preset"));
		const auto& presets = rupturePresets();
		const auto selected = std::find_if(presets.begin(), presets.end(), [id](const RupturePreset& item) { return id && item.id == id; });
		preset.store(selected == presets.end() ? nullptr : &*selected);
		revision.fetch_add(1, std::memory_order_relaxed);
	}

	void onReset(const ResetEvent& event) override {
		PresetCvModule::onReset(event);
		time = 0.;
		position.store(0., std::memory_order_relaxed);
		ink.store(ruptureDefaultInk);
		accentColor.store(ruptureDefaultAccent);
		preset.store(nullptr);
		revision.fetch_add(1, std::memory_order_relaxed);
	}
};

struct RuptureProgram {
	enum Sampler { SOURCE, PREVIOUS, FEEDBACK, MASK, MATERIAL, RENDERED, INK_IMAGE, PAPER, SAMPLERS };
	std::shared_ptr<LinkedProgram> linked;
	GLuint id = 0;
	std::array<GLint, SAMPLERS> samplers{};
	std::array<GLint, ruptureEffectCount> effects{};
	std::array<GLint, ruptureRoutes.size()> routes{};
	GLint time = -1;
	GLint ink = -1;
	GLint accent = -1;
	GLint style = -1;
	GLint channel = -1;
	GLint invert = -1;
	GLint maskActive = -1;
	GLint inkActive = -1;
	GLint view = -1;
	GLint paperMode = -1;
	bool failed = false;

	~RuptureProgram() { release(); }

	void release() {
		linked.reset();
		id = 0;
		failed = false;
	}

	bool initialize(const char* stage) {
		if (id || failed)
			return id != 0;
		linked=LinkedProgram::acquire(std::string("rupture/")+stage,[&]() -> GLuint {
			const auto path = std::filesystem::u8path(asset::plugin(pluginInstance, std::string("res/raster-rupture/") + stage + ".frag"));
			std::ifstream file(path);
			std::ostringstream buffer;
			buffer << file.rdbuf();
			const std::string fragment = buffer.str();
			static constexpr const char* vertex = R"GLSL(
#version 130
out vec2 uv;
void main() {
	gl_Position = gl_Vertex;
	uv = gl_Vertex.xy * 0.5 + 0.5;
}
)GLSL";
			return fragment.empty() ? 0 : VideoProgram::link(vertex, fragment.c_str());
		});
		id=linked->id;
		failed = !id;
		if (!id) {
			WARN("Could not start Raster Rupture %s shader", stage);
			return false;
		}
		const char* samplerNames[] = {"sourceImage", "previousSource", "previousFeedback", "maskImage", "materialImage", "rendered", "inkImage", "paperImage"};
		glUseProgram(id);
		for (int i = 0; i < SAMPLERS; ++i) {
			samplers[i] = glGetUniformLocation(id, samplerNames[i]);
			glUniform1i(samplers[i], i);
		}
		for (int i = 0; i < ruptureEffectCount; ++i)
			effects[i] = glGetUniformLocation(id, ruptureControls[i].key);
		for (size_t i = 0; i < routes.size(); ++i)
			routes[i] = glGetUniformLocation(id, string::f("maskRoutes[%zu]", i).c_str());
		time = glGetUniformLocation(id, "time");
		ink = glGetUniformLocation(id, "inkColor");
		accent = glGetUniformLocation(id, "accentColor");
		style = glGetUniformLocation(id, "style");
		channel = glGetUniformLocation(id, "maskChannel");
		invert = glGetUniformLocation(id, "invertMask");
		maskActive = glGetUniformLocation(id, "maskEnabled");
		inkActive = glGetUniformLocation(id, "inkImageEnabled");
		view = glGetUniformLocation(id, "viewMode");
		paperMode = glGetUniformLocation(id, "paperMode");
		return true;
	}

	void bind(Sampler sampler, Texture image) const {
		if (samplers[sampler] == -1)
			return;
		glActiveTexture(GL_TEXTURE0 + sampler);
		glBindTexture(GL_TEXTURE_2D, image.id);
	}

	void setup(const std::array<float, ruptureCvCount>& value, float seconds, uint32_t inkRgb, uint32_t accentRgb,
		int character, int maskChannel, bool inverted, bool masked, bool externalInk) const {
		auto setColor = [](GLint location, uint32_t color) {
			glUniform3f(location, ((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f, (color & 255) / 255.f);
		};
		for (int i = 0; i < ruptureEffectCount; ++i)
			glUniform1f(effects[i], value[i]);
		for (size_t i = 0; i < routes.size(); ++i) {
			const int index = ruptureEffectCount + 2 * i;
			glUniform4f(routes[i], value[index], value[index + 1], 0.f, 0.f);
		}
		glUniform1f(time, seconds);
		setColor(ink, inkRgb);
		setColor(accent, accentRgb);
		glUniform1i(style, character);
		glUniform1i(channel, maskChannel);
		glUniform1i(invert, inverted);
		glUniform1i(maskActive, masked);
		glUniform1i(inkActive, externalInk);
	}

	static void quad() {
		glBegin(GL_TRIANGLE_STRIP);
		glVertex2f(-1.f, -1.f);
		glVertex2f(1.f, -1.f);
		glVertex2f(-1.f, 1.f);
		glVertex2f(1.f, 1.f);
		glEnd();
	}
};

#ifdef SC_CHAIN_PROFILE
static void profileRuptureStage(const char* stage);
#endif

struct RasterRuptureState : SampledState {
	using Effect = RasterRupture;
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port == Effect::VIDEO || port == Effect::MASK || port == Effect::INK_COLOR; }
	RuptureProgram surface, effect, display;
	RenderTarget material;
	OptionalCacheTarget paper, fibers;
	bool fiberPaperOnly = false;
	float paperAngle = 0.f, paperSeed = 0.f;
	bool stablePaper = false;
	Size previousSize;
	unsigned previousRevision = 0;
	int writeIndex = 0;
	bool hasPrevious = false;

	Frame renderNode(const RenderContext& context, int) override {
		auto* rr = static_cast<Effect*>(module);
		if (rr->isBypassed()) {
			paper.release();
			fibers.release();
			stablePaper = false;
			return readVideo(getInput(Effect::VIDEO), context);
		}
		const Frame source = readSampledVideo(getInput(Effect::VIDEO), context);
		if (!source.texture.id || source.error) {
			paper.release();
			fibers.release();
			stablePaper = false;
			hasPrevious = false;
			return source;
		}
		const int origin = rr->choice(Effect::MASK_SOURCE);
		const Frame mask = origin == 0 ? readSampledVideo(getInput(Effect::MASK), context) : (origin == 1 ? source : Frame{});
		if (mask.error)
			return mask;
		const Frame inkImage = readSampledVideo(getInput(Effect::INK_COLOR), context);
		if (inkImage.error)
			return inkImage;
		if (!surface.initialize("surface") || !effect.initialize("effect") || !display.initialize("display"))
			return {{}, "Could not start Raster Rupture shaders"};

		const Size size = source.texture.size;
		for (auto& target : targets)
			if (!target.resize(size, GL_RGBA16))
				return {{}, "Could not allocate Raster Rupture history"};
		if (!material.resize(size, GL_RGBA16))
			return {{}, "Could not allocate Raster Rupture material"};
		const unsigned revision = rr->revision.load(std::memory_order_relaxed);
		if (!hasPrevious || size != previousSize || previousRevision != revision) {
			for (int i = 1; i <= 2; ++i) {
				glBindFramebuffer(GL_FRAMEBUFFER, targets[i].fbo);
				glClearColor(0, 0, 0, 1);
				glClear(GL_COLOR_BUFFER_BIT);
			}
			hasPrevious = false;
			writeIndex = 0;
			previousSize = size;
			previousRevision = revision;
		}
		const Texture prior = hasPrevious ? targets[3].texture : source.texture;
		const Texture feedback = targets[2 - writeIndex].texture;
		auto& written = targets[1 + writeIndex];
		std::array<float, ruptureCvCount> values{};
		for (int i = 0; i < ruptureCvCount; ++i)
			values[i] = rr->value(i);
		const float time = static_cast<float>(rr->position.load(std::memory_order_relaxed));
		const int style = rr->choice(Effect::STYLE);
		const int channel = rr->choice(Effect::MASK_CHANNEL);
		const bool inverted = rr->choice(Effect::INVERT) != 0;
		const uint32_t ink = rr->ink.load(), accent = rr->accentColor.load();
		const auto setup = [&](const RuptureProgram& program) {
			glUseProgram(program.id);
			program.bind(RuptureProgram::SOURCE, source.texture);
			program.bind(RuptureProgram::MASK, mask.texture);
			program.bind(RuptureProgram::INK_IMAGE, inkImage.texture);
			program.setup(values, time, ink, accent, style, channel, inverted, mask.texture.id != 0, inkImage.texture.id != 0);
		};
		glViewport(0, 0, size.width, size.height);
#ifdef SC_CHAIN_PROFILE
		profileRuptureStage("surface");
#endif
		glBindFramebuffer(GL_FRAMEBUFFER, material.fbo);
		setup(surface);
		surface.bind(RuptureProgram::PREVIOUS, prior);
		// Cache only when orientation and seed repeat. All source-dependent
		// operations and the two history buffers still advance every frame.
		const float angle = values[Effect::DIRECTION] + values[ruptureEffectCount + 2 * 6 + 1];
		const float seed = values[Effect::SEED];
		const bool reuse = !pointwise::useReference && values[Effect::DAMAGE] != 0.f
			&& stablePaper && angle == paperAngle && seed == paperSeed;
		// Effect paper and scratches use the same surface orientation and seed.
		// Drop stale storage before either optional target requests space.
		if (!reuse || size != fibers.texture.size)
			fibers.release();
		if (!reuse || size != paper.texture.size) {
			paper.release();
			if (reuse) {
				const bool ready = paper.resize(size, GL_RG32F);
				surface.bind(RuptureProgram::SOURCE, source.texture);
				if (ready) {
#ifdef SC_CHAIN_PROFILE
					profileRuptureStage("paper");
#endif
					surface.bind(RuptureProgram::PAPER, {});
					glBindFramebuffer(GL_FRAMEBUFFER, paper.fbo);
					glUniform1i(surface.paperMode, 1);
					RuptureProgram::quad();
#ifdef SC_CHAIN_PROFILE
					profileRuptureStage("surface");
#endif
				}
				glBindFramebuffer(GL_FRAMEBUFFER, material.fbo);
			}
		}
		paperAngle = angle;
		paperSeed = seed;
		stablePaper = true;
		surface.bind(RuptureProgram::PAPER, paper.texture);
		glUniform1i(surface.paperMode, paper.texture.id ? 2 : 0);
		RuptureProgram::quad();
#ifdef SC_CHAIN_PROFILE
		profileRuptureStage("effect");
#endif
		// The existing surface cache has priority. Keep a smaller allocation
		// until the next invalidation rather than reallocating on budget changes.
		bool buildFibers = false;
		if (reuse && paper.texture.id && !fibers.texture.id) {
			fiberPaperOnly = !fibers.resize(size, GL_RG32F);
			buildFibers = !fiberPaperOnly || fibers.resize(size, GL_R32F);
		}
		setup(effect);
		if (buildFibers) {
#ifdef SC_CHAIN_PROFILE
			profileRuptureStage("fibers");
#endif
			effect.bind(RuptureProgram::PAPER, {});
			glBindFramebuffer(GL_FRAMEBUFFER, fibers.fbo);
			glUniform1i(effect.paperMode, 1);
			RuptureProgram::quad();
#ifdef SC_CHAIN_PROFILE
			profileRuptureStage("effect");
#endif
		}
		glBindFramebuffer(GL_FRAMEBUFFER, written.fbo);
		effect.bind(RuptureProgram::PAPER, fibers.texture);
		glUniform1i(effect.paperMode, fibers.texture.id ? (fiberPaperOnly ? 3 : 2) : 0);
		effect.bind(RuptureProgram::PREVIOUS, prior);
		effect.bind(RuptureProgram::FEEDBACK, feedback);
		effect.bind(RuptureProgram::MATERIAL, material.texture);
		RuptureProgram::quad();
		const int view = rr->choice(Effect::VIEW);
		setup(display);
		// Both outputs use the same normalized format and sample the same source.
		// Source view already returns the history target directly.
		bool combined = false;
		if (view != 2) {
			glBindFramebuffer(GL_FRAMEBUFFER, targets[0].fbo);
			const auto detachHistory = [] {
				glDrawBuffer(GL_COLOR_ATTACHMENT0);
				glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
			};
			if (!pointwise::useReference) {
				glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, targets[3].texture.id, 0);
				const GLenum outputs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
				glDrawBuffers(2, outputs);
				combined = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
				if (!combined) detachHistory();
			}
#ifdef SC_CHAIN_PROFILE
			profileRuptureStage(combined ? "displayHistory" : "display");
#endif
			display.bind(RuptureProgram::RENDERED, written.texture);
			glUniform1i(display.view, view);
			RuptureProgram::quad();
			if (combined) detachHistory();
		}
		if (!combined) {
#ifdef SC_CHAIN_PROFILE
			profileRuptureStage("history");
#endif
			glBindFramebuffer(GL_FRAMEBUFFER, targets[3].fbo);
			glUniform1i(display.view, 2);
			RuptureProgram::quad();
		}
#ifdef SC_CHAIN_PROFILE
		profileRuptureStage("end");
#endif
		hasPrevious = true;
		writeIndex = 1 - writeIndex;
		return {targets[view == 2 ? 3 : 0].texture, nullptr};
	}

	void releaseState() override {
		surface.release();
		effect.release();
		display.release();
		material.release();
		paper.release();
		fibers.release();
		stablePaper = false;
		hasPrevious = false;
	}
};

struct RasterRupturePanel : EvaluationPanel<VideoNode, RasterRuptureState> {
	using Adapter = EvaluationPanel<VideoNode, RasterRuptureState>;
	using Effect = RasterRupture;
	explicit RasterRupturePanel(Effect* rr) : Adapter(rr, 60, "Raster Rupture", "raster-rupture") {
		const std::array<int, 8> groups{0, 7, 14, 21, 29, 35, 41, ruptureCvCount};
		const float columnWidth = columnPitch(groups.size() - 1);
		const char* captions[] = {"RUPTURE", "INK / HISTORY", "GRAIN / BLOOM", "COPY / MOTION", "MASK / TEARS", "MASK / MEMORY", "MASK / SURFACE"};
		for (size_t column = 0; column + 1 < groups.size(); ++column) {
			const float x = columnWidth * column;
			const int first = groups[column];
			const int end = groups[column + 1];
			controlBank(x + inset, columnWidth - inset, end - first, captions[column]);
			for (int i = first; i < end; ++i) {
				const char* label = i < ruptureEffectCount ? ruptureControls[i].control.caption
					: ((i - ruptureEffectCount) % 2 ? "ANGLE" : ruptureRouteLabels[(i - ruptureEffectCount) / 2]);
				cvRow<LockableCvKnob>(rr, i, Effect::FIRST_CV + i, rr ? &rr->cv[i] : nullptr, i - first, label, 1.f, x);
			}
		}
		inputSection(4);
		videoIn(Effect::VIDEO);
		videoIn(Effect::MASK, 1, "MASK");
		signalIn(Effect::RESET, 2, "RESET");
		videoIn(Effect::INK_COLOR, 3, "INK");
		selectionButton(*this, Vec(156, footerChoiceY), Vec(217, choiceHeight), [rr] {
			const auto* selected = rr ? rr->preset.load() : nullptr;
			return selected ? selected->name : std::string("Custom / factory presets");
		}, [this] { if (module) presetMenu(createMenu()); })->symbol("library_books");
		choiceButton(rr, 382, 114, Effect::STYLE, ruptureStyles);
		choiceButton(rr, 505, 118, Effect::MASK_SOURCE, ruptureFalloff);
		choiceButton(rr, 632, 93, Effect::MASK_CHANNEL, ruptureChannels);
		choiceButton(rr, 734, 94, Effect::VIEW, ruptureViews);
		videoOut();
	}

	void choiceButton(Effect* rr, float x, float width, int param, const std::vector<std::string>& choices) {
		selectionButton(*this, Vec(x, footerChoiceY), Vec(width, choiceHeight), [rr, param, &choices] {
			return choices[rr ? rr->choice(param) : 0];
		}, [rr, param, &choices] { if (rr) parameterMenu(rr, param, choices); });
	}

	void applyPreset(const RupturePreset& preset, bool factory = true) {
		auto* rr = static_cast<Effect*>(module);
		auto* change = new history::ModuleChange;
		change->name = "load Raster Rupture look";
		change->moduleId = module->id;
		change->oldModuleJ = toJson();
		rr->applyPreset(preset, factory);
		change->newModuleJ = toJson();
		APP->history->push(change);
	}

	void presetMenu(ui::Menu* menu) {
		auto* rr = static_cast<Effect*>(module);
		for (int style = 0; style < static_cast<int>(ruptureStyles.size()); ++style) {
			menu->addChild(createSubmenuItem(ruptureStyles[style], "", [this, rr, style](ui::Menu* sub) {
				for (const auto& preset : rupturePresets()) {
					if (preset.style != style)
						continue;
					const auto* selected = &preset;
					sub->addChild(createCheckMenuItem(preset.name, "", [rr, selected] { return rr->preset.load() == selected; },
						[this, selected] { applyPreset(*selected); }));
				}
			}));
		}
	}

	void editColor(std::atomic<uint32_t>& color, const char* title) {
		auto* menu = createMenu();
		auto* hint = createMenuLabel(title);
		menu->addChild(hint);
		auto* field = new DimensionField;
		field->box.size = Vec(155, 22);
		field->setText(string::f("#%06x", color.load()));
		field->apply = [this, field, hint, &color] {
			uint32_t value = 0;
			if (!ruptureColor(field->text, value)) {
				hint->text = "Enter an RGB color such as #ff2638";
				return false;
			}
			auto* change = new history::ModuleChange;
			change->name = "edit Raster Rupture color";
			change->moduleId = module->id;
			change->oldModuleJ = toJson();
			color.store(value);
			change->newModuleJ = toJson();
			APP->history->push(change);
			return true;
		};
		menu->addChild(field);
		field->selectAll();
		APP->event->setSelectedWidget(field);
	}

	void importPreset() {
		auto* filters = osdialog_filters_parse("Raster Rupture preset:json");
		char* selected = osdialog_file(OSDIALOG_OPEN, nullptr, nullptr, filters);
		osdialog_filters_free(filters);
		if (!selected)
			return;
		const auto path = std::filesystem::u8path(selected);
		std::free(selected);
		std::ifstream file(path, std::ios::binary);
		std::string text(65537, '\0');
		if (file)
			file.read(text.data(), text.size());
		text.resize(file.gcount());
		using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
		const Json root(text.size() <= 65536 ? json_loadb(text.data(), text.size(), 0, nullptr) : nullptr, json_decref);
		const char* format = json_string_value(json_object_get(root.get(), "format"));
		RupturePreset preset;
		if (!format || std::strcmp(format, "raster-rupture-preset") != 0
			|| json_integer_value(json_object_get(root.get(), "version")) != 1 || !decodeRupturePreset(root.get(), preset)) {
			osdialog_message(OSDIALOG_ERROR, OSDIALOG_OK, "Could not read Raster Rupture version 1 preset.");
			return;
		}
		applyPreset(preset, false);
	}

	void exportPreset() {
		auto* filters = osdialog_filters_parse("Raster Rupture preset:json");
		char* selected = osdialog_file(OSDIALOG_SAVE, nullptr, "Raster Rupture.json", filters);
		osdialog_filters_free(filters);
		if (!selected)
			return;
		const auto path = std::filesystem::u8path(selected);
		std::free(selected);
		auto* rr = static_cast<Effect*>(module);
		const auto* factory = rr->preset.load();
		auto* params = json_object();
		for (int i = 0; i < ruptureEffectCount; ++i) {
			// Remove binary float noise at the bounds used by the browser's JSON validator.
			const double value = std::round(static_cast<double>(rr->getParam(i).getValue()) * 1e6) / 1e6;
			json_object_set_new(params, ruptureControls[i].key, json_real(value));
		}
		auto* routes = json_array();
		for (size_t i = 0; i < ruptureRoutes.size(); ++i) {
			const int index = ruptureEffectCount + 2 * i;
			json_array_append_new(routes, json_pack("[ff]", rr->getParam(index).getValue(), rr->getParam(index + 1).getValue()));
		}
		const auto ink = string::f("#%06x", rr->ink.load());
		const auto accent = string::f("#%06x", rr->accentColor.load());
		auto* root = json_pack("{s:s,s:i,s:s,s:s,s:s,s:o,s:o,s:o}",
			"format", "raster-rupture-preset", "version", 1, "name", factory ? factory->name.c_str() : "Rack look",
			"style", ruptureStyleKeys[rr->choice(Effect::STYLE)].data(), "combine", "max", "params", params,
			"colors", json_pack("{s:s,s:s}", "ink", ink.c_str(), "accent", accent.c_str()), "routes", routes);
		char* text = json_dumps(root, JSON_INDENT(2));
		json_decref(root);
		std::ofstream out(path, std::ios::binary);
		if (text)
			out << text << '\n';
		out.close();
		if (!text || !out)
			osdialog_message(OSDIALOG_ERROR, OSDIALOG_OK, "Could not save Raster Rupture preset.");
		std::free(text);
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		auto* rr = static_cast<Effect*>(module);
		if (!rr) return;
		const int64_t id = rr->id;
		auto findSelf = [id]() -> RasterRupturePanel* {
			auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
			return dynamic_cast<RasterRupturePanel*>(w);
		};
		menu->addChild(createSubmenuItem("Raster Rupture presets", "", [findSelf](ui::Menu* submenu) {
			if (auto* self = findSelf()) self->presetMenu(submenu);
		}));
		menu->addChild(createMenuItem("Import preset JSON…", "", [findSelf] {
			if (auto* self = findSelf()) self->importPreset();
		}));
		menu->addChild(createMenuItem("Export preset JSON…", "", [findSelf] {
			if (auto* self = findSelf()) self->exportPreset();
		}));
		menu->addChild(createMenuItem("Ink color…", "", [findSelf, id] {
			auto* self = findSelf();
			auto* m = sc::findModule<Effect>(id);
			if (self && m) self->editColor(m->ink, "Ink color");
		}));
		menu->addChild(createMenuItem("Image tint…", "", [findSelf, id] {
			auto* self = findSelf();
			auto* m = sc::findModule<Effect>(id);
			if (self && m) self->editColor(m->accentColor, "Image tint");
		}));
		menu->addChild(createCheckMenuItem("Invert mask", "",
			[id] { auto* m = sc::findModule<Effect>(id); return m && m->choice(Effect::INVERT) != 0; },
			[id] {
				if (auto* m = sc::findModule<Effect>(id))
					setVideoParamWithHistory(*m, Effect::INVERT, 1.f - m->choice(Effect::INVERT));
			}));
		menu->addChild(createMenuItem("Clear feedback", "", [id] {
			if (auto* m = sc::findModule<Effect>(id))
				m->revision.fetch_add(1, std::memory_order_relaxed);
		}));
	}
};

} // namespace video
