#pragma once

#include "media_player.hpp"

#include <osdialog.h>

namespace video {

struct Media : CvModule<2> {
	enum { PLAY_CV, LOOP_CV, RESTART_CV, PLAYHEAD_CV, FPS_CV, CLOCK_CV, TRIM_IN_CV, TRIM_OUT_CV, INPUTS };
	enum { SIZING, CLOCK_LENGTH, INTERPOLATION, TRIM_IN, TRIM_OUT, PARAMS };
	inline static const std::vector<std::string> sizingOptions{"Project default", "Fit", "Fill", "Stretch", "Pixel 1:1"};
	inline static constexpr std::array clockLengths{1, 2, 4, 8, 16, 32};
	inline static const std::vector<std::string> clockLabels{"1 pulse", "2 pulses", "4 pulses", "8 pulses", "16 pulses", "32 pulses"};
	inline static const std::vector<std::string> interpolationOptions{"Frame hold", "Frame blend"};
	MediaPlayer player;
	ClockTransport clock;
	std::array<dsp::SchmittTrigger, PLAYHEAD_CV> triggers;
	std::atomic<unsigned> events{0};
	std::atomic<float> playhead{-1.f};
	std::atomic<float> fps{-1.f};
	dsp::ClockDivider samplePlayhead;

	Media() {
		config(PARAMS, INPUTS, 1, 0);
		configSwitch(SIZING, 0.f, sizingOptions.size() - 1, 0.f, "Media sizing", sizingOptions);
		configSwitch(CLOCK_LENGTH, 0.f, clockLengths.size() - 1, 0.f, "Pulses per clip", clockLabels);
		configSwitch(INTERPOLATION, 0.f, 1.f, 0.f, "Playhead and clock interpolation", interpolationOptions);
		configInput(PLAY_CV, "Play or pause trigger");
		configInput(LOOP_CV, "Toggle loop trigger");
		configInput(RESTART_CV, "Reset playhead to start");
		configInput(PLAYHEAD_CV, "Playhead position (0–10 V for 0–100%)");
		configInput(FPS_CV, "Playback rate (0–10 V for 0–100 fps)");
		configInput(CLOCK_CV, "Clip clock (overrides project clock)");
		configParam(TRIM_IN, 0.f, 1.f, 0.f, "Trim in", "%", 0.f, 100.f);
		configParam(TRIM_OUT, 0.f, 1.f, 1.f, "Trim out", "%", 0.f, 100.f);
		configInput(TRIM_IN_CV, "Trim in CV");
		configInput(TRIM_OUT_CV, "Trim out CV");
		configOutput(0, "Video");
		samplePlayhead.setDivision(16);
	}

	int sizingChoice() {
		return clamp(static_cast<int>(getParam(SIZING).getValue()), 0, static_cast<int>(sizingOptions.size()) - 1);
	}

	MediaFit sizing(const ProjectFormat& format) {
		const int choice = sizingChoice();
		return choice ? static_cast<MediaFit>(choice - 1) : format.fit;
	}

	void processVideo(const ProcessArgs& args) override {
		for (int index = 0; index < static_cast<int>(triggers.size()); ++index)
			if (triggers[index].process(getInput(index).getVoltage(), .1f, 1.f))
				events.fetch_or(1u << index, std::memory_order_relaxed);
		clock.process(getInput(CLOCK_CV), args.sampleTime);
		if (samplePlayhead.process()) {
			for (int i = 0; i < 2; ++i)
				cv[i].update(getParam(TRIM_IN + i).getValue(), getInput(TRIM_IN_CV + i), .1f, 0.f, 1.f);
			auto& input = getInput(PLAYHEAD_CV);
			const float voltage = input.getVoltage();
			const float position = input.isConnected() && std::isfinite(voltage)
				? std::round(clamp(voltage, 0.f, 10.f) * 1000.f) / 10000.f : -1.f;
			playhead.store(position, std::memory_order_relaxed);
			auto& rate = getInput(FPS_CV);
			const float rateVoltage = rate.getVoltage();
			fps.store(rate.isConnected() && std::isfinite(rateVoltage)
				? std::round(clamp(rateVoltage, 0.f, 10.f) * 100.f) * .1f : -1.f, std::memory_order_relaxed);
		}
	}

	float trim(int index) {
		return cv[index].value(getParam(TRIM_IN + index).getValue());
	}

	json_t* dataToJson() override {
		const auto state = player.snapshot();
		json_t* root = CvModule<2>::dataToJson();
		json_object_set_new(root, "path", json_string(state.path.c_str()));
		json_object_set_new(root, "playing", json_boolean(state.playing));
		json_object_set_new(root, "looping", json_boolean(state.looping));
		return root;
	}

