#pragma once
#include "image_operations_gl.hpp"

namespace video {

struct EffectControl {
	const char* caption = nullptr;
	const char* name = nullptr;
	float min = 0.f;
	float max = 1.f;
	float initial = 0.f;
	const char* unit = "";
	float displayScale = 1.f;
	bool toggle = false;
};

struct EffectSpec {
	const char* name;
	std::array<EffectControl, 6> controls;
	int controlCount;
	float cvScale;
};

inline constexpr EffectSpec blendSpec{"Blend", {{
	{"MIX", "Image B mix", 0.f, 1.f, 0.5f, "%", 100.f},
}}, 1, 0.1f};

inline constexpr EffectSpec keySpec{"Key", {{
	{"LEVEL", "Threshold", 0.f, 1.f, 0.5f, "%", 100.f},
	{"SOFT", "Softness", 0.f, 1.f, 0.12f, "%", 100.f},
	{"INVERT", "Invert", 0.f, 1.f, 0.f, "", 1.f, true},
}}, 3, 0.1f};

inline constexpr EffectSpec transformSpec{"Transform", {{
	{"ROTATE", "Rotation", -180.f, 180.f, 0.f, "°"},
	{"ZOOM", "Zoom", 0.1f, 4.f, 1.f, "×"},
	{"SHIFT X", "Horizontal shift", -1.f, 1.f, 0.f, "%", 100.f},
	{"SHIFT Y", "Vertical shift", -1.f, 1.f, 0.f, "%", 100.f},
	{"MIRROR X", "Mirror X", 0.f, 1.f, 0.f, "", 1.f, true},
	{"MIRROR Y", "Mirror Y", 0.f, 1.f, 0.f, "", 1.f, true},
}}, 6, 36.f};

inline constexpr int mirrorXControl = 4;
inline constexpr int mirrorYControl = 5;

inline constexpr EffectSpec gradeSpec{"Grade", {{
	{"B&W", "Black & white", 0.f, 1.f, 0.f, "%", 100.f},
	{"HUE", "Hue", -180.f, 180.f, 0.f, "°"},
	{"SAT", "Saturation", 0.f, 2.f, 1.f, "×"},
	{"CONTRAST", "Contrast", 0.f, 3.f, 1.f, "×"},
	{"INVERT", "Invert", 0.f, 1.f, 0.f, "", 1.f, true},
}}, 5, 0.1f};

template <Pass pass>
constexpr const EffectSpec& effectSpec() {
	if constexpr (pass == Pass::Blend)
		return blendSpec;
	else if constexpr (pass == Pass::Key)
		return keySpec;
	else if constexpr (pass == Pass::Transform)
		return transformSpec;
	else {
		static_assert(pass == Pass::Grade);
		return gradeSpec;
	}
}

template <Pass pass>
struct ImageEffect : ResettableEffect<CvModule<effectSpec<pass>().controlCount>> {
	static constexpr int image = 0;
	static constexpr int secondary = 1;
	static constexpr int mask = 2;
	static constexpr int firstCv = pass == Pass::Blend ? 3 : 1;
	static constexpr const EffectSpec& spec = effectSpec<pass>();
	static constexpr int resetInput = firstCv + spec.controlCount;
	static constexpr int blendModeParam = spec.controlCount;
	static constexpr int swapParam = blendModeParam + 1;

	dsp::ClockDivider sampleControls;

