#pragma once

namespace video {

struct BlendPlus : ResettableEffect<CvModule<11>> {
	static constexpr int layers = 8;
	static constexpr int master = layers;
	static constexpr int buses = 2;
	enum { MODE = layers + 1, MUTE = MODE + layers, SOLO = MUTE + layers + 1,
		ROUTE = SOLO + layers, BUS_OPACITY = ROUTE + layers, BUS_MUTE = BUS_OPACITY + buses,
		BUS_TO_MAIN = BUS_MUTE + buses, BUS_SOLO = BUS_TO_MAIN + buses, PREVIEW = BUS_SOLO + buses, PARAMS };
	enum { CHAIN = 2 * layers, FIRST_CV, BUS_CV = FIRST_CV + layers + 1,
		LAYER_RETURN = BUS_CV + buses, BUS_RETURN = LAYER_RETURN + layers, RESET = BUS_RETURN + buses, INPUTS };
	enum { MAIN_OUT, BUS_OUT, DIRECT_OUT = BUS_OUT + buses,
		LAYER_SEND = DIRECT_OUT + layers, BUS_SEND = LAYER_SEND + layers, OUTPUTS = BUS_SEND + buses };
	enum { MAIN, GROUP_A, GROUP_B };
	inline static const std::vector<std::string> routes{"Master", "Group A", "Group B"};
	dsp::ClockDivider sampleControls;

	BlendPlus() {
		config(PARAMS, INPUTS, OUTPUTS, 0);
		for (int i = 0; i <= master; ++i) {
			const std::string label = i == master ? "Master" : "Layer " + std::to_string(i + 1);
			configParam(i, 0.f, 1.f, 1.f, label + " opacity", "%", 0.f, 100.f);
			configInput(FIRST_CV + i, label + " opacity CV");
			configSwitch(MUTE + i, 0.f, 1.f, 0.f, label + " mute", {"Off", "On"});
			if (i == master)
				continue;
			configInput(2 * i, label + " video");
			configInput(2 * i + 1, label + " luminance mask");
			configSwitch(MODE + i, 0.f, blendModes.size() - 1, 0.f, label + " blend mode", blendModes);
			configSwitch(SOLO + i, 0.f, 1.f, 0.f, label + " solo", {"Off", "On"});
			configSwitch(ROUTE + i, MAIN, GROUP_B, MAIN, label + " destination", routes);
			configOutput(DIRECT_OUT + i, label + " direct video");
			configOutput(LAYER_SEND + i, label + " insert send");
			configInput(LAYER_RETURN + i, label + " insert return");
		}
		for (int bus = 0; bus < buses; ++bus) {
			const auto& label = routes[GROUP_A + bus];
			configParam(BUS_OPACITY + bus, 0.f, 1.f, 1.f, label + " opacity", "%", 0.f, 100.f);
			configInput(BUS_CV + bus, label + " opacity CV");
			configSwitch(BUS_MUTE + bus, 0.f, 1.f, 0.f, label + " mute", {"Off", "On"});
			configSwitch(BUS_SOLO + bus, 0.f, 1.f, 0.f, label + " solo", {"Off", "On"});
			configSwitch(BUS_TO_MAIN + bus, 0.f, 1.f, 1.f, label + " to master", {"Off", "On"});
			configOutput(BUS_OUT + bus, label + " video");
			configOutput(BUS_SEND + bus, label + " insert send");
			configInput(BUS_RETURN + bus, label + " insert return");
		}
		configSwitch(PREVIEW, 0.f, 1.f, 0.f, "Channel previews", {"Off", "On"})->randomizeEnabled = false;
		configInput(CHAIN, "Chain video / master background");
		configInput(RESET, "Reset mixer trigger");
		configOutput(MAIN_OUT, "Master video");
		configBypass(CHAIN, MAIN_OUT);
		sampleControls.setDivision(16);
	}

