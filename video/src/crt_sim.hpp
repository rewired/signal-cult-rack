#pragma once

#include "crt_controls.hpp"

#include <filesystem>
#include <fstream>
#include <osdialog.h>
#include <sstream>

namespace video {

inline const std::vector<std::string>* crtChoices(CrtControlKind kind) {
	static const std::vector<std::string> toggles{"Off", "On"};
	switch (kind) {
		case CrtControlKind::Toggle: return &toggles;
		case CrtControlKind::Mask: return &crtMasks;
		case CrtControlKind::Noise: return &crtNoiseTypes;
		case CrtControlKind::Pattern: return &crtPixelPatterns;
		case CrtControlKind::Palette: return &crtPixelPalettes;
		default: return nullptr;
	}
}

struct CrtPreset {
	std::string name;
	std::array<float, crtControlCount> values{};
};

inline bool crtOptionalParameter(std::string_view key) {
	static constexpr std::array<std::string_view, 29> optional{
		"split", "outputMix", "tubeEnabled", "ignoreCurvature", "bloomThreshold", "bloomKnee", "bloomRadius",
		"bloomSpread", "highlightDiffusion", "tubeGlow", "chromaBleed", "chromaDelay", "lumaSharpness",
		"chromaSharpness", "hueDrift", "hueDriftSpeed", "monochrome", "tintHue", "tintSaturation",
		"phosphorResponse", "lumaMix", "verticalRoll", "rollSpeed", "shutterScan", "shutterWidth",
		"shutterSpeed", "shakeX", "shakeY", "shakeSpeed",
	};
	return std::find(optional.begin(), optional.end(), key) != optional.end()
		|| key == "syncDrift" || key.substr(0, 5) == "pixel" || (key.substr(0, 5) == "noise" && key != "noise");
}

inline bool decodeCrtPreset(json_t* document, CrtPreset& preset) {
	auto* parameters = json_object_get(document, "params");
	if (json_integer_value(json_object_get(document, "version")) != 1 || !json_is_object(parameters))
		return false;
	const char* name = json_string_value(json_object_get(document, "name"));
	preset.name = name && *name ? name : "Imported CRT look";
	for (int i = 0; i < crtControlCount; ++i) {
		const auto& control = crtControls[i];
		const auto param = static_cast<CrtParam>(i);
		auto* entry = param == CrtParam::maskType || param == CrtParam::split
			? json_object_get(document, control.key) : json_object_get(parameters, control.key);
		if (!entry && crtOptionalParameter(control.key)) {
			preset.values[i] = control.initial;
			continue;
		}
		if (!json_is_number(entry))
			return false;
		const double setting = json_number_value(entry);
		if (!std::isfinite(setting) || setting < control.min - .000001 || setting > control.max + .000001
			|| (control.kind != CrtControlKind::Continuous && setting != std::round(setting)))
			return false;
		preset.values[i] = clamp(static_cast<float>(setting), control.min, control.max);
	}
	return true;
}

inline const std::vector<CrtPreset>& crtPresets() {
	static const auto presets = [] {
		std::vector<CrtPreset> result;
		using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
		const auto path = asset::plugin(pluginInstance, "res/crt-sim/presets.json");
		const Json root(json_load_file(path.c_str(), 0, nullptr), json_decref);
		size_t index;
		json_t* entry;
		json_array_foreach(root.get(), index, entry) {
			CrtPreset preset;
			if (decodeCrtPreset(entry, preset))
				result.push_back(std::move(preset));
		}
		return result;
	}();
	return presets;
}

struct CrtSim : ResettableEffect<PresetCvModule<crtControlCount>> {
	static constexpr int videoInput = 0;
	static constexpr int firstCv = 1;
	static constexpr int resetInput = firstCv + crtControlCount;
	dsp::ClockDivider sampleControls;
	std::string presetName;

