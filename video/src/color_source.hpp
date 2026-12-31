#pragma once

namespace video {

inline std::array<float, 3> labToSrgb(float lightness, float a, float b) {
	const float fY = (lightness + 16.f) / 116.f;
	const auto xyzCurve = [](float f) {
		constexpr float delta = 6.f / 29.f;
		return f > delta ? f * f * f : 3.f * delta * delta * (f - 4.f / 29.f);
	};
	const float x = .95047f * xyzCurve(fY + a / 500.f);
	const float y = xyzCurve(fY);
	const float z = 1.08883f * xyzCurve(fY - b / 200.f);
	const auto gamma = [](float linear) {
		linear = clamp(linear, 0.f, 1.f);
		return linear <= .0031308f ? 12.92f * linear : 1.055f * std::pow(linear, 1.f / 2.4f) - .055f;
	};
	return {gamma(3.2404542f * x - 1.5371385f * y - .4985314f * z),
		gamma(-.9692660f * x + 1.8760108f * y + .0415560f * z),
		gamma(.0556434f * x - .2040259f * y + 1.0572252f * z)};
}

inline std::array<float, 3> hueToSrgb(float hue, float saturation, float level, bool hsl) {
	const float chroma = hsl ? (1.f - std::abs(2.f * level - 1.f)) * saturation : level * saturation;
	const float base = hsl ? level - .5f * chroma : level - chroma;
	const auto component = [=](float phase) {
		const float t = hue + phase;
		const float ramp = std::abs((t - std::floor(t)) * 6.f - 3.f) - 1.f;
		return clamp(base + chroma * clamp(ramp, 0.f, 1.f), 0.f, 1.f);
	};
	return {component(0.f), component(2.f / 3.f), component(1.f / 3.f)};
}

struct ColorSource : CvModule<11> {
	enum { RED, GREEN, BLUE, ALPHA, LIGHTNESS, A_COMPONENT, B_COMPONENT, MODE, RESOLUTION, FREE_WIDTH, FREE_HEIGHT,
		HUE, SATURATION, VALUE, HSL_LIGHTNESS, PARAMS };
	inline static constexpr std::array channelParams{RED, GREEN, BLUE, ALPHA, LIGHTNESS, A_COMPONENT, B_COMPONENT,
		HUE, SATURATION, VALUE, HSL_LIGHTNESS};
	inline static constexpr std::array channels{
		EffectControl{"RED", "Red", 0.f, 1.f, .91f, "%", 100.f},
		EffectControl{"GREEN", "Green", 0.f, 1.f, .89f, "%", 100.f},
		EffectControl{"BLUE", "Blue", 0.f, 1.f, .85f, "%", 100.f},
		EffectControl{"ALPHA", "Alpha", 0.f, 1.f, 1.f, "%", 100.f},
		EffectControl{"LIGHTNESS", "Lab lightness", 0.f, 100.f, 90.f},
		EffectControl{"A*", "Lab a*", -128.f, 127.f, 0.f},
		EffectControl{"B*", "Lab b*", -128.f, 127.f, 0.f},
		EffectControl{"HUE", "Hue", 0.f, 1.f, 0.f, "°", 360.f},
		EffectControl{"SAT", "Saturation", 0.f, 1.f, 1.f, "%", 100.f},
		EffectControl{"VALUE", "HSV value", 0.f, 1.f, 1.f, "%", 100.f},
		EffectControl{"LIGHT", "HSL lightness", 0.f, 1.f, .5f, "%", 100.f},
	};
	dsp::ClockDivider sampleControls;

	ColorSource() {
		config(PARAMS, channels.size(), 1, 0);
		for (size_t i = 0; i < channels.size(); ++i) {
			const auto& channel = channels[i];
			configParam(channelParams[i], channel.min, channel.max, channel.initial, channel.name, channel.unit, 0.f, channel.displayScale);
			configInput(i, std::string(channel.name) + " CV");
		}
		configSwitch(MODE, 0.f, ChannelModule::spaces.size() - 1, 0.f, "Color space", ChannelModule::spaces);
		configParam(RESOLUTION, 0.f, freeMode, 0.f, "Resolution preset")->snapEnabled = true;
		configParam(FREE_WIDTH, 1.f, dimensionLimit, 1280.f, "Free width", " px")->snapEnabled = true;
		configParam(FREE_HEIGHT, 1.f, dimensionLimit, 720.f, "Free height", " px")->snapEnabled = true;
		configOutput(0, "Solid color video (sRGB with alpha)");
		sampleControls.setDivision(16);
	}

	void processVideo(const ProcessArgs&) override {
		if (!sampleControls.process())
			return;
		for (size_t i = 0; i < channels.size(); ++i) {
			const auto& channel = channels[i];
			cv[i].update(getParam(channelParams[i]).getValue(), getInput(i), (channel.max - channel.min) * .1f, channel.min, channel.max);
		}
	}

	int space() { return clamp(int(std::round(getParam(MODE).getValue())), 0, int(ChannelModule::spaces.size()) - 1); }

	float value(int param) {
		const int input = param < MODE ? param : param - HUE + MODE;
		return cv[input].value(getParam(param).getValue());
	}

