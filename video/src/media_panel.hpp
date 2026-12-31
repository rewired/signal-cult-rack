#pragma once

#include "media_player.hpp"
#include "clip_audio.hpp"
#include "media_planes.hpp"
#include "media_upload.hpp"

#include <osdialog.h>

namespace video {

struct Media : CvModule<2> {
	enum { PLAY_CV, LOOP_CV, RESTART_CV, PLAYHEAD_CV, FPS_CV, CLOCK_CV, TRIM_IN_CV, TRIM_OUT_CV, INPUTS };
	enum { VIDEO, LEFT, RIGHT, POLY, OUTPUTS };
	enum { SIZING, CLOCK_LENGTH, INTERPOLATION, TRIM_IN, TRIM_OUT, PARAMS };
	inline static const std::vector<std::string> sizingOptions{"Project default", "Fit", "Fill", "Stretch", "Pixel 1:1"};
	inline static constexpr std::array clockLengths{1, 2, 4, 8, 16, 32};
	inline static const std::vector<std::string> clockLabels{"1 pulse", "2 pulses", "4 pulses", "8 pulses", "16 pulses", "32 pulses"};
	inline static const std::vector<std::string> interpolationOptions{"Frame hold", "Frame blend"};
	MediaPlayer player;
	ClockTransport clock;
	std::array<dsp::SchmittTrigger, PLAYHEAD_CV> triggers;
	dsp::RingBuffer<uint8_t, 4096> events;
	std::atomic<bool> eventOverflow{false};
	std::atomic<float> playhead{-1.f};
	std::atomic<float> fps{-1.f};
	dsp::ClockDivider samplePlayhead;

	// Audio drives the ordinary clip transport while patched. Only the UI
	// requests video frames. No file I/O, allocation or waiting in processVideo.
	ClipAudio audio;
	std::atomic<bool> needsAudio{false}, audioPlay{false}, audioLoop{false}, audioPingPong{false};
	std::atomic<double> duration{0.}, nativeRate{30.}, audioPhase{-1.}, initialPhase{0.};
	std::atomic<double> projectPhase{-1.}, projectSpeed{0.}, origin{0.};
	std::atomic<bool> useHead{false}, audioEnded{false};
	std::atomic<unsigned> seekSerial{0};
	unsigned previousSeek = 0;
	double phase = 0., previousProject = -1., lastPosition = -1.;
	bool primed = false;

	void togglePlayback() {
		if (audioEnded) seekAudio(0.);
		else player.togglePlaying();
	}

	void seekAudio(double value) {
		initialPhase.store(value);
		++seekSerial;
	}

