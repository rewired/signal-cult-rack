#pragma once

#include "recording.hpp"
#include <filesystem>
#include <fstream>
#include <ctime>
#include <patch.hpp>
#include <set>

namespace video {

struct Recorder : StyledModule {
	enum { IMAGE, RECORD_CV, LEFT, RIGHT, INPUTS };
	enum { DEPTH, RATE, RATE_SOURCE, FORMAT, BUFFER, PARAMS };
	static constexpr std::array rates{24, 25, 30, 50, 60};
	inline static const std::vector<std::string> rateLabels{"24 fps", "25 fps", "30 fps", "50 fps", "60 fps"};
	inline static const std::vector<std::string> formats{"MKV · FFV1", "MP4 · HEVC (CPU)", "MOV · ProRes 422 HQ",
		"MOV · ProRes 4444 + Alpha", "MKV · FFV1 + Alpha", "MP4 · HEVC (NVENC)", "WebM · VP9", "WebM · VP9 + Alpha"};
	inline static constexpr std::array extensions{".mkv", ".mp4", ".mov", ".mov", ".mkv", ".mp4", ".webm", ".webm"};
	Recording recording;
	std::string nextPath;
	dsp::SchmittTrigger trigger;
	std::atomic<bool> toggle{false};

	Recorder() {
		config(PARAMS, INPUTS, 0, 0);
		configSwitch(DEPTH, 0, 1, 1, "Recording precision", {"10 bit", "12 bit"});
		configSwitch(RATE, 0, rates.size() - 1, 2, "Own recording frame rate", rateLabels);
		configSwitch(RATE_SOURCE, 0, 1, 0, "Recording frame rate source", {"Own FPS", "Format Master"});
		configSwitch(FORMAT, 0, formats.size() - 1, 0, "Recording format", formats);
		configSwitch(BUFFER, 0, 1, 0, "SSD buffer", {"Off", "On"})->randomizeEnabled = false;
		configInput(LEFT, "Audio left / mono");
		configInput(RIGHT, "Audio right");
		configInput(IMAGE, "Video");
		configInput(RECORD_CV, "Start or stop recording trigger");
	}

	int formatIndex() { return clamp(int(std::round(getParam(FORMAT).getValue())), 0, int(formats.size()) - 1); }
	RecordingCodec codec() { return static_cast<RecordingCodec>(formatIndex()); }
	bool fixedDepth() { return codec()==RecordingCodec::Vp9Alpha || isProRes(codec()) || codec() == RecordingCodec::HevcNvenc; }
	int bits() { return fixedDepth() || getParam(DEPTH).getValue() < .5f ? 10 : 12; }
	std::string extension() { return extensions[formatIndex()]; }
	int rateIndex() { return clamp(static_cast<int>(getParam(RATE).getValue()), 0, static_cast<int>(rates.size()) - 1); }
	bool followsMaster() { return getParam(RATE_SOURCE).getValue() >= .5f; }

	FrameRate recordingRate(const ProjectFormat& format) {
		return followsMaster() && format.master >= 0 ? format.rate : FrameRate{rates[rateIndex()]};
	}

	void process(const ProcessArgs&) override {
		const float left = clamp(getInput(LEFT).getVoltage() / 5.f, -1.f, 1.f);
		const float right = clamp(getInput(RIGHT).getNormalVoltage(left * 5.f) / 5.f, -1.f, 1.f);
		recording.pushAudio(left, right);
		if (trigger.process(getInput(RECORD_CV).getVoltage(), .1f, 1.f))
			toggle.store(true, std::memory_order_relaxed);
	}
};

struct RecordingFolderButton : Choice {
	RecordingFolderButton() {
		menuIndicator = false;
		label = [] { return ""; };
	}