	ImageEffect() {
		this->config(spec.controlCount + (pass == Pass::Blend ? 2 : 0), resetInput + 1, 1, 0);
		for (int index = 0; index < spec.controlCount; ++index) {
			const auto& control = spec.controls[index];
			if (control.toggle)
				this->configSwitch(index, control.min, control.max, control.initial, control.name, {"Off", "On"});
			else
				this->configParam(index, control.min, control.max, control.initial, control.name, control.unit,
					0.f, control.displayScale);
			this->configInput(firstCv + index, std::string(control.name) + " CV");
		}
		this->configInput(image, pass == Pass::Blend ? "Video A" : "Video");
		if constexpr (pass == Pass::Blend) {
			this->configSwitch(blendModeParam, 0.f, blendModes.size() - 1, 0.f, "Blend mode", blendModes);
			this->configSwitch(swapParam, 0.f, 1.f, 0.f, "Swap A/B", {"A then B", "B then A"});
			this->configInput(secondary, "Video B");
			this->configInput(mask, "Luminance mask");
		}
		this->configOutput(0, "Video");
		this->configInput(resetInput, "Reset effect trigger");
		this->configBypass(image, 0);
		sampleControls.setDivision(16);
	}

	void processVideo(const Module::ProcessArgs&) override {
		this->effectReset.process(this->getInput(resetInput));
		if (!sampleControls.process())
			return;
		for (int index = 0; index < spec.controlCount; ++index) {
			const auto& control = spec.controls[index];
			const float scale = index == 0 ? spec.cvScale : (control.max - control.min) / 10.f;
			const bool wrap = index == 0 && pass == Pass::Transform;
			this->cv[index].update(this->getParam(index).getValue(), this->getInput(firstCv + index), scale, control.min, control.max, wrap,
				control.toggle);
		}
	}

	int blendMode() {
		return clamp(static_cast<int>(this->getParam(blendModeParam).getValue()), 0, static_cast<int>(blendModes.size()) - 1);
	}

	float value(int index) {
		const float current = this->cv[index].value(this->getParam(index).getValue());
		if constexpr (pass == Pass::Transform) {
			if (index == 0)
				return current * 0.017453293f;
		}
		if constexpr (pass == Pass::Grade) {
			if (index == 1)
				return current / 360.f;
		}
		return current;
	}
};

// A wired Blend peer can be empty, or a tone control can switch to
// passthrough after another reader cached R16. Preserve every normalized
// sample before forwarding to a reader that may ignore texture swizzles.
struct GrayExpansion {
	std::shared_ptr<LinkedProgram> expand;
	Frame forward(Frame frame,RenderTarget& target) {
		if (!frame.compactGray) return frame;
		if (!expand) expand=LinkedProgram::acquire("opaque-gray-expand",[] {
			return VideoProgram::link("#version 130\nvoid main(){gl_Position=gl_Vertex;}",
				"#version 130\nuniform sampler2D image; void main(){gl_FragColor=texelFetch(image,ivec2(gl_FragCoord.xy),0);}");
		});
		const Size size=frame.texture.size;
		ScopedGlState restore;
		if (!expand->id || !target.resize(size,GL_RGBA16))
			return {{},"Could not expand grayscale input"};
		glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
		glViewport(0,0,size.width,size.height);
		glUseProgram(expand->id);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D,frame.texture.id);
		glUniform1i(glGetUniformLocation(expand->id,"image"),0);
		glRectf(-1.f,-1.f,1.f,1.f);
		++stats.passes;
		frame.texture=target.texture;
		frame.compactGray=false;
		return frame;
	}
};

template <Pass pass>
struct ImageEffectEvaluator final : CachedVideoEvaluator<1> {
	using Effect = ImageEffect<pass>;
	static constexpr const EffectSpec& spec = Effect::spec;
	Effect& effect;
	RenderTarget target;
	std::array<float,spec.controlCount> priorControls{};
	std::array<uint64_t,3> priorInputs{};
	uint64_t version=0;
	int priorSwitches=0;

	explicit ImageEffectEvaluator(Effect& module) : effect(module) {}
	static bool sampled(Effect* m,int port,const GraphSnapshot& graph) {
		if (!m || m->isBypassed()) return false;
		if constexpr (pass==Pass::Key || pass==Pass::Grade) return port==Effect::image;
		if constexpr (pass==Pass::Blend) {
			if (port==Effect::mask) return true;
			// A single connected image passes through without a shader.
			return GLEW_VERSION_3_0 && (port==Effect::image || port==Effect::secondary)
				&& graph.source({m->graphId(),port==Effect::image ? Effect::secondary : Effect::image});
		}
		return false;
	}
	bool samplesOnly(int port,const GraphSnapshot& graph) const override {
		return sampled(&effect,port,graph);
	}