	void processAudio(const ProcessArgs& args) {
		const bool connected = outputs[LEFT].isConnected() || outputs[RIGHT].isConnected() || outputs[POLY].isConnected();
		if (connected != needsAudio.load()) needsAudio = connected;
		if (!connected) return;
		const int channels = audio.count();
		const double seconds = duration.load();
		ClipAudio::Sample sample;
		if (channels && seconds > 0.) {
			const auto serial = seekSerial.load();
			if (previousSeek != serial) {
				previousSeek = serial;
				phase = initialPhase.load();
				primed = false;
				audioEnded = false;
				lastPosition = -1.;
				previousProject = -1.;
			}
			const double start = trim(0), span = trim(1) - start;
			const bool bounce = audioLoop.load() && audioPingPong.load();
			const double cycle = bounce ? 2. : 1.;
			audio.prefetchLoop(audioLoop.load() && !bounce ? std::max(0., start * seconds - (span < 0. ? 1. / 48000. : 0.)) : -1.);
			const bool playing = audioPlay.load();
			const auto local = clock.position.load();
			const auto project = projectPhase.load();
			const bool manual = useHead.load();
			const bool clocked = !manual && (local >= 0. || project >= 0.);
			const double forced = fps.load();
			if (manual) {
				const float v = inputs[PLAYHEAD_CV].getVoltage();
				if (std::isfinite(v)) phase = std::clamp(double(v) * .1, 0., 1.);
			} else if (clocked && playing) {
				if (local >= 0.) {
					const int length = clamp(int(params[CLOCK_LENGTH].getValue()), 0, int(clockLengths.size()) - 1);
					phase = clipPhase(local - origin.load(), clockLengths[length], bounce);
				} else {
					if (project != previousProject) phase = project;
					else phase = std::fmod(phase + projectSpeed.load() * args.sampleTime, cycle);
					previousProject = project;
				}
			}
			if (manual || clocked || audioLoop.load()) audioEnded = false;
			if (!bounce && phase > 1.) phase = 2. - phase;
			// Do not round a sample at the turnaround into the next audio page.
			if (bounce && !manual && std::abs(phase - 1.) < 1.e-12) phase = 1.;
			const bool returning = !manual && bounce && phase >= 1.;
			const double head = clipHead(phase);
			const double correction = ((span < 0.) != returning) ? 1. / 48000. : 0.;
			const double position = (start + head * span) * seconds;
			const bool moving = manual || clocked ? position != lastPosition : forced != 0.;
			lastPosition = position;
			const double at = std::max(0., position - correction);
			if (!primed || (playing && moving && span && !audioEnded)) {
				ClipAudio::Sample decoded;
				if (audio.read(at, decoded)) {
					primed = true;
					if (playing && moving && span && !audioEnded) sample = decoded;
				}
			}
			audioPhase.store(head, std::memory_order_relaxed);
			if (primed && playing && !manual && !clocked && span && forced != 0. && !audioEnded) {
				const double speed = forced < 0. ? 1. : forced / nativeRate.load();
				phase += speed / (args.sampleRate * std::abs(span) * seconds);
				if (phase >= cycle - 1.e-12) {
					if (audioLoop.load()) phase = std::fmod(std::max(cycle, phase), cycle);
					else { phase = 1.; audioEnded = true; }
				}
			}
		} else if (audioPhase.load() >= 0.) audioPhase = -1.;
		outputs[LEFT].setVoltage(sample.left);
		outputs[RIGHT].setVoltage(sample.right);
		outputs[POLY].setChannels(std::max(1, channels));
		for (int c = 0; c < std::max(1, channels); ++c)
			outputs[POLY].setVoltage(sample.poly[c], c);
	}

	Media() {
		config(PARAMS, INPUTS, OUTPUTS, 0);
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
		configOutput(VIDEO, "Video");
		configOutput(LEFT, "Audio left (stereo mix, ±5 V)");
		configOutput(RIGHT, "Audio right (stereo mix, ±5 V)");
		configOutput(POLY, "Audio channels 1–8 (up to 7.1, ±5 V)");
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
			if (triggers[index].process(getInput(index).getVoltage(), .1f, 1.f)) {
				if (events.full())
					eventOverflow.store(true, std::memory_order_relaxed);
				else
					events.push(uint8_t(index));
			}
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
		processAudio(args);
	}

	float trim(int index) {
		return cv[index].value(getParam(TRIM_IN + index).getValue());
	}

	json_t* dataToJson() override {
		const auto state = player.snapshot();
		json_t* root = CvModule<2>::dataToJson();
		json_object_set_new(root, "path", json_string(state.path.c_str()));
		json_object_set_new(root,"native420",json_boolean(player.native420));
		json_object_set_new(root,"hardware420",json_boolean(player.upload->hardware.load()));
		json_object_set_new(root,"decodeThreads",json_integer(player.upload->threads.load()));
		json_object_set_new(root, "playing", json_boolean(state.playing));
		json_object_set_new(root, "pingPong", json_boolean(state.pingPong));
		json_object_set_new(root, "looping", json_boolean(state.looping));
		return root;
	}

	void dataFromJson(json_t* root) override {
		CvModule<2>::dataFromJson(root);
		const char* path = json_string_value(json_object_get(root, "path"));
		player.configureDecoder(!json_is_false(json_object_get(root,"native420")),
			json_is_true(json_object_get(root,"hardware420")),int(json_integer_value(json_object_get(root,"decodeThreads"))));
		player.restore(path ? path : "", !json_is_false(json_object_get(root, "playing")),
			!json_is_false(json_object_get(root, "looping")), json_is_true(json_object_get(root, "pingPong")));
	}