	void draw(const DrawArgs& args) override {
		Choice::draw(args);
		auto* vg = args.vg;
		nvgBeginPath(vg);
		nvgMoveTo(vg, 5.f, 17.5f);
		nvgLineTo(vg, 5.f, 6.5f);
		nvgLineTo(vg, 10.f, 6.5f);
		nvgLineTo(vg, 12.f, 8.5f);
		nvgLineTo(vg, 19.f, 8.5f);
		nvgLineTo(vg, 19.f, 17.5f);
		nvgClosePath(vg);
		nvgStrokeColor(vg, brandRed(true));
		nvgStrokeWidth(vg, 1.4f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgRect(vg, 5.f, 11.f, 14.f, 6.5f);
		nvgFillColor(vg, brandRed(true));
		nvgFill(vg);
	}
};

struct RecorderPanel : Panel {
	Recorder* recorder;
	VideoProgram program;
	RenderTarget planes;
	Recording::State status;
	CaptureClock captureClock;
	CaptureClock::Clock::time_point wallOrigin;
	double origin = 0.;
	int64_t sampleOrigin = 0;
	double sampleRate = 0.;
	bool engineRunning = false;
	uint64_t nextSlot = 0;
	std::string prompt;

	struct Paths {
		std::string output, buffer;
		static std::filesystem::path file() {
			return std::filesystem::u8path(asset::user("SignalCult-recorder-paths.txt"));
		}
		Paths() {
			std::ifstream stream(file());
			std::getline(stream, output);
			std::getline(stream, buffer);
		}
		bool save() const {
			std::ofstream stream(file());
			stream << output << '\n' << buffer << '\n';
			stream.close();
			return bool(stream);
		}
	};

	static Paths& paths() {
		static Paths value;
		return value;
	}

	bool buffered() const {
		return recorder && recorder->getParam(Recorder::BUFFER).getValue() >= .5f;
	}

	void bufferOptions(ui::Menu* menu) {
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Recording folder…", "", [this] { chooseFolder(); }));
		menu->addChild(createMenuLabel("RECORDING BUFFER"));
		menu->addChild(createCheckMenuItem("SSD buffer", "Encode after stop", [this] { return buffered(); }, [this] {
			recorder->getParamQuantity(Recorder::BUFFER)->setValue(buffered() ? 0.f : 1.f);
		}));
		menu->addChild(createMenuItem("Choose temp folder…", "", [this] {
			const auto start = paths().buffer.empty() ? recordingDirectory() : paths().buffer;
			char* directory = osdialog_file(OSDIALOG_OPEN_DIR, start.c_str(), nullptr, nullptr);
			if (!directory)
				return;
			paths().buffer = directory;
			std::free(directory);
			prompt = paths().save() ? "" : "Could not save folder";
		}));
		menu->addChild(createCheckMenuItem("Use recording folder", "", [] { return paths().buffer.empty(); }, [this] {
			paths().buffer.clear();
			prompt = paths().save() ? "" : "Could not save folder";
		}));
		menu->addChild(createMenuLabel(paths().buffer.empty() ? recordingDirectory() : paths().buffer));
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		if (recorder && !active() && status.phase != Recording::Phase::Saving)
			bufferOptions(menu);
	}

	explicit RecorderPanel(Recorder* module) : Panel(module, 16, "Recorder"), recorder(module) {
		addChoice({inset, bodyTop}, {216, choiceHeight}, [this] {
			return Recorder::formats[recorder ? recorder->formatIndex() : 0] + (buffered() ? " · SSD" : "");
		}, [this] { chooseFormat(Recorder::FORMAT, Recorder::formats); });
		addChoice({inset, 91}, {102, choiceHeight}, [this] { return string::f("%d bit", recorder ? (recorder->codec()==RecordingCodec::Vp9Alpha?8:recorder->bits()) : 12); },
			[this] { if (recorder && !recorder->fixedDepth()) chooseFormat(Recorder::DEPTH, {"10 bit", "12 bit"}); });
		addChoice({126, 91}, {102, choiceHeight}, [this] { return rateLabel(); }, [this] { chooseRate(); });
		addChoice({inset, 122}, {184, choiceHeight}, [this] {
			return recorder && !recorder->nextPath.empty() ? system::getFilename(recorder->nextPath) : "Recording folder…";
		}, [this] { chooseFolder(); });
		auto* folder = new RecordingFolderButton;
		folder->box = math::Rect(Vec(204, 122), Vec(24, choiceHeight));
		folder->open = [this] {
			if (recorder)
				system::openDirectory(recordingDirectory());
		};
		addChild(folder);
		addChild(new Section({Vec(inset, 154), Vec(216, 64)}, Section::Glass));
		constexpr float transportTop = rowTop(6) + 10.f;
		controlBank(inset, 216.f, 1, nullptr, transportTop);
		const float y = rowY(6) + 10.f;
		addInput(createInputCentered<CvPort>(Vec(portOffset, y), recorder, Recorder::RECORD_CV));
		auto* record = createWidget<RoundAction>(Vec(50, y - 12.f));
		record->lit = [this] { return active(); };
		record->fire = [this] { toggleRecord(); };
		addChild(record);
		addChild(new Caption(Vec(80, y), "RECORD / STOP", NVG_ALIGN_LEFT));
		addChild(new Caption(Vec(portOffset, ioTop - 8.f), "VIDEO"));
		addChild(new Caption(Vec(170.f, ioTop - 8.f), "AUDIO"));
		inputSection(1);
		videoIn(Recorder::IMAGE);
		addChild(new Section({Vec(112, ioTop), Vec(116, ioHeight)}, Section::InputArea));
		for (int channel = 0; channel < 2; ++channel) {
			const float x = 141.f + channel * 58.f;
			addInput(createInputCentered<CvPort>(Vec(x, portY), recorder, Recorder::LEFT + channel));
			portCaption(x, channel ? "R" : "L / MONO", false);
		}
	}