	void processVideo(const ProcessArgs&) override {
		effectReset.process(getInput(RESET));
		if (!sampleControls.process())
			return;
		for (int i = 0; i <= master; ++i)
			cv[i].update(getParam(i).getValue(), getInput(FIRST_CV + i), .1f, 0.f, 1.f);
		for (int bus = 0; bus < buses; ++bus)
			cv[master + 1 + bus].update(getParam(BUS_OPACITY + bus).getValue(), getInput(BUS_CV + bus), .1f, 0.f, 1.f);
	}

	float opacity(int i) { return cv[i].value(getParam(i).getValue()); }
	float busOpacity(int bus) { return cv[master + 1 + bus].value(getParam(BUS_OPACITY + bus).getValue()); }
	bool enabled(int param) { return getParam(param).getValue() >= .5f; }
	int mode(int i) { return clamp(static_cast<int>(getParam(MODE + i).getValue()), 0, static_cast<int>(blendModes.size()) - 1); }
	int route(int i) { return clamp(static_cast<int>(getParam(ROUTE + i).getValue()), int(MAIN), int(GROUP_B)); }
};

struct BlendPlusEvaluator final : CachedVideoEvaluator<BlendPlus::OUTPUTS + BlendPlus::buses, BlendPlus::OUTPUTS> {
	static constexpr int soloBusOut = BlendPlus::OUTPUTS;
	static constexpr int renderOutputs = soloBusOut + BlendPlus::buses;
	BlendPlus& mixer;
	// Nested send and bus requests share the same outlet cache as external
	// consumers, including the live preview row and insert returns.
	VideoEvaluator& dispatch;

	explicit BlendPlusEvaluator(BlendPlus& module, VideoEvaluator* live = nullptr)
		: mixer(module), dispatch(live ? *live : *this) {}

	static bool sampled(BlendPlus* m,int port,const GraphSnapshot& graph) {
		if (!m || m->isBypassed() || port<0) return false;
		if (port<BlendPlus::CHAIN && port%2) return true;
		// Sends can expose a raw layer and a unity direct output can forward
		// either a layer or its insert return. Chain and bus returns also pass through.
		const bool layer=port<BlendPlus::CHAIN;
		if (!layer && (port<BlendPlus::LAYER_RETURN || port>=BlendPlus::BUS_RETURN)) return false;
		const int i=layer ? port/2 : port-BlendPlus::LAYER_RETURN;
		return !graph.connected({m->graphId(),BlendPlus::DIRECT_OUT+i})
			&& (!layer || !graph.connected({m->graphId(),BlendPlus::LAYER_SEND+i}));
	}
	bool samplesOnly(int port,const GraphSnapshot& graph) const override {
		return sampled(&mixer,port,graph);
	}
	bool acceptsVideoInput(int port) const override {
		return (port >= 0 && port <= BlendPlus::CHAIN) ||
			(port >= BlendPlus::LAYER_RETURN && port < BlendPlus::RESET);
	}

	struct Layer {
		Texture video, mask;
		float opacity = 0.f;
		int mode = 0;
	};
	std::array<RenderTarget, renderOutputs> outputTargets;
	RenderTarget scratch;

	Frame evaluate(const RenderContext& context, int output) override {
		if (output >= BlendPlus::LAYER_SEND && output < BlendPlus::BUS_SEND)
			return readVideo(GraphInput{mixer.graphId(), 2 * (output - BlendPlus::LAYER_SEND)}, context);
		if (output >= BlendPlus::DIRECT_OUT && output < BlendPlus::LAYER_SEND)
			return renderDirect(context, output);
		if (mixer.isBypassed())
			return output == BlendPlus::MAIN_OUT ? readVideo(GraphInput{mixer.graphId(), BlendPlus::CHAIN}, context) : Frame{};

		if (output == BlendPlus::MAIN_OUT) {
			bool solo = false;
			for (int i = 0; i < BlendPlus::layers; ++i)
				solo |= mixer.enabled(BlendPlus::SOLO + i);
			for (int bus = 0; bus < BlendPlus::buses; ++bus)
				solo |= mixer.enabled(BlendPlus::BUS_SOLO + bus);
			const float level = mixer.enabled(BlendPlus::MUTE + BlendPlus::master) ? 0.f : mixer.opacity(BlendPlus::master);
			return renderMix(context, BlendPlus::MAIN, solo, output, level);
		}

		if (output >= BlendPlus::BUS_SEND && output < BlendPlus::OUTPUTS)
			return renderMix(context, BlendPlus::GROUP_A + output - BlendPlus::BUS_SEND, false, output, 1.f);

		const bool solo = output >= soloBusOut;
		const int bus = output - (solo ? soloBusOut : BlendPlus::BUS_OUT);
		return renderBus(context, bus, solo, output);
	}