	void onReset(const ResetEvent& event) override {
		Module::onReset(event);
		player.restore("", true, true);
		player.configureDecoder(true,false,0);
	}
};

struct MediaState : EvaluationState {
	static constexpr int outputCount = 1;
	bool accepts(int) const { return false; }
	MediaPlanes planes;
	uint64_t originalVersion=0, scaledVersion=0;
	MediaUpload transfers;
	struct Meter {
		uint64_t lastDecoded=0,lastUs=0,uploads=0,skips=0,seen=0;
		double start=-1,decodedFps=0,uploadFps=0,readMs=0,skipRate=0;
		void sample(double now,const DecoderUpload& source){
			if(start>=0 && now-start<1.)return;
			auto decoded=source.decoded.load(), us=source.waitUs.load();
			if(start>=0){
				decodedFps=(decoded-lastDecoded)/(now-start);
				uploadFps=uploads/(now-start);
				skipRate=skips/(now-start);
				readMs=decoded>lastDecoded?(us-lastUs)/1000./(decoded-lastDecoded):0.;
			}
			start=now;lastDecoded=decoded;lastUs=us;uploads=skips=0;
		}
	} meter;
	void releaseUpload(){
		planes.release();
		transfers.release();
	}
	~MediaState(){releaseUpload();}
	MediaPlayer::State state;
	std::shared_ptr<const MediaPixels> uploaded;
	std::shared_ptr<const MediaPixels> uploadedNext;
	bool fitted = false;
	MediaFit fittedMode = MediaFit::Fit;
	float fittedBlend = 0.f;
	const char* uploadError = nullptr;
	bool upload(RenderTarget& target, const MediaPixels& pixels) {
		if(pixels.planar())return planes.upload(target,pixels);
		planes.release();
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
		GLint previous=0;
		glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&previous);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,pixels.unpack);
		const void* data=pixels.unpack?nullptr:pixels.bytes.data();
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pixels.size.width, pixels.size.height,format,type,data);
		transfers.submitted(pixels);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER,previous);
		glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
		return true;
	}

	Frame renderNode(const RenderContext& context, int) override {
		if (module->isBypassed())
			return {};
		auto* media = static_cast<Media*>(module);
		const auto current = context.offline ? state : CaptureClock::sample >= 0 ? media->player.captureAt(CaptureClock::instant) : media->player.snapshot();
		const auto& pixels = current.frame;
		if (!pixels) {
			releaseUpload();
			uploaded.reset();
			uploadedNext.reset();
			targets[0].release();
			targets[1].release();
			targets[2].release();
			fitted = false;
			uploadError = nullptr;
			return {{}, current.error.empty() ? nullptr : "Could not load the media"};
		}
		if(!context.offline){
			auto bytes=pixels->byteCount();
			transfers.prepare(media->player.upload,current.video && !current.pingPong && !pixels->planar() && bytes>=4u*1024*1024?bytes:0);
		}
		auto& target = targets[0];
		if (uploaded != pixels) {
			fitted = false;
			if (!upload(target, *pixels)) {
				uploadError = "Could not allocate the media texture";
				return {{}, uploadError};
			}
			if(!context.offline && current.video){
				++meter.uploads;
				if(meter.seen && current.publication>meter.seen+1)
					meter.skips+=current.publication-meter.seen-1;
				meter.seen=current.publication;
			}
			uploaded = pixels;
			originalVersion=contentVersion();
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
		const Size canvas = context.format.canvas(pixels->sourceSize());
		auto& scaled = targets[1];
		if (canvas == pixels->size && pixels->size == pixels->sourceSize() && blend == 0.f) {
			if (scaled.texture.id)
				scaled.release();
			fitted = false;
			return {target.texture, nullptr,originalVersion};
		}
		const auto mode = media->sizing(context.format);
		if (!fitted || scaled.texture.size != canvas || fittedMode != mode || fittedBlend != blend) {
			if (!scaled.resize(canvas, GL_RGBA16))
				return {{}, "Could not allocate the project media texture"};
			const auto placement = placeMedia(pixels->sourceSize(), canvas, mode);
			glBindFramebuffer(GL_FRAMEBUFFER, scaled.fbo);
			glViewport(0, 0, canvas.width, canvas.height);
			context.program.draw(Pass::MediaResize, canvas, target.texture, nextTexture, static_cast<int>(std::lround(65535.f * blend)),
				placement.scaleX, placement.scaleY, placement.offsetX, placement.offsetY);
			fittedMode = mode;
			fittedBlend = blend;
			fitted = true;
			scaledVersion=contentVersion();
		}
		return {scaled.texture, nullptr,scaledVersion};
	}

	void releaseState() override {
		releaseUpload();
		uploaded.reset();
		uploadedNext.reset();
		fitted = false;
	}
};

