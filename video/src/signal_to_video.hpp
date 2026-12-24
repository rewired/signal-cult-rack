#pragma once

namespace video {

struct SignalToVideo : StyledModule {
	enum { MODE, RANGE, RESOLUTION, FREE_WIDTH, FREE_HEIGHT, RASTER_SIZE, SYNC_DELAY, PARAMS };
	enum { SIGNAL, SYNC, INPUTS };

	LatestFrame<RasterFrame> completed;
	std::atomic<unsigned> generation{0};
	uint64_t routing = 0;
	dsp::SchmittTrigger syncTrigger;
	RasterFrame assembling;
	std::atomic<float> level{0.f};
	int pixel = 0;
	int countdown = -1;
	int format = -1;
	bool external = false;
	bool collecting = false;

	SignalToVideo() {
		config(PARAMS, INPUTS, 1, 0);
		configSwitch(MODE, 0.f, 1.f, 0.f, "Mode", {"Level", "Raster"});
		configSwitch(RANGE, 0.f, 1.f, 0.f, "Signal range", {"0–10 V", "±5 V"});
		configParam(RESOLUTION, 0.f, freeMode, 0.f, "Level resolution")->snapEnabled = true;
		configParam(FREE_WIDTH, 1.f, dimensionLimit, 1280.f, "Free width", " px")->snapEnabled = true;
		configParam(FREE_HEIGHT, 1.f, dimensionLimit, 720.f, "Free height", " px")->snapEnabled = true;
		configParam(RASTER_SIZE, 0.f, rasterSizes.size() - 1, defaultRaster, "Raster size")->snapEnabled = true;
		configParam(SYNC_DELAY, 0.f, 64.f, 0.f, "Sync delay", " samples")->snapEnabled = true;
		configInput(SIGNAL, "CV or audio");
		configInput(SYNC, "Raster frame sync");
		configOutput(0, "Grayscale video");
	}

	bool rasterMode() { return getParam(MODE).getValue() >= .5f; }

	int resolutionMode() {
		return clamp(static_cast<int>(getParam(RESOLUTION).getValue()), 0, freeMode);
	}

	Size freeSize() {
		return {clamp(static_cast<int>(getParam(FREE_WIDTH).getValue()), 1, dimensionLimit),
			clamp(static_cast<int>(getParam(FREE_HEIGHT).getValue()), 1, dimensionLimit)};
	}

	Size resolution() {
		const int mode = resolutionMode();
		return mode == freeMode ? freeSize() : presets[mode].size;
	}

	void process(const ProcessArgs&) override {
		const float volts = getInput(SIGNAL).getVoltage();
		const float offset = getParam(RANGE).getValue() < .5f ? 0.f : .5f;
		const float brightness = getInput(SIGNAL).isConnected() && std::isfinite(volts)
			? clamp(volts * .1f + offset, 0.f, 1.f) : 0.f;
		const auto revision = takeRevision->load(std::memory_order_relaxed);
		if (routing != revision) {
			routing = revision;
			format = -1;
			++generation;
		}
		if (!rasterMode()) {
			if (format != -1) ++generation;
			format = -1;
			level.store(brightness, std::memory_order_relaxed);
			return;
		}

		const int selected = rasterIndex(*this, RASTER_SIZE);
		const bool hasSync = getInput(SYNC).isConnected();
		if (selected != format || hasSync != external) {
			assembling.generation = ++generation;
			format = selected;
			external = hasSync;
			assembling.size = rasterSizes[selected].size;
			assembling.valid = true;
			pixel = 0;
			countdown = -1;
			collecting = !hasSync;
			syncTrigger.reset();
		}
		if (hasSync && syncTrigger.process(getInput(SYNC).getVoltage(), .1f, 1.f))
			countdown = clamp(static_cast<int>(getParam(SYNC_DELAY).getValue()), 0, 64);
		if (countdown == 0) {
			pixel = 0;
			collecting = true;
		}
		if (countdown >= 0)
			--countdown;
		if (!collecting)
			return;

		assembling.pixels[textureIndex(assembling.size, pixel)] = brightness;
		if (++pixel == rasterSamples(assembling.size)) {
			completed.publish(assembling);
			pixel = 0;
			collecting = !hasSync;
		}
	}
};

struct SignalToVideoState : EvaluationState {
	static constexpr int outputCount = 1;
	bool accepts(int) const { return false; }
	RasterFrame current;
	bool uploaded = false;
	std::array<uint16_t, maxRasterSamples * 4> transfer{};

	void drainFrames() {
		auto* converter = static_cast<SignalToVideo*>(module);
		if (!converter)
			return;
		const bool raster = converter->rasterMode();
		const Size size = rasterSizes[rasterIndex(*converter, SignalToVideo::RASTER_SIZE)].size;
		const auto revision = converter->generation.load();
		if (!raster || current.size != size || current.generation != revision)
			current.valid = false;
		if (auto* next = converter->completed.consume()) {
			if (raster && next->size == size && next->generation == revision) {
				current = *next;
				uploaded = false;
			}
		}
	}