	void dataFromJson(json_t* root) override {
		CvModule<2>::dataFromJson(root);
		const char* path = json_string_value(json_object_get(root, "path"));
		player.restore(path ? path : "", !json_is_false(json_object_get(root, "playing")),
			!json_is_false(json_object_get(root, "looping")));
	}

	void onReset(const ResetEvent& event) override {
		Module::onReset(event);
		player.restore("", true, true);
	}
};

struct MediaPanel : VideoNode {
	MediaPlayer::State state;
	std::shared_ptr<const MediaPixels> uploaded;
	std::shared_ptr<const MediaPixels> uploadedNext;
	bool fitted = false;
	MediaFit fittedMode = MediaFit::Fit;
	float fittedBlend = 0.f;
	float resetPlayhead = -1.f;
	double lastClock = -1.;
	double clockOrigin = 0.;
	bool usesLocalClock = false;
	float clockPhase = 0.f;
	bool clocked = false;
	bool manualScrub = false;
	double lastScrubFrame = -1.;
	const char* uploadError = nullptr;

	MediaPanel(Media* media) : VideoNode(media, 16, "Media") {
		addButton(Vec(inset, bodyTop), Vec(216, choiceHeight), [] { return "Load image, SVG or video…"; },
			[media] {
				if (!media)
					return;
				const auto previous = media->player.snapshot();
				const std::string directory = previous.path.empty() ? "" : system::getDirectory(previous.path);
				char* selected = osdialog_file(OSDIALOG_OPEN, directory.empty() ? nullptr : directory.c_str(), nullptr, nullptr);
				if (selected) {
					media->player.load(selected);
					std::free(selected);
				}
			});
		addChild(new Section({Vec(inset, bodyTop + choicePitch), Vec(216, 72)}, Section::Glass));
		constexpr float transportTop = rowTop(5);
		controlBank(inset, 108.f, 3, "TRANSPORT", transportTop);
		controlBank(125.f, 103.f, 3, "TRIM", transportTop);
		cvRow(media, Media::TRIM_IN, Media::TRIM_IN_CV, media ? &media->cv[0] : nullptr, 5, "IN", 1.f, 110.f);
		cvRow(media, Media::TRIM_OUT, Media::TRIM_OUT_CV, media ? &media->cv[1] : nullptr, 6, "OUT", 1.f, 110.f);
		transport(media, Media::PLAY_CV, rowY(5), "Play",
			[media] { if (media) media->player.togglePlaying(); }, [this] { return state.video && state.playing && !state.ended; });
		transport(media, Media::LOOP_CV, rowY(6), "Loop",
			[media] { if (media) media->player.toggleLooping(); }, [this] { return state.looping; });
		transport(media, Media::RESTART_CV, rowY(7), "Reset",
			[this, media] { if (media) restart(*media); }, {});
		inputSection(3);
		signalIn(Media::PLAYHEAD_CV, 0, "HEAD", "PLAY");
		signalIn(Media::FPS_CV, 1, "FPS", "CV");
		signalIn(Media::CLOCK_CV, 2, "CLOCK");
		videoOut();
	}

	void restart(Media& media) {
		resetPlayhead = media.playhead.load(std::memory_order_relaxed);
		lastScrubFrame = -1.;
		clockOrigin = std::max(0., lastClock);
		clockPhase = 0.f;
		media.player.setPlayhead(-1.f, false, media.trim(0), media.trim(1));
		media.player.restart();
	}

	void transport(Media* media, int input, float y, const char* label, std::function<void()> action, std::function<bool()> lit) {
		addInput(createInputCentered<CvPort>(Vec(portOffset, y), media, input));
		auto* button = createWidget<RoundAction>(Vec(50, y - 12));
		button->fire = std::move(action);
		button->lit = std::move(lit);
		addChild(button);
		addChild(new Caption(Vec(80, y), string::uppercase(label), NVG_ALIGN_LEFT));
	}

	void addButton(Vec pos, Vec size, std::function<std::string()> label, std::function<void()> action) {
		auto* button = new Choice;
		button->box = math::Rect(pos, size);
		button->label = std::move(label);
		button->open = std::move(action);
		button->menuIndicator = false;
		addChild(button);
	}