struct MediaPanel : EvaluationPanel<VideoNode, MediaState> {
	using Adapter = EvaluationPanel<VideoNode, MediaState>;
	float resetPlayhead = -1.f;
	double lastClock = -1.;
	double clockOrigin = 0.;
	bool usesLocalClock = false;
	double clockPhase = 0.;
	bool clocked = false;
	bool manualScrub = false;
	std::shared_ptr<MediaTimeline> audioSource;
	double projectTime = -1.;
	bool followingAudio = false;
	double lastScrubFrame = -1.;

	MediaPlayer::State state;
	MediaPanel(Media* media) : Adapter(media, 16, "Media") {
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
		cvRow(media, Media::TRIM_IN, Media::TRIM_IN_CV, media ? &media->cv[0] : nullptr, 5, "IN", 1.f, 110.f, bodyTop, 106.f);
		cvRow(media, Media::TRIM_OUT, Media::TRIM_OUT_CV, media ? &media->cv[1] : nullptr, 6, "OUT", 1.f, 110.f, bodyTop, 106.f);
		transport(media, Media::PLAY_CV, rowY(5), "Play",
			[media] { if (media) media->togglePlayback(); },
			[this, media] { return media && state.video && state.playing && !state.ended && !media->audioEnded; });
		transport(media, Media::LOOP_CV, rowY(6), "Loop",
			[media] { if (media) media->player.toggleLooping(); }, [this] { return state.looping; });
		transport(media, Media::RESTART_CV, rowY(7), "Reset",
			[this, media] { if (media) restart(*media); }, {});
		// Seven jacks within the original 16 HP. Keep video at output ID 0.
		addChild(new Section({Vec(10, ioTop), Vec(92, ioHeight)}, Section::InputArea));
		addChild(new Section({Vec(106, ioTop), Vec(124, ioHeight)}, Section::OutputArea));
		for (int i = 0; i < 3; ++i) {
			const float x = 26 + 30 * i;
			addInput(createInputCentered<CvPort>(Vec(x, portY), media, Media::PLAYHEAD_CV + i));
			portCaption(x, i == 0 ? "HEAD" : i == 1 ? "FPS" : "CLK", false, i == 0 ? "PLAY" : i == 1 ? "CV" : nullptr);
		}
		const char* labels[] = {"L", "R", "POLY"};
		for (int i = 0; i < 3; ++i) {
			const float x = 123 + 30 * i;
			addOutput(createOutputCentered<CvPort>(Vec(x, portY), media, Media::LEFT + i));
			portCaption(x, labels[i], true);
		}
		addOutput(createOutputCentered<VideoPort>(Vec(213, portY), media, Media::VIDEO));
		portCaption(213, "OUT", true);
	}

	void restart(Media& media) {
		resetPlayhead = media.playhead.load(std::memory_order_relaxed);
		lastScrubFrame = -1.;
		clockOrigin = std::max(0., lastClock);
		clockPhase = 0.f;
		media.player.setPlayhead(-1.f, false, media.trim(0), media.trim(1));
		media.seekAudio(0.);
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
		button->symbol("folder_open");
		addChild(button);
	}