	CrtSim() {
		config(crtControlCount, resetInput + 1, 1, 0);
		configInput(videoInput, "Video");
		configInput(resetInput, "Reset effect animation trigger");
		configOutput(0, "CRT video");
		configBypass(videoInput, 0);
		for (int i = 0; i < crtControlCount; ++i) {
			const auto& control = crtControls[i];
			if (const auto* choices = crtChoices(control.kind))
				configSwitch(i, control.min, control.max, control.initial, control.label, *choices);
			else
				configParam(i, control.min, control.max, control.initial, control.label, control.unit, 0.f, control.scale)
					->snapEnabled = control.kind == CrtControlKind::Integer;
			configInput(firstCv + i, std::string(control.label) + " CV");
		}
		sampleControls.setDivision(16);
	}

	void processVideo(const ProcessArgs&) override {
		effectReset.process(getInput(resetInput));
		if (!sampleControls.process())
			return;
		for (int i = 0; i < crtControlCount; ++i) {
			const auto& control = crtControls[i];
			cv[i].update(getParam(i).getValue(), getInput(firstCv + i),
				(control.max - control.min) / 10.f, control.min, control.max, false,
				control.kind != CrtControlKind::Continuous);
		}
	}

	float value(int i) { return cv[i].value(getParam(i).getValue()); }
	float value(CrtParam param) { return value(crtIndex(param)); }

	void applyPreset(const CrtPreset& preset) {
		for (int i = 0; i < crtControlCount; ++i)
			setPresetControl(i, preset.values[i], i);
		presetName = preset.name;
	}

	json_t* encodePreset() {
		auto* document = json_object();
		json_object_set_new(document, "version", json_integer(1));
		json_object_set_new(document, "name", json_string(presetName.empty() ? "Rack look" : presetName.c_str()));
		auto* settings = json_object();
		for (int i = 0; i < crtControlCount; ++i) {
			const auto& control = crtControls[i];
			const double setting = std::round(static_cast<double>(getParam(i).getValue()) * 1e6) / 1e6;
			const auto key = static_cast<CrtParam>(i);
			auto* object = key == CrtParam::maskType || key == CrtParam::split ? document : settings;
			json_object_set_new(object, control.key, json_real(setting));
		}
		json_object_set_new(document, "params", settings);
		return document;
	}