	bool active() const {
		return status.phase == Recording::Phase::Armed || status.phase == Recording::Phase::Recording;
	}

	static std::string fpsNumber(FrameRate rate) {
		if (rate.denominator == 1)
			return std::to_string(rate.numerator);
		std::string text = string::f("%.3f", rate.fps());
		while (!text.empty() && text.back() == '0')
			text.pop_back();
		if (!text.empty() && text.back() == '.')
			text.pop_back();
		return text;
	}

	std::string rateLabel() const {
		if (!recorder)
			return "Own 30 fps";
		if (active() || status.phase == Recording::Phase::Saving)
			return fpsNumber(status.format.rate) + " fps";
		const auto format = currentProjectFormat();
		const auto fps = fpsNumber(recorder->recordingRate(format));
		if (!recorder->followsMaster())
			return "Own " + fps + " fps";
		return (format.master >= 0 ? "Master " : "Fallback ") + fps;
	}

	void addChoice(Vec position, Vec size, std::function<std::string()> label, std::function<void()> action) {
		auto* choice = new Choice;
		choice->box = math::Rect(position, size);
		choice->label = std::move(label);
		choice->open = std::move(action);
		addChild(choice);
	}

	void chooseFormat(int param, std::vector<std::string> labels) {
		if (!recorder || active() || status.phase == Recording::Phase::Saving)
			return;
		auto* menu = createMenu();
		for (int index = 0; index < static_cast<int>(labels.size()); ++index) {
			menu->addChild(createCheckMenuItem(labels[index], "",
				[this, param, index] { return recorder->getParam(param).getValue() == index; },
				[this, param, index] { recorder->getParamQuantity(param)->setValue(index); }));
		}
		if (param == Recorder::FORMAT)
			bufferOptions(menu);
	}

	void chooseRate() {
		if (!recorder || active() || status.phase == Recording::Phase::Saving)
			return;
		auto* menu = createMenu();
		const auto format = currentProjectFormat();
		menu->addChild(createCheckMenuItem("Follow Format Master",
			format.master >= 0 ? fpsNumber(format.rate) + " fps" : "No active master",
			[this] { return recorder->followsMaster(); },
			[this] { recorder->getParamQuantity(Recorder::RATE_SOURCE)->setValue(1.f); }));
		menu->addChild(createMenuLabel("OWN RECORDING FPS"));
		for (int index = 0; index < static_cast<int>(Recorder::rateLabels.size()); ++index) {
			menu->addChild(createCheckMenuItem(Recorder::rateLabels[index], "",
				[this, index] { return !recorder->followsMaster() && recorder->rateIndex() == index; },
				[this, index] {
					recorder->getParamQuantity(Recorder::RATE)->setValue(index);
					recorder->getParamQuantity(Recorder::RATE_SOURCE)->setValue(0.f);
				}));
		}
	}