	void step() override {
		if (module) {
			auto* media = static_cast<Media*>(module);
			if (media->eventOverflow.exchange(false))
				WARN("Media transport event queue overflow");
			for (size_t count = media->events.size(); count; --count) {
				switch (media->events.shift()) {
					case Media::PLAY_CV: media->togglePlayback(); break;
					case Media::LOOP_CV: media->player.toggleLooping(); break;
					case Media::RESTART_CV: restart(*media); break;
				}
			}
			const float position = media->playhead.load(std::memory_order_relaxed);
			const bool manual = position >= 0.f && position != resetPlayhead;
			if (position != resetPlayhead)
				resetPlayhead = -1.f;
			const double localClock = media->clock.position.load(std::memory_order_relaxed);
			const bool local = localClock >= 0.;
			const auto frame = projectFrameAt(APP->window->getFrameTime());
			const double clock = local ? localClock : frame.format.clock;
			const double now = APP->window->getFrameTime();
			this->renderer.meter.sample(now,*media->player.upload);
			const double elapsed = now - projectTime;
			projectTime = now;
			const double pulseRate = !local && lastClock >= 0. && elapsed > 0. && clock >= lastClock
				? (clock - lastClock) / elapsed : 0.;
			if (clock < lastClock || local != usesLocalClock)
				clockOrigin = 0.;
			lastClock = clock;
			usesLocalClock = local;
			const bool useClock = !manual && clock >= 0.;
			const bool submit = manual != manualScrub || useClock != clocked || lastScrubFrame != frame.time;
			manualScrub = manual;
			clocked = useClock;
			state = media->player.snapshot();
			if (clocked) {
				const int length = clamp(static_cast<int>(media->getParam(Media::CLOCK_LENGTH).getValue()),
					0, static_cast<int>(Media::clockLengths.size()) - 1);
				media->projectSpeed = pulseRate / Media::clockLengths[length];
				if (state.playing)
					clockPhase = clipPhase(clock - clockOrigin, Media::clockLengths[length], state.pingPong && state.looping);
			}
			const bool want = media->needsAudio && state.video && state.ffmpeg && state.seconds > 0.;
			if (audioSource && (!media->needsAudio || audioSource != state.timeline || !audioSource->valid)) {
				media->duration = 0.;
				media->audio.stop();
				media->audioEnded = false;
				audioSource.reset();
			}
			if (want && !audioSource && state.frame && state.timeline->valid) {
				audioSource = state.timeline;
				const double start = media->trim(0), span = media->trim(1) - start;
				const double position = state.playhead >= 0. ? state.playhead : state.timestamp / state.seconds;
				media->seekAudio(span ? std::clamp((position - start) / span, 0., 1.) : 0.);
				media->nativeRate = state.frameRate > 0. ? state.frameRate : 30.;
				media->audio.start(state.path);
				media->duration = state.seconds;
			}
			media->useHead = manual;
			media->origin = clockOrigin;
			media->projectPhase = clocked && !local ? clockPhase : -1.;
			media->audioPlay = state.playing && !state.ended && !state.loading;
			media->audioLoop = state.looping;
			media->audioPingPong = state.pingPong;
			const auto audioStatus = media->audio.status.load();
			const bool driven = audioSource && (audioStatus == ClipAudio::Status::Ready || audioStatus == ClipAudio::Status::Loading);
			if (driven && media->audioEnded) state.ended = true;
			if (submit || driven != followingAudio) {
				followingAudio = driven;
				lastScrubFrame = frame.time;
				const bool blend = media->getParam(Media::INTERPOLATION).getValue() >= .5f;
				const double audioPosition = media->audioPhase.load();
				const float freePhase = driven ? float(audioPosition >= 0. ? audioPosition : media->initialPhase.load()) : -1.f;
				const float head = manual ? position : clocked ? float(clipHead(clockPhase)) : freePhase;
				media->player.setPlayhead(head, blend, media->trim(0), media->trim(1), !manual && (clocked || driven));
			}
			media->player.setFps(media->fps.load(std::memory_order_relaxed));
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
		const auto line = [&args](float y, const std::string& value) {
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
				line(125, string::f("In  %d × %d", state.frame->sourceSize().width, state.frame->sourceSize().height) + fps);
				line(141, string::f("Out %d × %d  ·  ", format.size.width, format.size.height)
					+ mediaFits[static_cast<int>(sizing)]);
			}
			else {
				line(132, sizeLabel(state.frame->sourceSize()) + fps);
			}
		}
		std::string status = state.loading ? "Loading…" : this->renderer.uploadError ? this->renderer.uploadError
			: state.ended ? "End of clip" : state.frame ? (state.video ? "Video" : "Still image") : "Choose a file";
		if (state.video && !state.seekable && (start != 0.f || end != 1.f)) {
			status = "Trim needs clip duration";
		} else if (state.playhead >= 0. && !state.ended) {
			status = string::f(clocked ? "CLOCK  ·  %.1f%%" : "Playhead  %.1f%%", state.playhead * 100.);
		} else if (state.video && state.forcedFps >= 0.f && !state.loading && !this->renderer.uploadError && !state.ended) {
			status = state.forcedFps == 0.f ? "FPS CV  ·  Hold" : string::f("FPS CV  ·  %.1f fps", state.forcedFps);
		} else if (state.video && state.frame && !state.loading && !this->renderer.uploadError) {
			const auto& frame = *state.frame;
			if (frame.format == MediaPixels::BGRA8)
				status += " · 8-bit Windows decode";
			else if (frame.sourceBits)
				status += string::f(" · %d-bit source", frame.sourceBits);
			else
				status += " · 16-bit decoder";
		}
		if (media && media->needsAudio && state.video && !state.loading) {
			if (!state.ffmpeg) status = "Audio needs FFmpeg + ffprobe";
			else if (!state.seekable) status = "Audio needs clip duration";
			else if (media->audioEnded) status = "End of clip";
			else switch (media->audio.status.load()) {
				case ClipAudio::Status::Loading: status = "Loading audio…"; break;
				case ClipAudio::Status::Silent: status = "No audio track"; break;
				case ClipAudio::Status::Unsupported: status = "Audio needs 1–8 channels"; break;
				case ClipAudio::Status::Failed: status = "Audio decode failed"; break;
				case ClipAudio::Status::Ready: status += string::f(" · %d ch", media->audio.count()); break;
				default: break;
			}
		}
		line(project ? 157.f : 152.f, state.error.empty() ? status : state.error);
		nvgRestore(args.vg);
	}