	Frame readLayer(const RenderContext& context, int i, bool direct=false) {
		bool patched = false;
		const GraphInput insert{mixer.graphId(), BlendPlus::LAYER_RETURN + i};
		// Direct and send outputs may also be the root of a take, with no
		// downstream wire in the snapshot. Never opt in from those paths.
		const auto returned = direct ? readVideo(insert,context,&patched)
			: readSampledVideo(insert,context,&patched);
		if (patched) return returned;
		if (direct) return dispatch.render(context, BlendPlus::LAYER_SEND + i);
		return readSampledVideo({mixer.graphId(),2*i},context);
	}

	Frame renderBus(const RenderContext& context, int bus, bool solo, int output) {
		const int route = BlendPlus::GROUP_A + bus;
		if (solo) {
			bool selected = false;
			for (int i = 0; i < BlendPlus::layers; ++i)
				selected |= mixer.route(i) == route && mixer.enabled(BlendPlus::SOLO + i) && !mixer.enabled(BlendPlus::MUTE + i);
			if (!selected)
				return {};
		}
		const float level = mixer.enabled(BlendPlus::BUS_MUTE + bus) ? 0.f : mixer.busOpacity(bus);
		bool patched = false;
		auto frame = readVideo(GraphInput{mixer.graphId(), BlendPlus::BUS_RETURN + bus}, context, &patched);
		if (!patched && solo)
			return renderMix(context, route, true, output, level);
		if (!patched)
			frame = dispatch.render(context, BlendPlus::BUS_SEND + bus);
		return applyOpacity(context, frame, output, level);
	}

	Frame renderMix(const RenderContext& context, int route, bool solo, int output, float level) {
		const bool master = route == BlendPlus::MAIN;
		const auto base = master ? readVideo(GraphInput{mixer.graphId(), BlendPlus::CHAIN}, context) : Frame{};
		if (base.error && !solo)
			return base;
		Size canvas = base.texture.size;
		std::array<Layer, BlendPlus::layers + BlendPlus::buses> stack{};
		int count = 0;
		const auto addLayer = [&](const Layer& layer) {
			if (!canvas.width)
				canvas = layer.video.size;
			stack[count++] = layer;
		};
		if (master) {
			for (int group = 0; group < BlendPlus::buses; ++group) {
				if (!mixer.enabled(BlendPlus::BUS_TO_MAIN + group))
					continue;
				const bool partialBus = solo && !mixer.enabled(BlendPlus::BUS_SOLO + group);
				const auto frame = dispatch.render(context, (partialBus ? soloBusOut : int(BlendPlus::BUS_OUT)) + group);
				if (frame.error)
					return frame;
				if (frame.texture.id)
					addLayer({frame.texture, {}, 1.f, 0});
			}
		}
		for (int i = 0; i < BlendPlus::layers; ++i) {
			const float opacity = mixer.opacity(i);
			if (mixer.route(i) != route || mixer.enabled(BlendPlus::MUTE + i)
				|| (solo && !mixer.enabled(BlendPlus::SOLO + i)) || opacity <= 0.f)
				continue;
			const auto layer = readLayer(context, i);
			if (layer.error)
				return layer;
			if (!layer.texture.id)
				continue;
			const auto mask = readSampledVideo(GraphInput{mixer.graphId(), 2 * i + 1}, context);
			if (mask.error)
				return mask;
			addLayer({layer.texture, mask.texture, opacity, mixer.mode(i)});
		}
		if (!canvas.width) {
			for (int i = 0; i < BlendPlus::layers && !canvas.width; ++i) {
				if (mixer.route(i) == route)
					canvas = readLayer(context, i).texture.size;
			}
		}
		if (!canvas.width)
			return {};

		Texture current = solo ? Texture{} : base.texture;
		if (!count && current.id && level == 1.f)
			return {current};
		auto& result = outputTargets[output];
		if (level == 0.f)
			return composite(context, canvas, {}, {}, result, 0.f);
		if (!count)
			return composite(context, canvas, current, {}, result, level);
		for (int i = 0; i < count; ++i) {
			const int remaining = count - i - 1;
			auto& target = remaining % 2 ? scratch : result;
			const auto frame = composite(context, canvas, current, stack[i], target, remaining ? 1.f : level);
			if (frame.error)
				return frame;
			current = frame.texture;
		}
		return {current};
	}

