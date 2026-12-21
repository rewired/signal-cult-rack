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

	int space() { return std::clamp(int(std::round(getParam(SPACE).getValue())), 0, int(spaces.size()) - 1); }
};

struct ChannelPanel : VideoNode {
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

struct ChannelSplit : ChannelModule {
	ChannelSplit() : ChannelModule(1, 4) {
		configInput(0, "Video");
		for (int channel = 0; channel < 4; ++channel)
			configOutput(channel, names[channel]);
	}
};

struct ChannelSplitPanel : ChannelPanel {
	explicit ChannelSplitPanel(ChannelSplit* module) : ChannelPanel(module, 8, "Split") {
		videoInputColumn(std::array{"IN"});
		channelSpaceButton(*this, module, 103.f);
		captions = videoOutputColumn(labels[0]);
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (module->isBypassed())
			return {};
		const Frame source = readVideo(getInput(0), context);
		if (!source.texture.id)
			return source;
		const Size size = source.texture.size;
		auto& target = targets[output];
		if (!target.resize(size, GL_RGBA16))
			return {{}, "Could not allocate the channel texture"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		context.program.draw(Pass::ChannelSplit, size, source.texture, {}, output, space());
		return {target.texture, nullptr};
	}
};

struct ChannelJoin : ChannelModule {
	ChannelJoin() : ChannelModule(4, 1) {
		for (int channel = 0; channel < 4; ++channel)
			configInput(channel, names[channel]);
		configOutput(0, "RGBA video");
	}
};

struct ChannelJoinPanel : ChannelPanel {
	explicit ChannelJoinPanel(ChannelJoin* module) : ChannelPanel(module, 8, "Join") {
		captions = videoInputColumn(labels[0]);
		channelSpaceButton(*this, module, lowerChoiceY);
		videoOut();
	}

	Frame renderNode(const RenderContext& context, int) override {
		if (module->isBypassed())
			return {};
		std::array<Texture, 4> channels{};
		Size size;
		for (int channel = 0; channel < 4; ++channel) {
			const Frame frame = readVideo(getInput(channel), context);
			if (frame.error)
				return frame;
			channels[channel] = frame.texture;
			if (frame.texture.id && size.width == 0)
				size = frame.texture.size;
		}
		if (size.width == 0)
			return {};
		auto& target = targets[0];
		if (!target.resize(size, GL_RGBA16))
			return {{}, "Could not allocate the RGBA texture"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		context.program.draw(Pass::ChannelJoin, size, channels[0], channels[1], 0, space(), 0, 0, 0, channels[2], channels[3]);
		return {target.texture, nullptr};
	}
};

} // namespace video