	void appendContextMenu(ui::Menu* menu) override {
		VideoNode::appendContextMenu(menu);
		auto* media = static_cast<Media*>(module);
		if (!media)
			return;
		const int64_t id = media->id;
		menu->addChild(createIndexSubmenuItem("Media sizing", Media::sizingOptions,
			[id] { auto* m = sc::findModule<Media>(id); return m ? m->sizingChoice() : size_t(0); },
			[id](size_t option) {
				if (auto* m = sc::findModule<Media>(id))
					m->getParamQuantity(Media::SIZING)->setValue(option);
			}));
		menu->addChild(createCheckMenuItem("Native BT.709 4:2:0 (reload clip)", "",
			[id] { auto* m = sc::findModule<Media>(id); return m && m->player.native420; },
			[id] { if (auto* m = sc::findModule<Media>(id)) m->player.toggleNative420(); }));
#ifdef _WIN32
		menu->addChild(createCheckMenuItem("D3D11VA for 10-bit HEVC (experimental)", "",
			[id] { auto* m = sc::findModule<Media>(id); return m && m->player.upload->hardware.load(); },
			[id] {
				if (auto* m = sc::findModule<Media>(id)) {
					auto& p = m->player;
					p.configureDecoder(p.native420, !p.upload->hardware, p.upload->threads);
				}
			}));
#endif
		menu->addChild(createIndexSubmenuItem("Software decoder threads (reload clip)", {"Auto","4","6"},
			[id]() -> size_t {
				auto* m = sc::findModule<Media>(id);
				int t = m ? m->player.upload->threads.load() : 0;
				return t == 4 ? 1 : t == 6 ? 2 : 0;
			},
			[id](size_t option) {
				if (auto* m = sc::findModule<Media>(id)) {
					auto& p = m->player;
					p.configureDecoder(p.native420, p.upload->hardware, option == 1 ? 4 : option == 2 ? 6 : 0);
				}
			}));
		menu->addChild(createCheckMenuItem("Ping-pong loop", "",
			[id] { auto* m = sc::findModule<Media>(id); return m && m->player.snapshot().pingPong; },
			[id] { if (auto* m = sc::findModule<Media>(id)) m->player.togglePingPong(); }));
		menu->addChild(createIndexSubmenuItem("Pulses per clip", Media::clockLabels,
			[id] { auto* m = sc::findModule<Media>(id); return m ? static_cast<size_t>(m->getParam(Media::CLOCK_LENGTH).getValue()) : size_t(0); },
			[id](size_t option) {
				if (auto* m = sc::findModule<Media>(id))
					m->getParamQuantity(Media::CLOCK_LENGTH)->setValue(option);
			}));
		menu->addChild(createIndexSubmenuItem("Playhead and clock interpolation", Media::interpolationOptions,
			[id] { auto* m = sc::findModule<Media>(id); return m ? static_cast<size_t>(m->getParam(Media::INTERPOLATION).getValue()) : size_t(0); },
			[id](size_t option) {
				if (auto* m = sc::findModule<Media>(id))
					m->getParamQuantity(Media::INTERPOLATION)->setValue(option);
			}));
		menu->addChild(createMenuItem("Clear media", "", [id] {
			if (auto* m = sc::findModule<Media>(id))
				m->player.load("");
		}, state.path.empty()));
	}
};

} // namespace video