	void step() override {
		if (module) {
			auto* media = static_cast<Media*>(module);
			const unsigned triggers = media->events.exchange(0, std::memory_order_relaxed);
			if (triggers & (1u << Media::PLAY_CV))
				media->player.togglePlaying();
			if (triggers & (1u << Media::LOOP_CV))
				media->player.toggleLooping();
			if (triggers & (1u << Media::RESTART_CV))
				restart(*media);
			const float position = media->playhead.load(std::memory_order_relaxed);
			const bool manual = position >= 0.f && position != resetPlayhead;
			if (position != resetPlayhead)
				resetPlayhead = -1.f;
			const double localClock = media->clock.position.load(std::memory_order_relaxed);
			const bool local = localClock >= 0.;
			const auto frame = projectFrameAt(APP->window->getFrameTime());
			const double clock = local ? localClock : frame.format.clock;
			if (clock < lastClock || local != usesLocalClock)
				clockOrigin = 0.;
			lastClock = clock;
			usesLocalClock = local;
			const bool useClock = !manual && clock >= 0.;
			const bool submit = manual != manualScrub || useClock != clocked || lastScrubFrame != frame.time;
			manualScrub = manual;
			clocked = useClock;
			if (clocked) {
				const int length = clamp(static_cast<int>(media->getParam(Media::CLOCK_LENGTH).getValue()),
					0, static_cast<int>(Media::clockLengths.size()) - 1);
				if (state.playing)
					clockPhase = clipPhase(std::max(0., clock - clockOrigin), Media::clockLengths[length]);
			}
			if (submit) {
				lastScrubFrame = frame.time;
				const bool blend = media->getParam(Media::INTERPOLATION).getValue() >= .5f;
				media->player.setPlayhead(manual ? position : (clocked ? clockPhase : -1.f), blend, media->trim(0), media->trim(1));
			}
			media->player.setFps(media->fps.load(std::memory_order_relaxed));
			state = media->player.snapshot();
		}
		VideoNode::step();
	}

	void draw(const DrawArgs& args) override {
		VideoNode::draw(args);
		auto* media = static_cast<Media*>(module);
		const float start = media ? media->trim(0) : 0.f;
		const float end = media ? media->trim(1) : 1.f;
		const char* direction = start > end ? "REV" : start < end ? "FWD" : "HOLD";
		drawText(args.vg, Vec(176.f, rowY(7)), string::f("%.1f %s %.1f", 100.f * start, direction, 100.f * end),
			10.f, NVG_ALIGN_CENTER, brandRed(), "ShareTechMono-Regular.ttf");
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 20.f, 101.f, 200.f, 62.f);
		const auto line = [this, &args](float y, const std::string& value) {
			drawText(args.vg, Vec(20, y), value, 11, NVG_ALIGN_LEFT, brandRed(true), "ShareTechMono-Regular.ttf");
		};
		const auto format = currentProjectFormat();
		const bool project = format.master >= 0 && state.frame;
		if (!state.path.empty())
			line(project ? 109.f : 112.f, system::getFilename(state.path));
		if (state.frame) {
			const std::string fps = state.frameRate > 0. ? string::f("  ·  %.2f fps", state.frameRate) : "";
			if (project) {
				const auto sizing = static_cast<Media*>(module)->sizing(format);
				line(125, string::f("In  %d × %d", state.frame->size.width, state.frame->size.height) + fps);
				line(141, string::f("Out %d × %d  ·  ", format.size.width, format.size.height)
					+ mediaFits[static_cast<int>(sizing)]);
			}
			else {
				line(132, sizeLabel(state.frame->size) + fps);
			}
		}
		std::string status = state.loading ? "Loading…" : uploadError ? uploadError
			: state.ended ? "End of clip" : state.frame ? (state.video ? "Video" : "Still image") : "Choose a file";
		if (state.video && !state.seekable && (start != 0.f || end != 1.f)) {
			status = "Trim needs clip duration";
		} else if (state.playhead >= 0. && !state.ended) {
			status = string::f(clocked ? "CLOCK  ·  %.1f%%" : "Playhead  %.1f%%", state.playhead * 100.);
		} else if (state.video && state.forcedFps >= 0.f && !state.loading && !uploadError && !state.ended) {
			status = state.forcedFps == 0.f ? "FPS CV  ·  Hold" : string::f("FPS CV  ·  %.1f fps", state.forcedFps);
		} else if (state.video && state.frame && !state.loading && !uploadError) {
			const auto& frame = *state.frame;
			if (frame.format == MediaPixels::BGRA8)
				status += " · 8-bit Windows decode";
			else if (frame.sourceBits)
				status += string::f(" · %d-bit source", frame.sourceBits);
			else
				status += " · 16-bit decoder";
		}
		line(project ? 157.f : 152.f, state.error.empty() ? status : state.error);
		nvgRestore(args.vg);
	}