	std::array<float, 4> color() {
		std::array<float, 3> rgb;
		const int mode = space();
		if (mode == 1)
			rgb = labToSrgb(value(LIGHTNESS), value(A_COMPONENT), value(B_COMPONENT));
		else if (mode == 2 || mode == 3)
			rgb = hueToSrgb(value(HUE), value(SATURATION), value(mode == 3 ? HSL_LIGHTNESS : VALUE), mode == 3);
		else
			rgb = {value(RED), value(GREEN), value(BLUE)};
		return {rgb[0], rgb[1], rgb[2], value(ALPHA)};
	}

	int resolutionMode() { return clamp(static_cast<int>(getParam(RESOLUTION).getValue()), 0, freeMode); }
	Size freeSize() {
		return {clamp(static_cast<int>(getParam(FREE_WIDTH).getValue()), 1, dimensionLimit),
			clamp(static_cast<int>(getParam(FREE_HEIGHT).getValue()), 1, dimensionLimit)};
	}
	Size resolution() {
		const int format = resolutionMode();
		return format == freeMode ? freeSize() : presets[format].size;
	}
};

// One instance per playback session. The source supplies the effective
// controls for the current sample. No Rack widget is needed for evaluation.
struct ColorSourceEvaluator final : VideoEvaluator {
	ColorSource& source;
	RenderTarget target;
	uint64_t version=0;
	std::array<float, 4> lastColor{};

	explicit ColorSourceEvaluator(ColorSource& source) : source(source) {}

	Frame render(const RenderContext& context, int output) override {
		if (output != 0) return {};
		if (source.isBypassed())
			return {};
		const Size size = context.format.canvas(source.resolution());
		const auto color = source.color();
		const auto format = pointwise::useReference ? GL_RGBA16 : pointwise::format<pointwise::ColorSource>();
		const bool changed = size != target.texture.size || target.internalFormat != format || color != lastColor;
		if (!target.resize(size, format))
			return {{}, "Could not allocate color frame"};
		if (changed) {
			glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
			if (pointwise::useReference) {
				glClearColor(color[0], color[1], color[2], color[3]);
				glClear(GL_COLOR_BUFFER_BIT);
			} else {
				pointwise::clear({color[0], color[1], color[2], color[3]});
			}
			lastColor = color;
			version=contentVersion();
		}
		return {target.texture,nullptr,version};
	}
};

struct ColorSourcePanel : VideoNode {
	std::unique_ptr<ColorSourceEvaluator> evaluator;

	explicit ColorSourcePanel(ColorSource* source) : VideoNode(source, 24, "Color Source") {
		const float column = columnPitch(2);
		controlBank(inset, column - inset, 4, "RGB / ALPHA");
		controlBank(inset + column, column - inset, 3, "LAB");
		constexpr float hueTop = 191.f;
		controlBank(inset, column - inset, 2, "HSV / HSL", hueTop);
		controlBank(inset + column, column - inset, 2, "VALUE / LIGHTNESS", hueTop);
		for (size_t i = 0; i < ColorSource::channels.size(); ++i) {
			const int param = ColorSource::channelParams[i];
			const bool hueBank = param >= ColorSource::HUE;
			const int row = hueBank ? (param - ColorSource::HUE) % 2 : param % 4;
			const bool right = hueBank ? param >= ColorSource::VALUE : param >= ColorSource::LIGHTNESS;
			cvRow(source, param, i, source ? &source->cv[i] : nullptr, row, ColorSource::channels[i].caption,
				1.f, right ? column : 0.f, hueBank ? hueTop : bodyTop);
		}
		const float width = box.size.x - 2.f * inset;
		selectionButton(*this, Vec(inset, footerChoiceY), Vec(column - inset, choiceHeight), [source] {
			return ChannelModule::spaces[source ? source->space() : 0];
		}, [source] { if (source) parameterMenu(source, ColorSource::MODE, ChannelModule::spaces); });
		selectionButton(*this, Vec(inset, lowerChoiceY), Vec(width, choiceHeight), [source] {
			const auto project = currentProjectFormat();
			if (project.master >= 0)
				return "Master  " + sizeLabel(project.size);
			const int mode = source ? source->resolutionMode() : 0;
			const Size size = source ? source->resolution() : presets[0].size;
			return std::string(mode == freeMode ? "Free" : presets[mode].ratio) + "   " + sizeLabel(size);
		}, [source] { if (source && currentProjectFormat().master < 0) openResolutions(source); });
		videoOut();
	}

	void draw(const DrawArgs& args) override {
		VideoNode::draw(args);
		auto* vg = args.vg;
		const auto color = module ? static_cast<ColorSource*>(module)->color() : std::array{.91f, .89f, .85f, 1.f};
		const float left = inset + columnPitch(2);
		const float width = box.size.x - left - 2.f * inset - portGroupWidth(1);
		constexpr float top = footerChoiceY, height = choiceHeight;
		for (int half = 0; half < 2; ++half) {
			const float x = left + half * width / 2.f;
			nvgBeginPath(vg);
			nvgRect(vg, x, top, width / 2.f, height);
			nvgFillColor(vg, half ? rgb(0xc8c8c8) : rgb(0x282828));
			nvgFill(vg);
		}
		nvgBeginPath(vg);
		nvgRect(vg, left, top, width, height);
		nvgFillColor(vg, nvgRGBAf(color[0], color[1], color[2], color[3]));
		nvgFill(vg);
		nvgStrokeColor(vg, panelInk());
		nvgStrokeWidth(vg, .7f);
		nvgStroke(vg);
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (!evaluator)
			evaluator=std::make_unique<ColorSourceEvaluator>(*static_cast<ColorSource*>(module));
		return evaluator->render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}
};

} // namespace video