	json_t* dataToJson() override {
		auto* root = PresetCvModule::dataToJson();
		json_object_set_new(root, "presetName", json_string(presetName.c_str()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		PresetCvModule::dataFromJson(root);
		const char* name = json_string_value(json_object_get(root, "presetName"));
		presetName = name ? name : "";
	}

	void onReset(const ResetEvent& event) override {
		ResettableEffect::onReset(event);
		presetName.clear();
	}
};

struct CrtSimState : SampledState {
	bool samplesOnly(int port) const override {
		if (!SampledState::samplesOnly(port)) return false;
		auto* crt=static_cast<CrtSim*>(module);
		return crt->value(CrtParam::outputMix)!=0.f &&
			(crt->value(CrtParam::tubeEnabled)>=.5f ||
			(crt->value(CrtParam::pixelEnabled)>=.5f && crt->value(CrtParam::pixelMix)>0.f));
	}
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port < 1; }
	std::shared_ptr<LinkedProgram> linked;
	GLuint shader = 0;
	bool failed = false;
	std::array<GLint, crtControlCount> locations{};
	GLint resolution = -1;
	GLint time = -1;
	double origin = std::numeric_limits<double>::quiet_NaN();

	~CrtSimState() { releaseShader(); }

	void resetVideo() override { origin = std::numeric_limits<double>::quiet_NaN(); }

	bool initializeShader() {
		if (shader || failed)
			return shader != 0;
		linked=LinkedProgram::acquire("crt",[&]() -> GLuint {
			const auto path = std::filesystem::u8path(asset::plugin(pluginInstance, "res/crt-sim/effect.frag"));
			std::ifstream file(path);
			std::ostringstream buffer;
			if (file)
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
		shader=linked->id;
		failed = !shader;
		if (!shader)
			return false;
		glUseProgram(shader);
		glUniform1i(glGetUniformLocation(shader, "source"), 0);
		glUniform1f(glGetUniformLocation(shader, "bypass"), 0.f);
		resolution = glGetUniformLocation(shader, "resolution");
		time = glGetUniformLocation(shader, "time");
		for (int i = 0; i < crtControlCount; ++i)
			locations[i] = glGetUniformLocation(shader, crtControls[i].key);
		return true;
	}

	void releaseShader() {
		linked.reset();
		shader = 0;
		failed = false;
	}

	Frame renderNode(const RenderContext& context, int) override {
		auto* crt = static_cast<CrtSim*>(module);
		const Frame source = readSampledVideo(getInput(CrtSim::videoInput), context);
		if (!source.texture.id || source.error || crt->isBypassed() || crt->value(CrtParam::outputMix) == 0.f)
			return GrayExpansion{}.forward(source,targets[0]);
		const bool tube = crt->value(CrtParam::tubeEnabled) >= .5f;
		const bool pixel = crt->value(CrtParam::pixelEnabled) >= .5f && crt->value(CrtParam::pixelMix) > 0.f;
		if (!tube && !pixel)
			return GrayExpansion{}.forward(source,targets[0]);
		if (!initializeShader())
			return {{}, "Could not start CRT SIM shader"};
		const Size size = source.texture.size;
		auto& target = targets[0];
		if (!target.resize(size, GL_RGBA16))
			return {{}, "Could not allocate CRT SIM frame"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		glUseProgram(shader);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, source.texture.id);
		if (!std::isfinite(origin))
			origin = context.time;
		glUniform1f(time, static_cast<float>(context.time - origin));
		glUniform2f(resolution, size.width, size.height);
		for (int i = 0; i < crtControlCount; ++i)
			glUniform1f(locations[i], crt->value(i));
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("gl.CrtSim");
#endif
		glBegin(GL_TRIANGLE_STRIP);
		glVertex2f(-1.f, -1.f);
		glVertex2f(1.f, -1.f);
		glVertex2f(-1.f, 1.f);
		glVertex2f(1.f, 1.f);
		glEnd();
#ifdef SC_CHAIN_PROFILE
		profileDrawBoundary("end");
#endif
		return {target.texture, nullptr};
	}

	void releaseState() override {
		releaseShader();
	}
};

struct CrtSimPanel : EvaluationPanel<VideoNode, CrtSimState> {
	using Adapter = EvaluationPanel<VideoNode, CrtSimState>;
	explicit CrtSimPanel(CrtSim* crt) : Adapter(crt, 72, "CRT SIM", "crt-sim") {
		const float columnWidth = columnPitch(crtColumnLabels.size());
		for (size_t column = 0; column < crtColumnLabels.size(); ++column) {
			const float x = columnWidth * column;
			const int first = crtColumnStarts[column];
			const int end = crtColumnStarts[column + 1];
			controlBank(x + inset, columnWidth - inset, end - first, crtColumnLabels[column]);
			for (int i = first; i < end; ++i) {
				const auto& control = crtControls[i];
				auto* knob = cvRow<LockableCvKnob>(crt, i, CrtSim::firstCv + i, crt ? &crt->cv[i] : nullptr, i - first,
					control.caption, 1.f, x);
				if (const auto* choices = crtChoices(control.kind)) {
					knob->cycleOnClick = true;
					knob->forceLinear = true;
					knob->speed = choices->size() <= 2 ? 40.f : 18.f;
				}
			}
		}
		inputSection(2);
		videoIn(CrtSim::videoInput);
		resetIn(crt, CrtSim::resetInput, 1);
		videoOut();
		selectionButton(*this, Vec(87, footerChoiceY), Vec(229, choiceHeight), [crt] {
			return crt && !crt->presetName.empty() ? crt->presetName : std::string("Factory presets");
		}, [this] { if (module) presetMenu(createMenu()); })->symbol("library_books");
		addChoice(crt, 328, 212, CrtParam::maskType, crtMasks);
		addChoice(crt, 551, 165, CrtParam::noiseType, crtNoiseTypes);
		addChoice(crt, 727, 142, CrtParam::pixelPattern, crtPixelPatterns);
		addChoice(crt, 880, 134, CrtParam::pixelPalette, crtPixelPalettes);
	}

	void addChoice(CrtSim* crt, float x, float width, CrtParam parameter, const std::vector<std::string>& choices) {
		const int i = crtIndex(parameter);
		selectionButton(*this, Vec(x, footerChoiceY), Vec(width, choiceHeight), [crt, i, &choices] {
			const int index = crt ? static_cast<int>(std::round(crt->value(i))) : 0;
			return choices[clamp(index, 0, static_cast<int>(choices.size()) - 1)];
		}, [crt, i, &choices] {
			if (crt && !crt->cv[i].locked.load(std::memory_order_relaxed))
				parameterMenu(crt, i, choices);
		});
	}

	void choose(const CrtPreset& preset) {
		auto* crt = static_cast<CrtSim*>(module);
		auto* change = new history::ModuleChange;
		change->name = "load CRT SIM look";
		change->moduleId = crt->id;
		change->oldModuleJ = toJson();
		crt->applyPreset(preset);
		change->newModuleJ = toJson();
		APP->history->push(change);
	}

	void presetMenu(ui::Menu* menu) {
		auto* crt = static_cast<CrtSim*>(module);
		if (!crt) return;
		const int64_t id = crt->id;
		for (bool pixel : {false, true}) {
			menu->addChild(createSubmenuItem(pixel ? "Pixel / Sci-Fi looks" : "CRT looks", "",
				[id, pixel](ui::Menu* sub) {
					for (const auto& preset : crtPresets()) {
						if ((preset.values[crtIndex(CrtParam::pixelEnabled)] >= .5f) != pixel)
							continue;
						const auto* selected = &preset;
						sub->addChild(createCheckMenuItem(preset.name, "",
							[id, selected] {
								auto* m = sc::findModule<CrtSim>(id);
								return m && m->presetName == selected->name;
							},
							[id, selected] {
								auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
								if (auto* self = dynamic_cast<CrtSimPanel*>(w))
									self->choose(*selected);
							}));
					}
				}));
		}
	}

	void importPreset() {
		auto* filters = osdialog_filters_parse("CRT SIM preset:json");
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
		CrtPreset preset;
		if (!decodeCrtPreset(root.get(), preset)) {
			osdialog_message(OSDIALOG_ERROR, OSDIALOG_OK, "Could not read CRT SIM version 1 preset.");
			return;
		}
		choose(preset);
	}

	void exportPreset() {
		auto* filters = osdialog_filters_parse("CRT SIM preset:json");
		char* selected = osdialog_file(OSDIALOG_SAVE, nullptr, "CRT SIM.json", filters);
		osdialog_filters_free(filters);
		if (!selected)
			return;
		const auto path = std::filesystem::u8path(selected);
		std::free(selected);
		auto* root = static_cast<CrtSim*>(module)->encodePreset();
		char* text = json_dumps(root, JSON_INDENT(2));
		json_decref(root);
		std::ofstream out(path, std::ios::binary);
		if (text)
			out << text << std::endl;
		out.close();
		if (!text || !out)
			osdialog_message(OSDIALOG_ERROR, OSDIALOG_OK, "Could not save CRT SIM preset.");
		std::free(text);
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		menu->addChild(createSubmenuItem("CRT SIM presets", "", [this](ui::Menu* submenu) { presetMenu(submenu); }));
		menu->addChild(createMenuItem("Import preset JSON…", "", [this] { importPreset(); }));
		menu->addChild(createMenuItem("Export preset JSON…", "", [this] { exportPreset(); }));
	}
};

} // namespace video
