#pragma once

namespace video {

struct ChannelModule : StyledModule {
	enum { SPACE, PARAMS };
	inline static const std::vector<std::string> spaces{"RGBA", "Lab + Alpha", "HSV + Alpha", "HSL + Alpha"};
	inline static constexpr std::array<const char*, 4> names{
		"Red / L* / Hue", "Green / a* / Saturation", "Blue / b* / Value / Lightness", "Alpha"
	};

	ChannelModule(int inputs, int outputs) {
		config(PARAMS, inputs, outputs, 0);
		configSwitch(SPACE, 0.f, spaces.size() - 1, 0.f, "Color space", spaces);
	}

	bool samplesChannel(int port) {
		return !isBypassed() && port>=0 && size_t(port)<inputs.size();
	}

	int space() { return std::clamp(int(std::round(getParam(SPACE).getValue())), 0, int(spaces.size()) - 1); }
};

struct ChannelSplit : ChannelModule {
	ChannelSplit() : ChannelModule(1, 4) {
		configInput(0, "Video");
		for (int channel = 0; channel < 4; ++channel)
			configOutput(channel, names[channel]);
	}
};

struct ChannelJoin : ChannelModule {
	ChannelJoin() : ChannelModule(4, 1) {
		for (int channel = 0; channel < 4; ++channel)
			configInput(channel, names[channel]);
		configOutput(0, "RGBA video");
	}
};

struct ChannelSplitEvaluator final : CachedVideoEvaluator<4> {
	ChannelModule& module;
	std::array<RenderTarget, 4> targets;

	explicit ChannelSplitEvaluator(ChannelModule& module) : module(module) {}
	bool samplesOnly(int port,const GraphSnapshot&) const override { return module.samplesChannel(port); }
	bool acceptsVideoInput(int port) const override { return port == 0; }

	Frame evaluate(const RenderContext& context, int output) override {
		if (module.isBypassed())
			return {};
		const Frame source = readSampledVideo(GraphInput{module.graphId(), 0}, context);
		if (!source.texture.id)
			return source;
		const Size size = source.texture.size;
		auto& target = targets[output];
		// Split stores each component (including alpha) as opaque gray.
		// Qualify each outlet independently, retaining the UNorm16 boundary.
		const bool compact = !pointwise::useReference && RenderTarget::supportsGraySampling()
			&& context.sampledOnly({module.graphId(),output});
		const bool configure = target.internalFormat!=GL_R16 || !(target.texture.size==size);
		if (compact && target.resize(size,GL_R16)) {
			if (configure) target.sampleAsOpaqueGray();
		}
		else if (!target.resize(size,GL_RGBA16))
			return {{}, "Could not allocate the channel texture"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		if (pointwise::useReference)
			context.program.draw(Pass::ChannelSplit, size, source.texture, {}, output, module.space());
		else {
			pointwise::ChannelSplit op{pointwise::Space(module.space()), pointwise::Component(output)};
			pointwise::draw(context.program, size, op, source.texture);
		}
		Frame result{target.texture};
		result.opaqueGray=true;
		result.compactGray=target.internalFormat==GL_R16;
		return result;
	}
};

struct ChannelJoinEvaluator final : CachedVideoEvaluator<1> {
	ChannelModule& module;
	RenderTarget target;

	explicit ChannelJoinEvaluator(ChannelModule& module) : module(module) {}
	bool samplesOnly(int port,const GraphSnapshot&) const override { return module.samplesChannel(port); }
	bool acceptsVideoInput(int port) const override { return port >= 0 && port < 4; }

	Frame evaluate(const RenderContext& context, int) override {
		if (module.isBypassed())
			return {};
		std::array<Texture, 4> channels{};
		Size size;
		for (int channel = 0; channel < 4; ++channel) {
			const Frame frame = readSampledVideo(GraphInput{module.graphId(), channel}, context);
			if (frame.error)
				return frame;
			channels[channel] = frame.texture;
			if (frame.texture.id && size.width == 0)
				size = frame.texture.size;
		}
		if (size.width == 0)
			return {};
		if (!pointwise::useReference) {
			pointwise::ChannelJoin op{pointwise::Space(module.space())};
			return pointwise::render(context.program, target, size, op,
				"Could not allocate the RGBA texture", channels);
		}
		if (!target.resize(size, GL_RGBA16))
			return {{}, "Could not allocate the RGBA texture"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		context.program.draw(Pass::ChannelJoin, size, channels[0], channels[1], 0, module.space(), 0, 0, 0, channels[2], channels[3]);
		return {target.texture, nullptr};
	}
};

template<typename Evaluator>
struct ChannelPanel : VideoNode {
	std::unique_ptr<Evaluator> evaluator;

	bool samplesOnly(int port,const GraphSnapshot&) const override {
		return module && static_cast<ChannelModule*>(module)->samplesChannel(port);
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (!evaluator)
			evaluator = std::make_unique<Evaluator>(*static_cast<ChannelModule*>(module));
		return evaluator->render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}

	using VideoNode::VideoNode;
	inline static constexpr std::array<const char*, 4> labels[] = {
		{"RED", "GREEN", "BLUE", "ALPHA"},
		{"L*", "a*", "b*", "ALPHA"},
		{"HUE", "SAT", "VALUE", "ALPHA"},
		{"HUE", "SAT", "LIGHT", "ALPHA"}
	};
	std::array<Caption*, 4> captions{};
	int displayedSpace = 0;

	int space() const { return module ? static_cast<ChannelModule*>(module)->space() : 0; }

	void step() override {
		const int current = space();
		if (current != displayedSpace) {
			for (size_t i = 0; i < captions.size(); ++i)
				captions[i]->text = labels[current][i];
			displayedSpace = current;
		}
		VideoNode::step();
	}
};

inline void channelSpaceButton(VideoNode& panel, ChannelModule* module, float y) {
	selectionButton(panel, Vec(panel.inset, y), Vec(panel.box.size.x - 2.f * panel.inset, panel.choiceHeight), [module] {
		return ChannelModule::spaces[module ? module->space() : 0];
	}, [module] { if (module) parameterMenu(module, ChannelModule::SPACE, ChannelModule::spaces); });
}

struct ChannelSplitPanel : ChannelPanel<ChannelSplitEvaluator> {
	explicit ChannelSplitPanel(ChannelSplit* module) : ChannelPanel(module, 8, "Split") {
		videoInputColumn(std::array{"IN"});
		channelSpaceButton(*this, module, 103.f);
		captions = videoOutputColumn(labels[0]);
	}
};

struct ChannelJoinPanel : ChannelPanel<ChannelJoinEvaluator> {
	explicit ChannelJoinPanel(ChannelJoin* module) : ChannelPanel(module, 8, "Join") {
		captions = videoInputColumn(labels[0], VideoKind::Channel);
		channelSpaceButton(*this, module, lowerChoiceY);
		videoOut();
	}
};

} // namespace video