	GrayExpansion expansion;
	Frame forward(Frame frame) {
		if (frame.compactGray) version=0;
		return expansion.forward(frame,target);
	}
	bool acceptsVideoInput(int port) const override {
		return port >= 0 && port < Effect::firstCv;
	}

	Frame evaluate(const RenderContext& context, int) override {
		const GraphInput primary{effect.graphId(),Effect::image};
		if (effect.isBypassed()) return forward(readVideo(primary,context));
		const Frame image = pass==Pass::Blend || pass==Pass::Key || pass==Pass::Grade
			? readSampledVideo(primary,context) : readVideo(primary,context);
		if (image.error)
			return image;

		Frame second;
		Frame mask;
		if constexpr (pass == Pass::Blend) {
			second = readSampledVideo(GraphInput{effect.graphId(), Effect::secondary}, context);
			if (second.error) return second;
			if (!image.texture.id) return forward(second);
			if (!second.texture.id) return forward(image);
			mask = readSampledVideo(GraphInput{effect.graphId(), Effect::mask}, context);
			if (mask.error)
				return mask;
		}
		if (!image.texture.id)
			return image;

		const Size size = image.texture.size;
		bool allocated=target.texture.id && target.texture.size==size;

		std::array<float, spec.controlCount> controls{};
		for (int index = 0; index < spec.controlCount; ++index)
			controls[index] = effect.value(index);
		int switches = 0;
		if constexpr (pass == Pass::Blend)
			switches = effect.blendMode();
		else if constexpr (pass == Pass::Transform)
			switches = (controls[mirrorXControl] >= .5f ? 1 : 0) | (controls[mirrorYControl] >= .5f ? 2 : 0);
		else if constexpr (pass == Pass::Grade)
			switches = controls[4] >= .5f ? 1 : 0;
		std::array<uint64_t,3> inputs{image.version,second.version,mask.version};
		bool swap = false;
		if constexpr (pass == Pass::Blend) {
			swap = effect.getParam(Effect::swapParam).getValue() >= .5f;
			if (swap && second.texture.id != image.texture.id)
				std::swap(inputs[0], inputs[1]);
		}
		bool stable=image.version && (!second.texture.id || second.version) && (!mask.texture.id || mask.version);
		if(allocated && stable && version && inputs==priorInputs && priorControls==controls && switches==priorSwitches){
			++stats.reused;
			return {target.texture,nullptr,version};
		}
		auto prepare = [&](GLint format) {
			if (!target.resize(size, format)) return false;
			glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
			glViewport(0, 0, size.width, size.height);
			return true;
		};
		const Frame failed{{}, "Could not allocate the video frame"};
		auto dispatch = [&](auto op, auto... textures) {
			if (!prepare(pointwise::format<decltype(op)>()))
				return false;
			pointwise::draw(context.program, textures..., op);
			return true;
		};
		// Transform and the test oracle retain the original positional GL bindings.
		if (pass == Pass::Transform || pointwise::useReference) {
			if (!prepare(pass == Pass::Grade || pass == Pass::Transform ? GL_RGBA16 : GL_RGBA16F))
				return failed;
			Texture base = image.texture, layer = second.texture;
			if (swap) std::swap(base, layer);
			const auto control = [&controls](size_t i) { return i < controls.size() ? controls[i] : 0.f; };
			context.program.draw(pass, size, base, layer, switches,
				control(0), control(1), control(2), control(3), mask.texture);
		} else if constexpr (pass == Pass::Grade) {
			pointwise::Grade op{controls[0], controls[1], controls[2], controls[3], controls[4] >= .5f};
			if (!dispatch(op, image.texture)) return failed;
		} else if constexpr (pass == Pass::Key) {
			pointwise::Key op{controls[0], controls[1], controls[2] > .5f};
			if (!dispatch(op, image.texture)) return failed;
		} else if constexpr (pass == Pass::Blend) {
			pointwise::Blend op{controls[0], pointwise::BlendMode(switches), swap};
			if (!dispatch(op, image.texture, second.texture, mask.texture)) return failed;
		}
		priorInputs=inputs;priorControls=controls;priorSwitches=switches;
		version=stable?contentVersion():0;
		return {target.texture, nullptr,version};
	}
};