	void appendContextMenu(ui::Menu* menu) override {
		VideoNode::appendContextMenu(menu);
		auto* media = static_cast<Media*>(module);
		menu->addChild(createIndexSubmenuItem("Media sizing", Media::sizingOptions,
			[media] { return media->sizingChoice(); },
			[media](size_t option) { media->getParamQuantity(Media::SIZING)->setValue(option); }));
		menu->addChild(createIndexSubmenuItem("Pulses per clip", Media::clockLabels,
			[media] { return static_cast<size_t>(media->getParam(Media::CLOCK_LENGTH).getValue()); },
			[media](size_t option) { media->getParamQuantity(Media::CLOCK_LENGTH)->setValue(option); }));
		menu->addChild(createIndexSubmenuItem("Playhead and clock interpolation", Media::interpolationOptions,
			[media] { return static_cast<size_t>(media->getParam(Media::INTERPOLATION).getValue()); },
			[media](size_t option) { media->getParamQuantity(Media::INTERPOLATION)->setValue(option); }));
		menu->addChild(createMenuItem("Clear media", "", [media] { media->player.load(""); }, state.path.empty()));
	}

	static bool upload(RenderTarget& target, const MediaPixels& pixels) {
		const GLint storage = pixels.sixteenBit() ? GL_RGBA16 : GL_RGBA16F;
		if (!target.resize(pixels.size, storage))
			return false;
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, target.texture.id);
		const GLenum format = pixels.rgbOnly() ? GL_RGB : (pixels.format == MediaPixels::BGRA8 ? GL_BGRA : GL_RGBA);
		const GLenum type = pixels.sixteenBit() ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE;
		GLint alignment = 4;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pixels.size.width, pixels.size.height,
			format, type, pixels.bytes.data());
		glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
		return true;
	}

	Frame renderNode(const RenderContext& context, int) override {
		if (module->isBypassed())
			return {};
		auto* media = static_cast<Media*>(module);
		const auto current = CaptureClock::sample >= 0 ? media->player.captureAt(CaptureClock::instant) : media->player.snapshot();
		const auto& pixels = current.frame;
		if (!pixels) {
			uploaded.reset();
			uploadedNext.reset();
			targets[0].release();
			targets[1].release();
			targets[2].release();
			fitted = false;
			uploadError = nullptr;
			return {{}, current.error.empty() ? nullptr : "Could not load the media"};
		}
		auto& target = targets[0];
		if (uploaded != pixels) {
			fitted = false;
			if (!upload(target, *pixels)) {
				uploadError = "Could not allocate the media texture";
				return {{}, uploadError};
			}
			uploaded = pixels;
		}
		uploadError = nullptr;
		Texture nextTexture;
		const auto& next = current.nextFrame;
		const float blend = next && next->size == pixels->size ? current.blend : 0.f;
		if (blend > 0.f) {
			auto& buffer = targets[2];
			if (next != uploadedNext) {
				if (!upload(buffer, *next)) {
					uploadError = "Could not allocate the next clip frame";
					return {{}, uploadError};
				}
				uploadedNext = next;
				fitted = false;
			}
			nextTexture = buffer.texture;
		}
		const Size canvas = context.format.canvas(pixels->size);
		auto& scaled = targets[1];
		if (canvas == pixels->size && blend == 0.f) {
			if (scaled.texture.id)
				scaled.release();
			fitted = false;
			return {target.texture, nullptr};
		}
		const auto mode = media->sizing(context.format);
		if (!fitted || scaled.texture.size != canvas || fittedMode != mode || fittedBlend != blend) {
			if (!scaled.resize(canvas, GL_RGBA16))
				return {{}, "Could not allocate the project media texture"};
			const auto placement = placeMedia(pixels->size, canvas, mode);
			glBindFramebuffer(GL_FRAMEBUFFER, scaled.fbo);
			glViewport(0, 0, canvas.width, canvas.height);
			context.program.draw(Pass::MediaResize, canvas, target.texture, nextTexture, static_cast<int>(std::lround(65535.f * blend)),
				placement.scaleX, placement.scaleY, placement.offsetX, placement.offsetY);
			fittedMode = mode;
			fittedBlend = blend;
			fitted = true;
		}
		return {scaled.texture, nullptr};
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		uploaded.reset();
		uploadedNext.reset();
		fitted = false;
		VideoNode::onContextDestroy(event);
	}
};

} // namespace video