	Frame renderDirect(const RenderContext& context, int output) {
		const int i = output - BlendPlus::DIRECT_OUT;
		if (mixer.isBypassed())
			return dispatch.render(context, BlendPlus::LAYER_SEND + i);
		const auto layer = readLayer(context, i, true);
		if (layer.error || !layer.texture.id)
			return layer;
		const float opacity = mixer.enabled(BlendPlus::MUTE + i) ? 0.f : mixer.opacity(i);
		auto& target = outputTargets[output];
		if (opacity <= 0.f)
			return composite(context, layer.texture.size, {}, {}, target, 0.f);
		const auto mask = readSampledVideo(GraphInput{mixer.graphId(), 2 * i + 1}, context);
		if (mask.error)
			return mask;
		if (opacity == 1.f && !mask.texture.id)
			return layer;
		return composite(context, layer.texture.size, {}, {layer.texture, mask.texture, opacity, 0}, target, 1.f);
	}

	Frame applyOpacity(const RenderContext& context, const Frame& frame, int output, float level) {
		if (frame.error || !frame.texture.id || level == 1.f)
			return frame;
		return composite(context, frame.texture.size, frame.texture, {}, outputTargets[output], level);
	}

	Frame composite(const RenderContext& context, Size canvas, Texture back, const Layer& layer, RenderTarget& target, float level) {
		if (!pointwise::useReference) {
			const auto size = layer.video.id ? layer.video.size : Size{};
			const auto op = pointwise::BlendPlusLayer::fit(pointwise::BlendMode(layer.mode),
				layer.opacity, level, size.width, size.height, canvas.width, canvas.height);
			return pointwise::render(context.program, target, canvas, op,
				"Could not allocate Blend+ frame", back, layer.video, layer.mask);
		}
		if (!target.resize(canvas, GL_RGBA16))
			return {{}, "Could not allocate Blend+ frame"};
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, canvas.width, canvas.height);
		const float aspect = layer.video.id
			? (static_cast<float>(layer.video.size.width) * canvas.height) / (static_cast<float>(layer.video.size.height) * canvas.width)
			: 1.f;
		context.program.draw(Pass::BlendPlus, canvas, back, layer.video, layer.mode,
			layer.opacity, std::max(1.f, 1.f / aspect), std::max(1.f, aspect), level, layer.mask);
		return {target.texture};
	}
};