	std::string recordingDirectory() const {
		if (!recorder->nextPath.empty())
			return system::getDirectory(recorder->nextPath);
		return !paths().output.empty() && system::isDirectory(paths().output) ? paths().output : asset::user();
	}

	void chooseFolder() {
		if (!recorder || active() || status.phase == Recording::Phase::Saving)
			return;
		char* directory = osdialog_file(OSDIALOG_OPEN_DIR, recordingDirectory().c_str(), nullptr, nullptr);
		if (!directory)
			return;
		paths().output = directory;
		std::free(directory);
		recorder->nextPath.clear();
		prompt = paths().save() ? "" : "Could not save folder";
	}
	std::string takePath(const std::string& directory) const {
		std::string stem = system::getStem(APP->patch->path);
		if (stem.empty())
			stem = "Untitled";
		const auto now = std::time(nullptr);
		std::tm local{};
		if (localtime_s(&local, &now))
			return {};
		char stamp[32]{};
		std::strftime(stamp, sizeof(stamp), "-%Y-%m-%d_%H-%M-%S", &local);
		const auto base = system::join(directory, stem + stamp);
		// Other recorders in the same patch can arm before any output exists.
		std::set<std::string> reserved;
		for (auto* panel : APP->scene->rack->getModules())
			if (auto* other = dynamic_cast<Recorder*>(panel->module))
				reserved.insert(other->nextPath);
		for (int i = 0; i < 1000; ++i) {
			auto candidate = base + (i ? "-" + std::to_string(i + 1) : "") + recorder->extension();
			if (!reserved.count(candidate) && !system::exists(candidate))
				return candidate;
		}
		return {};
	}
	void toggleRecord() {
		if (!recorder)
			return;
		status = recorder->recording.snapshot();
		if (active()) {
			if (status.phase == Recording::Phase::Recording)
				capture(true);
			recorder->recording.stop();
			captureClock.enable(false);
			return;
		}
		if (status.phase == Recording::Phase::Saving)
			return;
		const auto output = paths().output.empty() ? asset::user() : paths().output;
		if (!system::isDirectory(output)) {
			prompt = "Check recording folder";
			return;
		}
		recorder->nextPath = takePath(output);
		if (recorder->nextPath.empty()) {
			prompt = "Cannot name recording";
			return;
		}
		prompt.clear();
		const auto directory = paths().buffer.empty() ? output : paths().buffer;
		recorder->recording.arm(recorder->nextPath, recorder->bits(), recorder->recordingRate(currentProjectFormat()),
			recorder->codec(), buffered() ? directory : "");
		status = recorder->recording.snapshot();
		nextSlot = 0;
	}