template <Pass pass>
struct ImageEffectPanel : VideoNode {
	using Effect = ImageEffect<pass>;
	static constexpr const EffectSpec& spec = Effect::spec;
	std::unique_ptr<ImageEffectEvaluator<pass>> evaluator;
	bool samplesOnly(int port,const GraphSnapshot& graph) const override {
		return ImageEffectEvaluator<pass>::sampled(static_cast<Effect*>(module),port,graph);
	}

	ImageEffectPanel(Effect* effect) : VideoNode(effect, pass == Pass::Blend ? 8 : 12, spec.name) {
		if constexpr (pass == Pass::Blend) {
			videoInputColumn(std::array{"A", "B", "MASK"});
			auto* swap = createWidget<BlendStripButton>(Vec(65.f, (rowY(0) + rowY(1)) * .5f - 10.f));
			swap->box.size = Vec(40.f, 20.f);
			swap->text = "SWAP";
			swap->glow = true;
			swap->lit = [effect] { return effect && effect->getParam(Effect::swapParam).getValue() >= .5f; };
			swap->fire = [effect] {
				if (!effect) return;
				auto* q = effect->getParamQuantity(Effect::swapParam);
				auto* action = new history::ParamChange;
				action->name = "swap blend inputs";
				action->moduleId = effect->id;
				action->paramId = Effect::swapParam;
				action->oldValue = q->getValue();
				action->newValue = action->oldValue >= .5f ? 0.f : 1.f;
				q->setValue(action->newValue);
				APP->history->push(action);
			};
			addChild(swap);
			auto* mode = createWidget<BlendStripButton>(Vec(inset, 147.f));
			mode->box.size = Vec(box.size.x - 2.f * inset, 17.f);
			mode->label = [effect] { return blendModeLabels[effect ? effect->blendMode() : 0]; };
			mode->fire = [effect] { if (effect) parameterMenu(effect, Effect::blendModeParam, blendModes); };
			addChild(mode);
			addChild(new Section({Vec(inset, 169.f), Vec(box.size.x - 2.f * inset, 115.f)}, Section::Controls));
			addInput(createInputCentered<CvPort>(Vec(portOffset, 181.f), effect, Effect::firstCv));
			addChild(new Caption(Vec(portOffset + 20.f, 181.f), "MIX CV", NVG_ALIGN_LEFT));
			auto* fader = createParam<VideoFader>(Vec(), effect, 0);
			fader->box.pos = Vec((box.size.x - fader->box.size.x) / 2.f, 195.f);
			fader->box.size.y = 76.f;
			fader->modulation = effect ? &effect->cv[0] : nullptr;
			addParam(fader);
			inputSection(1);
			resetIn(effect, Effect::resetInput, 0);
		}
		else {
			controls(spec.controlCount);
			for (int index = 0; index < spec.controlCount; ++index) {
				auto* knob = cvRow(effect, index, Effect::firstCv + index, effect ? &effect->cv[index] : nullptr, index,
					spec.controls[index].caption);
				if (spec.controls[index].toggle) {
					knob->speed = 40.f;
					knob->forceLinear = true;
					knob->cycleOnClick = true;
				}
			}
			inputSection(2);
			videoIn(Effect::image);
			resetIn(effect, Effect::resetInput, 1);
		}
		videoOut();
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (!evaluator)
			evaluator = std::make_unique<ImageEffectEvaluator<pass>>(*static_cast<Effect*>(module));
		return evaluator->render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}
};

} // namespace video