struct BlendPlusPanel : VideoNode {
	bool samplesOnly(int port,const GraphSnapshot& graph) const override {
		return BlendPlusEvaluator::sampled(static_cast<BlendPlus*>(module),port,graph);
	}
	std::unique_ptr<BlendPlusEvaluator> evaluator;
	static constexpr float stripBottom = 350.f;
	static constexpr float faderTop = 134.f;
	static constexpr float faderBottom = stripBottom - 44.f;
	static constexpr float firstLayerX = 153.f;
	static constexpr float layerPitch = 76.f;
	static constexpr float busStripLeft = 728.f;
	static constexpr float outputBankLeft = 1011.f;
	static constexpr float busPitch = (outputBankLeft - busStripLeft - inset) / 3.f;
	static constexpr float insertOffset = 17.f;
	static constexpr float stripButtonY = faderBottom + 13.f;
	static constexpr float stripButtonHeight = 14.f;
	static constexpr float routeButtonY = stripButtonY + stripButtonHeight + 3.f;

	// One framebuffer for the whole row. Layer taps precede mute and opacity.
	struct PreviewRow : widget::OpenGlWidget {
		BlendPlusPanel* panel;
		VideoProgram program;
		double lastDraw = -1.;
		static constexpr float width = 56.f;

		explicit PreviewRow(BlendPlusPanel* owner) : panel(owner) {
			const float left = firstLayerX - width / 2.f;
			box = math::Rect(Vec(left, 5.f), Vec(busStripLeft + (BlendPlus::buses + .5f) * busPitch + width / 2.f - left, 32.f));
			dirtyOnSubpixelChange = false;
		}

		static constexpr int slots = BlendPlus::layers + BlendPlus::buses + 1;
		VideoHoverPreview* popup = nullptr;
		int hovered = -1;

		~PreviewRow() override { VideoHoverPreview::close(popup); }

		static float centerX(int slot) {
			return slot < BlendPlus::layers ? firstLayerX + slot * layerPitch
				: busStripLeft + (slot - BlendPlus::layers + .5f) * busPitch;
		}

		Frame source(const RenderContext& context, int slot) {
			if (slot < BlendPlus::layers)
				return panel->renderer().readLayer(context, slot);
			return panel->render(context, slot == slots - 1 ? int(BlendPlus::MAIN_OUT)
				: BlendPlus::BUS_OUT + slot - BlendPlus::layers);
		}

		void onHover(const HoverEvent& event) override {
			if (settings::tooltips && !APP->event->getDraggedWidget()) {
				for (int i = 0; i < slots; ++i) {
					if (std::abs(event.pos.x + box.pos.x - centerX(i)) > width / 2.f)
						continue;
					event.consume(this);
					if (popup && hovered == i)
						return;
					VideoHoverPreview::close(popup);
					hovered = i;
					new VideoHoverPreview(popup);
					popup->preview->source = [this, i](const RenderContext& context) { return source(context, i); };
					APP->scene->addChild(popup);
					return;
				}
			}
			VideoHoverPreview::close(popup);
		}

		void onLeave(const LeaveEvent&) override { VideoHoverPreview::close(popup); }

		void onHide(const HideEvent& event) override {
			VideoHoverPreview::close(popup);
			OpenGlWidget::onHide(event);
		}

		void step() override {
			const double now = APP->window->getFrameTime();
			if (now < lastDraw || now - lastDraw >= 1. / 12.)
				setDirty();
			FramebufferWidget::step();
		}

		void drawFramebuffer() override {
			ScopedGlState state;
			lastDraw = APP->window->getFrameTime();
			glClearColor(0.f, 0.f, 0.f, 0.f);
			glClear(GL_COLOR_BUFFER_BIT);
			if (!program.initialize())
				return;
			const RenderContext context{program, lastDraw};
			const Vec viewport = getFramebufferSize();
			const float scale = viewport.x / box.size.x;
			const auto show = [&](float x, const Frame& frame) {
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, state.drawFramebuffer);
				const float center = (x - box.pos.x) * scale;
				glEnable(GL_SCISSOR_TEST);
				glScissor(std::round(center - width * scale / 2.f), 0, std::round(width * scale), viewport.y);
				glClearColor(.04f, .04f, .04f, 1.f);
				glClear(GL_COLOR_BUFFER_BIT);
				glDisable(GL_SCISSOR_TEST);
				if (!frame.texture.id)
					return;
				const Size size = frame.texture.size;
				const float fit = std::min(width * scale / size.width, viewport.y / size.height);
				const int w = std::max(1, int(std::round(size.width * fit)));
				const int h = std::max(1, int(std::round(size.height * fit)));
				glViewport(std::round(center - w * .5f), (int(viewport.y) - h) / 2, w, h);
				program.draw(Pass::Preview, size, frame.texture);
			};
			for (int i = 0; i < slots; ++i)
				show(centerX(i), source(context, i));
		}