	void capture(bool stopping = false) {
		using Clock = CaptureClock::Clock;
		const double now = APP->window->getFrameTime();
		if (!std::isfinite(now) || !glfwGetCurrentContext())
			return;
		const bool starting = status.phase == Recording::Phase::Armed;
		ScopedGlState gl;
		if (starting && !program.initialize()) {
			recorder->recording.stop("Video shader could not start");
			return;
		}
		const int64_t head = APP->engine->getFrame();
		const double rate = APP->engine->getSampleRate();
		if (starting) {
			// A monitor may already have rendered this UI timestamp without media history.
			origin = std::nextafter(now, now + 1.);
			sampleOrigin = head;
			sampleRate = rate;
			engineRunning = false;
			wallOrigin = Clock::now();
		}
		if (head < sampleOrigin || rate != sampleRate) {
			recorder->recording.stop("Audio clock changed");
			return;
		}
		if (head > sampleOrigin && sampleRate > 0.)
			engineRunning = true;
		// Use the sample clock for A/V sync. A headless host with no audio
		// engine can still record wall-clock sources such as movies.
		const double elapsed = engineRunning ? (head - sampleOrigin) / sampleRate
			: std::chrono::duration<double>(Clock::now() - wallOrigin).count();
		const double fps = status.format.rate.fps();
		const auto end = static_cast<uint64_t>(std::max(0., stopping
			? std::ceil(elapsed * fps - 1e-8) : std::floor(elapsed * fps + 1e-8) + 1.));
		if (nextSlot >= end)
			return;

		captureClock.enable(true);
		// Bound catch-up after a stall. Missing slots are counted by Recording.
		const uint64_t limit = std::min<uint64_t>(24, std::max<uint64_t>(1,
			uint64_t(fps * (TimedValue<float>::capacity - 2) * CaptureClock::stride / std::max(1., sampleRate))));
		if (end - nextSlot > limit)
			nextSlot = end - limit;
		RenderContext context{program, now};
		for (; nextSlot < end; ++nextSlot) {
			const double offset = nextSlot / fps;
			const auto instant = wallOrigin + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(offset));
			CaptureClock::Scope sample(sampleOrigin + int64_t(std::llround(offset * sampleRate)), instant);
			context.time = origin + offset;
			const Frame frame = readVideo(getInput(Recorder::IMAGE), context);
			if (!frame.texture.id) {
				if (status.phase == Recording::Phase::Recording)
					recorder->recording.stop("Input lost. Recording saved.");
				return;
			}
			const auto size = frame.texture.size;
			if (status.phase == Recording::Phase::Armed) {
				const bool audio = recorder->getInput(Recorder::LEFT).isConnected() || recorder->getInput(Recorder::RIGHT).isConnected();
				const bool packed = status.format.codec == RecordingCodec::HevcNvenc && size.width % 4 == 0
					&& planes.resize({size.width / 4, size.height * 3}, GL_RGBA16);
				if (!packed)
					planes.release();
				recorder->recording.begin(size, audio ? int(sampleRate) : 0, packed);
				status = recorder->recording.snapshot();
			}
			if (status.phase != Recording::Phase::Recording)
				return;
			if (size != status.format.size) {
				recorder->recording.stop("Size changed. Recording saved.");
				return;
			}
			if (!recorder->recording.wantsFrame(nextSlot))
				continue;
			const bool packed = status.format.gpuPlanes;
			auto pixels = recorder->recording.acquirePixels(size_t(size.width) * size.height * (packed ? 3 : 4));
			if (packed) {
				glBindFramebuffer(GL_FRAMEBUFFER, planes.fbo);
				glViewport(0, 0, planes.texture.size.width, planes.texture.size.height);
				glDisable(GL_DITHER);
				program.draw(Pass::NvencPlanes, size, frame.texture);
				glReadPixels(0, 0, planes.texture.size.width, planes.texture.size.height,
					GL_RGBA, GL_UNSIGNED_SHORT, pixels.data());
			} else {
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D, frame.texture.id);
				glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_SHORT, pixels.data());
			}
			recorder->recording.submit(nextSlot, std::move(pixels));
		}
	}

	void step() override {
		if (recorder) {
			status = recorder->recording.snapshot();
			if (recorder->toggle.exchange(false, std::memory_order_relaxed)) {
				toggleRecord();
				status = recorder->recording.snapshot();
			}
			if (active())
				capture();
			else
				captureClock.enable(false);
		}
		Panel::step();
	}

	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		const auto line = [this, &args](float y, const std::string& value) {
			drawText(args.vg, Vec(20, y), value, 11, NVG_ALIGN_LEFT, brandRed(true), "ShareTechMono-Regular.ttf");
		};
		const char* states[] = {"Ready", "Waiting for video", "Recording", "Saving…", "Saved", "Recording error"};
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 20, 154, 200, 64);
		line(165, std::string(states[static_cast<int>(status.phase)]) + (recordsAlpha(status.format.codec) ? " · Alpha" : "")
			+ (status.format.sampleRate ? " · Stereo" : ""));
		if (status.format.size.width)
			line(184, string::f("%d×%d · %d bit · ", status.format.size.width, status.format.size.height,
				status.format.codec==RecordingCodec::Vp9Alpha?8:status.format.bits) + fpsNumber(status.format.rate) + " fps");
		if (!prompt.empty() || !status.message.empty())
			line(203, !prompt.empty() ? prompt : status.message);
		else if (status.frames)
			line(203, std::to_string(status.frames) + " frames · " + std::to_string(status.repeated) + " repeated");
		nvgRestore(args.vg);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		if (recorder)
			recorder->recording.stop();
		captureClock.enable(false);
		planes.release();
		program.release();
		Panel::onContextDestroy(event);
	}
};

} // namespace video