	Frame renderNode(const RenderContext& context, int) override {
		auto* converter = static_cast<SignalToVideo*>(module);
		if (converter->isBypassed())
			return {};
		const bool isRaster = converter->rasterMode();
		drainFrames();
		const Size size = isRaster ? rasterSizes[rasterIndex(*converter, SignalToVideo::RASTER_SIZE)].size
			: context.format.canvas(converter->resolution());
		auto& target = targets[0];
		if (target.texture.size != size)
			uploaded = false;
		if (!target.resize(size, GL_RGBA16))
			return {{}, "Could not allocate the grayscale texture"};
		if (!isRaster || !current.valid) {
			const float value = isRaster ? 0.f : converter->level.load(std::memory_order_relaxed);
			glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
			glViewport(0, 0, size.width, size.height);
			glClearColor(value, value, value, 1.f);
			glClear(GL_COLOR_BUFFER_BIT);
			uploaded = false;
		}
		else if (!uploaded) {
			for (int pixel = 0; pixel < rasterSamples(size); ++pixel) {
				const auto value = static_cast<uint16_t>(std::lround(current.pixels[pixel] * 65535.f));
				auto* rgba = transfer.data() + pixel * 4;
				rgba[0] = rgba[1] = rgba[2] = value;
				rgba[3] = 65535;
			}
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, target.texture.id);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size.width, size.height, GL_RGBA, GL_UNSIGNED_SHORT, transfer.data());
			uploaded = true;
		}
		return {target.texture, nullptr};
	}

	void releaseState() override {
		uploaded = false;
	}
};

struct SignalToVideoPanel : EvaluationPanel<VideoNode, SignalToVideoState> {
	using Adapter = EvaluationPanel<VideoNode, SignalToVideoState>;
	SignalToVideo* converter;
	Choice* alignChoice = nullptr;
	explicit SignalToVideoPanel(SignalToVideo* module) : Adapter(module, 16, "Signal to Video"), converter(module) {
		selectionButton(*this, Vec(inset, bodyTop), Vec(102, choiceHeight), [this] {
			return converter && converter->rasterMode() ? "Raster" : "Level";
		}, [this] { if (converter) parameterMenu(converter, SignalToVideo::MODE, {"Level", "Raster"}); });
		selectionButton(*this, Vec(126, bodyTop), Vec(102, choiceHeight), [this] {
			return converter && converter->getParam(SignalToVideo::RANGE).getValue() >= .5f ? "±5 V" : "0–10 V";
		}, [this] { if (converter) parameterMenu(converter, SignalToVideo::RANGE, {"0–10 V", "±5 V"}); });
		selectionButton(*this, Vec(inset, bodyTop + choicePitch), Vec(216, choiceHeight), [this] {
			if (converter && converter->rasterMode())
				return rasterLabel(rasterIndex(*converter, SignalToVideo::RASTER_SIZE));
			const auto project = currentProjectFormat();
			if (project.master >= 0)
				return "Master  " + sizeLabel(project.size);
			const int mode = converter ? converter->resolutionMode() : 0;
			return std::string(mode == freeMode ? "Free" : presets[mode].ratio) + "   "
				+ sizeLabel(converter ? converter->resolution() : presets[0].size);
		}, [this] {
			if (!converter)
				return;
			if (converter->rasterMode())
				openRasterMenu(converter, SignalToVideo::RASTER_SIZE);
			else if (currentProjectFormat().master < 0)
				openResolutions(converter);
		});
		alignChoice = new Choice;
		alignChoice->box = math::Rect(Vec(inset, bodyTop + 2.f * choicePitch), Vec(216, choiceHeight));
		alignChoice->label = [this] {
			return string::f("Sync delay: %d samples", converter ? static_cast<int>(converter->getParam(SignalToVideo::SYNC_DELAY).getValue()) : 0);
		};
		alignChoice->open = [this] {
			if (!converter)
				return;
			auto* menu = createMenu();
			for (int delay : {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64}) {
				menu->addChild(createCheckMenuItem(std::to_string(delay) + " samples", "",
					[this, delay] { return converter->getParam(SignalToVideo::SYNC_DELAY).getValue() == delay; },
					[this, delay] { converter->getParamQuantity(SignalToVideo::SYNC_DELAY)->setValue(delay); }));
			}
		};
		alignChoice->visible = false;
		addChild(alignChoice);
		addChild(new Section({Vec(inset, bodyTop + 3.f * choicePitch), Vec(216, 42)}, Section::Glass));
		inputSection(2);
		signalIn(SignalToVideo::SIGNAL, 0, "SIGNAL");
		signalIn(SignalToVideo::SYNC, 1, "SYNC");
		videoOut();
	}

	void step() override {
		this->renderer.drainFrames();
		alignChoice->visible = converter && converter->rasterMode();
		VideoNode::step();
	}

	void draw(const DrawArgs& args) override {
		VideoNode::draw(args);
		const bool raster = converter && converter->rasterMode();
		const std::string label = raster ? (this->renderer.current.valid ? "Receiving pixels" : "Waiting for a frame")
			: string::f("Brightness  %.1f%%", converter ? converter->level.load(std::memory_order_relaxed) * 100.f : 0.f);
		drawText(args.vg, Vec(box.size.x / 2.f, bodyTop + 3.f * choicePitch + 21.f), label, 11.f, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
	}
};

} // namespace video