		void onContextDestroy(const ContextDestroyEvent& event) override {
			program.release();
			OpenGlWidget::onContextDestroy(event);
		}
	};

	PreviewRow* previews = nullptr;

	void step() override {
		if (previews)
			previews->setVisible(static_cast<BlendPlus*>(module)->enabled(BlendPlus::PREVIEW));
		VideoNode::step();
	}

	explicit BlendPlusPanel(BlendPlus* mixer) : VideoNode(mixer, 72, "Blend+", nullptr, BlendPlusEvaluator::renderOutputs) {
		toggle(mixer, BlendPlus::PREVIEW, 1040.f, 48.f, "PREVIEW", false, 15.f);
		if (mixer) {
			previews = new PreviewRow(this);
			previews->setVisible(mixer->enabled(BlendPlus::PREVIEW));
			addChild(previews);
		}
		addInputBank(mixer);
		for (int i = 0; i < BlendPlus::layers; ++i) {
			const float x = firstLayerX + layerPitch * i;
			addStrip(mixer, i, x, layerPitch - 10.f, "LAYER " + std::to_string(i + 1));
			insertPair(x, BlendPlus::LAYER_SEND + i, BlendPlus::LAYER_RETURN + i);
			auto* mode = stripButton(x + insertOffset, 66.f, 38.f, "");
			mode->label = [mixer, i] { return blendModeLabels[mixer ? mixer->mode(i) : 0]; };
			mode->paramId = BlendPlus::MODE + i;
			mode->fire = [mixer, i] { if (mixer) parameterMenu(mixer, BlendPlus::MODE + i, blendModes); };
			toggle(mixer, BlendPlus::MUTE + i, x - 13.f, 22.f, "M");
			toggle(mixer, BlendPlus::SOLO + i, x + 13.f, 22.f, "S", true);
			routeButton(mixer, i, BlendPlus::MAIN, x - 15.f, 26.f, "MSTR");
			routeButton(mixer, i, BlendPlus::GROUP_A, x + 6.5f, 13.f, "A");
			routeButton(mixer, i, BlendPlus::GROUP_B, x + 21.5f, 13.f, "B");
		}
		const float firstBusX = busStripLeft + busPitch / 2.f;
		for (int bus = 0; bus < BlendPlus::buses; ++bus) {
			const float x = firstBusX + busPitch * bus;
			addStrip(mixer, BlendPlus::master + 1 + bus, x, busPitch - inset, bus == 0 ? "GROUP A" : "GROUP B");
			insertPair(x, BlendPlus::BUS_SEND + bus, BlendPlus::BUS_RETURN + bus);
			toggle(mixer, BlendPlus::BUS_MUTE + bus, x - 13.f, 22.f, "M");
			toggle(mixer, BlendPlus::BUS_SOLO + bus, x + 13.f, 22.f, "S", true);
			toggle(mixer, BlendPlus::BUS_TO_MAIN + bus, x, 26.f, "MSTR", false, routeButtonY);
		}
		const float masterX = firstBusX + 2.f * busPitch;
		addStrip(mixer, BlendPlus::master, masterX, busPitch - inset, "MASTER");
		addInput(createInputCentered<CvPort>(Vec(masterX, 107.f), mixer, BlendPlus::FIRST_CV + BlendPlus::master));
		addChild(new Caption(Vec(masterX, 122.f), "CV"));
		toggle(mixer, BlendPlus::MUTE + BlendPlus::master, masterX, 22.f, "M");

		addOutputBank();
	}

	void draw(const DrawArgs& args) override {
		VideoNode::draw(args);
		auto* vg = args.vg;
		nvgBeginPath(vg);
		const auto divider = [vg](float x) {
			nvgMoveTo(vg, x, 46.f);
			nvgLineTo(vg, x, stripBottom);
		};
		for (int layer = 1; layer < BlendPlus::layers; ++layer)
			divider(firstLayerX + layerPitch * (layer - .5f));
		for (int bus = 1; bus < BlendPlus::buses; ++bus)
			divider(busStripLeft + busPitch * bus);
		nvgStrokeColor(vg, themed(0x858588, 0x88888b));
		nvgStrokeWidth(vg, .65f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		const float layerEnd = firstLayerX + layerPitch * (BlendPlus::layers - .5f);
		divider(firstLayerX - layerPitch * .5f);
		divider((layerEnd + busStripLeft) * .5f);
		divider(busStripLeft + busPitch * BlendPlus::buses);
		divider(busStripLeft + busPitch * (BlendPlus::buses + 1));
		nvgStrokeColor(vg, themed(0x424245, 0xd7d6d3));
		nvgStrokeWidth(vg, 2.f);
		nvgStroke(vg);
	}

	static float bankRow(int layer) {
		return 72.f + 26.f * layer;
	}

	void addInputBank(BlendPlus* mixer) {
		addChild(new Caption(Vec(49.f, groupTitleY), "IN"));
		addChild(new Caption(Vec(85.f, groupTitleY), "MASK"));
		addChild(new Section({Vec(inset, 58.f), Vec(94.f, 210.f)}, Section::InputArea));
		for (int layer = 0; layer < BlendPlus::layers; ++layer) {
			const float y = bankRow(layer);
			addChild(new Caption(Vec(25.f, y), std::to_string(layer + 1)));
			addInput(createInputCentered<VideoPort>(Vec(49.f, y), module, 2 * layer));
			auto* mask = createInputCentered<VideoPort>(Vec(85.f, y), module, 2 * layer + 1);
			mask->kind = VideoKind::Mask;
			addInput(mask);
		}
		addChild(new Section({Vec(inset, 273.f), Vec(94.f, 77.f)}, Section::InputArea));
		addChild(new Caption(Vec(40.f, 293.f), "CHAIN"));
		addInput(createInputCentered<VideoPort>(Vec(85.f, 293.f), module, BlendPlus::CHAIN));
		addChild(new Caption(Vec(40.f, 330.f), "RESET"));
		addInput(createInputCentered<CvPort>(Vec(85.f, 330.f), mixer, BlendPlus::RESET));
		reset = mixer ? &mixer->effectReset : nullptr;
	}

	void addOutputBank() {
		const float width = box.size.x - inset - outputBankLeft;
		addChild(new Caption(Vec(outputBankLeft + width / 2.f, groupTitleY), "OUTPUTS"));
		addChild(new Section({Vec(outputBankLeft, 58.f), Vec(width, 210.f)}, Section::OutputArea));
		for (int layer = 0; layer < BlendPlus::layers; ++layer)
			bankOutput(BlendPlus::DIRECT_OUT + layer, bankRow(layer), "D" + std::to_string(layer + 1));
		addChild(new Section({Vec(outputBankLeft, 273.f), Vec(width, 77.f)}, Section::OutputArea));
		bankOutput(BlendPlus::BUS_OUT, 286.f, "A");
		bankOutput(BlendPlus::BUS_OUT + 1, 311.f, "B");
		bankOutput(BlendPlus::MAIN_OUT, 336.f, "MSTR");
	}

	void bankOutput(int id, float y, std::string label) {
		addOutput(createOutputCentered<VideoPort>(Vec(box.size.x - inset - 14.f, y), module, id));
		addChild(new Caption(Vec(outputBankLeft + 15.f, y), std::move(label), NVG_ALIGN_CENTER, true));
	}

	void insertPair(float x, int send, int returning) {
		const float jackX = x - insertOffset;
		addChild(new Section({Vec(jackX - 14.f, 58.f), Vec(28.f, 33.f)}, Section::OutputArea));
		addChild(new Section({Vec(jackX - 14.f, 94.f), Vec(28.f, 33.f)}, Section::InputArea));
		addOutput(createOutputCentered<VideoPort>(Vec(jackX, 71.f), module, send));
		addInput(createInputCentered<VideoPort>(Vec(jackX, 107.f), module, returning));
		addChild(new Caption(Vec(jackX, 86.f), "SEND", NVG_ALIGN_CENTER, true));
		addChild(new Caption(Vec(jackX, 122.f), "RTN"));
	}

	void addStrip(BlendPlus* mixer, int index, float x, float width, const std::string& heading) {
		addChild(new Caption(Vec(x, groupTitleY), heading));
		addChild(new Section({Vec(x - width / 2.f, bodyTop), Vec(width, stripBottom - bodyTop)}, Section::Controls));
		const int param = index > BlendPlus::master ? BlendPlus::BUS_OPACITY + index - BlendPlus::master - 1 : index;
		if (index != BlendPlus::master) {
			const float cvX = x + insertOffset;
			addInput(createInputCentered<CvPort>(Vec(cvX, 107.f), mixer, BlendPlus::FIRST_CV + index));
			addChild(new Caption(Vec(cvX, 124.f), "CV"));
		}
		auto* fader = createParam<VideoFader>(Vec(), mixer, param);
		fader->box.pos = Vec(x - fader->box.size.x / 2.f, faderTop);
		fader->box.size.y = faderBottom - faderTop;
		fader->modulation = mixer ? &mixer->cv[index] : nullptr;
		addParam(fader);
	}

	BlendStripButton* stripButton(float x, float y, float width, const char* text) {
		auto* button = createWidget<BlendStripButton>(Vec(x - width / 2.f, y));
		button->box.size = Vec(width, stripButtonHeight);
		button->text = text;
		addChild(button);
		return button;
	}

	static void setStripParam(Module& mixer, int param, float value) {
		auto* quantity = mixer.getParamQuantity(param);
		const float previous = quantity->getValue();
		if (previous == value)
			return;
		auto* change = new history::ParamChange;
		change->name = "change " + string::lowercase(quantity->name);
		change->moduleId = mixer.id;
		change->paramId = param;
		change->oldValue = previous;
		change->newValue = value;
		quantity->setValue(value);
		APP->history->push(change);
	}

	void toggle(BlendPlus* mixer, int param, float x, float width, const char* text, bool solo = false, float y = stripButtonY) {
		auto* button = stripButton(x, y, width, text);
		button->solo = solo;
		button->paramId = param;
		button->glow = true;
		button->lit = [mixer, param] { return mixer && mixer->enabled(param); };
		button->fire = [mixer, param] {
			if (mixer)
				setStripParam(*mixer, param, mixer->enabled(param) ? 0.f : 1.f);
		};
	}

	void routeButton(BlendPlus* mixer, int layer, int route, float x, float width, const char* text) {
		auto* button = stripButton(x, routeButtonY, width, text);
		button->glow = true;
		button->paramId = BlendPlus::ROUTE + layer;
		button->paramValue = route;
		button->lit = [mixer, layer, route] { return (mixer ? mixer->route(layer) : BlendPlus::MAIN) == route; };
		button->fire = [mixer, layer, route] {
			if (mixer)
				setStripParam(*mixer, BlendPlus::ROUTE + layer, route);
		};
	}

	BlendPlusEvaluator& renderer() {
		if (!evaluator)
			evaluator = std::make_unique<BlendPlusEvaluator>(*static_cast<BlendPlus*>(module), this);
		return *evaluator;
	}

	Frame renderNode(const RenderContext& context, int output) override {
		return renderer().render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}
};

} // namespace video
