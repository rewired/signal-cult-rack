#pragma once
#include "luma_codec.hpp"

namespace video {

struct ScanLine {
	unsigned generation = 0;
	static constexpr int length = 1024;
	std::array<float, length> pixels{};
	float mean = 0.f;
	bool valid = false;

	float sample(float position, bool wrap) const {
		const float scaled = position * (wrap ? length : length - 1);
		const int first = std::min(static_cast<int>(scaled), length - 1);
		const int next = wrap ? (first + 1) % length : std::min(first + 1, length - 1);
		return crossfade(pixels[first], pixels[next], scaled - first);
	}

	float audio(float phase) const {
		return valid ? clamp((sample(phase, true) - mean) * 10.f, -5.f, 5.f) : 0.f;
	}
};

struct LumaProbe : CvModule<3> {
	enum { ROW, POSITION, PITCH, MODE, RASTER_SIZE, PARAMS };
	enum { IMAGE, ROW_CV, POSITION_CV, PITCH_CV, SYNC_IN, INPUTS };
	enum { CV, AUDIO, SYNC, OUTPUTS };

	LatestFrame<ScanLine> frames;
	std::unique_ptr<LatestFrame<luma::Picture>> pictures = std::make_unique<LatestFrame<luma::Picture>>();
	const luma::Picture* activePicture = nullptr;
	int mode() { return clamp(int(std::round(getParam(MODE).getValue())),0,4); }
	static const std::vector<std::string>& modes() {
		static const std::vector<std::string> names{"Scan row","Raster","Mono 48","RAW 16","Distributed"};
		return names;
	}
	LatestFrame<RasterFrame> rasterFrames;
	std::atomic<unsigned> generation{0};
	unsigned seen = 0;
	int modeKey = -2;

	void invalidate() { generation.fetch_add(1, std::memory_order_release); }
	void onPortChange(const PortChangeEvent& e) override {
		StyledModule::onPortChange(e);
		if (e.type == engine::Port::INPUT && e.portId == IMAGE)
			invalidate();
	}
	void onBypass(const BypassEvent& e) override {
		StyledModule::onBypass(e);
		invalidate();
	}
	void onReset(const ResetEvent& e) override {
		CvModule<3>::onReset(e);
		invalidate();
	}
	dsp::ClockDivider poll;
	ScanLine previous;
	ScanLine current;
	float fade = 1.f;
	float phase = 0.f;
	float position = .5f;
	float pitch = 55.f;
	RasterFrame raster;
	dsp::SchmittTrigger syncTrigger;
	int nextPixel = -1;
	int syncSamples = 0;
	int activeRaster = -1;
	bool followsSync = false;

	LumaProbe() {
		config(PARAMS, INPUTS, OUTPUTS, 0);
		configParam(ROW, 0.f, 1.f, .5f, "Scan row", "%", 0.f, 100.f);
		configParam(POSITION, 0.f, 1.f, .5f, "CV probe position", "%", 0.f, 100.f);
		configParam(PITCH, -4.f, 6.f, 0.f, "Audio frequency", " Hz", 2.f, 55.f);
		configSwitch(MODE, 0.f, 4.f, 0.f, "Mode", modes());
		configParam(RASTER_SIZE, 0.f, rasterSizes.size() - 1, defaultRaster, "Raster size")->snapEnabled = true;
		configInput(IMAGE, "Video");
		configInput(ROW_CV, "Scan row CV");
		configInput(POSITION_CV, "CV probe position CV");
		configInput(PITCH_CV, "Audio pitch (V/oct)");
		configInput(SYNC_IN, "Raster sync from another scanner");
		configOutput(CV, "Luminance or raster (0–10 V)");
		configOutput(AUDIO, "Row wavetable or raster (±5 V)");
		configOutput(SYNC, "Raster frame sync");
		poll.setDivision(16);
	}

	bool rasterMode() { return getParam(MODE).getValue() >= .5f; }

	void scanRaster(const ProcessArgs& args) {
		const int format = rasterIndex(*this, RASTER_SIZE);
		const Size size = rasterSizes[format].size;
		const bool external = getInput(SYNC_IN).isConnected();
		if (activeRaster != format || followsSync != external) {
			activeRaster = format;
			followsSync = external;
			nextPixel = -1;
			syncSamples = 0;
			syncTrigger.reset();
		}
		const bool pulse = external && syncTrigger.process(getInput(SYNC_IN).getVoltage(), .1f, 1.f);
		const int count = rasterSamples(size);
		if (pulse || (!external && (nextPixel < 0 || nextPixel >= count))) {
			if (auto* next = rasterFrames.consume())
				if (next->generation == seen && next->size == size)
					raster = *next;
			nextPixel = 0;
			syncSamples = clamp(static_cast<int>(args.sampleRate * .001f), 1, count - 1);
		}
		const bool scanning = nextPixel >= 0 && nextPixel < count;
		const bool visible = scanning && raster.valid && raster.size == size;
		const float raw = visible ? raster.pixels[textureIndex(size, nextPixel)] : 0.f;
		const float sample = std::isfinite(raw) ? clamp(raw, 0.f, 1.f) : 0.f;
		getOutput(CV).setVoltage(10.f * sample);
		getOutput(AUDIO).setVoltage(visible && std::isfinite(raw) ? 10.f * sample - 5.f : 0.f);
		getOutput(SYNC).setVoltage(syncSamples > 0 ? 10.f : 0.f);
		if (syncSamples > 0)
			--syncSamples;
		if (scanning)
			++nextPixel;
	}

	void analogOut(const ProcessArgs& args, int selected) {
		const int i = luma::phaseIndex(args.frame);
		if (i == 0) {
			if (auto* p = pictures->consume())
				activePicture = p->generation == seen && p->mode == selected ? p : nullptr;
			syncSamples = std::clamp(int(args.sampleRate * .001f),1,luma::count-1);
		}
		auto& port = getOutput(AUDIO);
		int channels = selected == luma::Mono ? 1 : 16;
		port.setChannels(channels);
		float mean = 0.f;
		for (int c=0;c<channels;++c) {
			float v = activePicture ? activePicture->blocks[i][c] : 0.f;
			port.setVoltage(v,c);
			if (selected == luma::Raw) mean += v/16.f;
			else if (!c) mean = v;
		}
		getOutput(CV).setVoltage(activePicture ? mean+5.f : 0.f);
		getOutput(SYNC).setVoltage(syncSamples>0 ? 10.f : 0.f);
		if (syncSamples>0) --syncSamples;
	}

	void processVideo(const ProcessArgs& args) override {
		int selected = mode();
		const int key = selected >= luma::Mono ? 100+selected : rasterMode() ? rasterIndex(*this, RASTER_SIZE) : -1;
		if (key != modeKey && modeKey != -2)
			invalidate();
		modeKey = key;
		const auto revision = generation.load(std::memory_order_acquire);
		if (revision != seen) {
			seen = revision;
			previous = current = {};
			raster.valid = false;
			activePicture = nullptr;
			syncSamples = 0;
			activeRaster = -1;
		}
		if (selected >= luma::Mono) return analogOut(args,selected);
		getOutput(AUDIO).setChannels(1);
		if (key >= 0) {
			scanRaster(args);
			return;
		}
		activeRaster = -1;
		getOutput(SYNC).setVoltage(0.f);
		if (poll.process()) {
			cv[ROW].update(getParam(ROW).getValue(), getInput(ROW_CV), .1f, 0.f, 1.f);
			position = cv[POSITION].update(getParam(POSITION).getValue(), getInput(POSITION_CV), .1f, 0.f, 1.f);
			const float octaves = cv[PITCH].update(getParam(PITCH).getValue(), getInput(PITCH_CV), 1.f, -4.f, 6.f);
			pitch = std::min(55.f * std::exp2(octaves), .45f * args.sampleRate);
			if (auto* next = frames.consume(); next && next->generation == seen) {
				previous = current;
				current = *next;
				fade = 0.f;
			}
		}
		fade = std::min(1.f, fade + args.sampleTime * 200.f);
		phase += pitch * args.sampleTime;
		phase -= std::floor(phase);
		getOutput(CV).setVoltage(10.f * crossfade(previous.sample(position, false), current.sample(position, false), fade));
		getOutput(AUDIO).setVoltage(crossfade(previous.audio(phase), current.audio(phase), fade));
	}
};

struct LumaProbeSink {
	explicit LumaProbeSink(LumaProbe* m) : converter(m) {}
	LumaProbe* converter;
	VideoProgram program;
	RenderTarget scanTarget;
	LiveRead readback;
	bool async=false, priorRaster=false;
	int priorMode=-1;
	std::array<float,luma::count*16> readPixels{};

	double lastRead = 0.;
	bool hadSignal = false;
	const char* status = "Connect a video source";

	unsigned generation = 0;
	void disconnect() {
		readback.release();
		if (converter && hadSignal)
			converter->invalidate();
		hadSignal = false;
	}

	void readSignal(double time, bool raster) {
		ScopedGlState state;
		const auto revision = converter->generation.load(std::memory_order_acquire);
		int selected = converter->mode();
		if (priorMode != selected || priorRaster != raster || generation != revision) {
			priorMode=selected;
			priorRaster = raster;
			generation = revision;
			readback.release();
		}
		const bool ready = program.initialize();
#ifdef SC_CHAIN_PROFILE
		RenderContext sampling(program, time);
		sampling.time = time;
		sampling.format = chainProfileFormat;
		const Frame source = ready ? readSampledVideo(GraphInput{converter->graphId(), LumaProbe::IMAGE}, sampling) : Frame{};
#else
		const Frame source = ready ? readSampledVideo(GraphInput{converter->graphId(), LumaProbe::IMAGE}, {program, time}) : Frame{};
#endif
		const Size size = selected>=luma::Mono ? Size{192,108} : raster ? rasterSizes[rasterIndex(*converter, LumaProbe::RASTER_SIZE)].size : Size{ScanLine::length, 1};
		if (!source.texture.id || converter->isBypassed()) {
			status = !ready ? "Video shader unavailable" : "Connect a video source";
			disconnect();
			return;
		}
		if (!scanTarget.resize(size, GL_RGBA16)) {
			status = "Could not sample the image";
			disconnect();
			return;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, scanTarget.fbo);
		glViewport(0, 0, size.width, size.height);
		if (raster) {
			program.draw(Pass::ReadRaster, size, source.texture);
			if (selected>=luma::Mono) {
				if (!readback.read(size, GL_RED, GL_FLOAT, readPixels.data(), sizeof(readPixels), async)) return;
				auto& next = converter->pictures->writing();
				next.generation = revision;
				next.mode = selected;
				luma::encodePixels(next, readPixels.data(), selected);
				converter->pictures->publishWritten();
				status=selected==luma::Mono ? "AUDIO mono / CV mean" : "AUDIO 16ch / CV mean";
				hadSignal=true;
				return;
			}
			RasterFrame frame;
			frame.size = size;
			frame.valid = true;
			if(!readback.read(size, GL_RED, GL_FLOAT, frame.pixels.data(), size_t(size.width)*size.height*sizeof(float), async)) return;
			frame.generation = generation;
			converter->rasterFrames.publish(frame);
			status = "Raster CV / Audio + Sync";
			hadSignal = true;
			return;
		}
		const float row = converter->cv[LumaProbe::ROW].value(converter->getParam(LumaProbe::ROW).getValue());
		program.draw(Pass::ReadRow, size, source.texture, {}, 0, row);
		ScanLine line;
		if(!readback.read(size, GL_RED, GL_FLOAT, line.pixels.data(), ScanLine::length*sizeof(float), async)) return;
		for (float& pixel : line.pixels) {
			pixel = std::isfinite(pixel) ? clamp(pixel, 0.f, 1.f) : 0.f;
			line.mean += pixel / ScanLine::length;
		}
		line.valid = true;
		line.generation = generation;
		converter->frames.publish(line);
		status = "0–10 V CV  ·  ±5 V audio";
		hadSignal = true;
	}

	void release() {
		scanTarget.release();
		program.release();
		disconnect();
	}
};

struct LumaProbePanel : Panel, VideoConsumer {
	bool samplesOnly(int port,const GraphSnapshot&) const override {
		return module && !module->isBypassed() && port==LumaProbe::IMAGE;
	}
	LumaProbeSink sink;

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		if (!module) return;
		const int64_t id = module->id;
		auto findSelf = [id]() -> LumaProbePanel* {
			auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
			return dynamic_cast<LumaProbePanel*>(w);
		};
		menu->addChild(createCheckMenuItem("Async readback (adds latency)", "",
			[findSelf] { auto* self = findSelf(); return self && self->sink.async; },
			[findSelf] {
				if (auto* self = findSelf()) {
					self->sink.async = !self->sink.async;
					self->sink.readback.release();
				}
			}));
	}
	explicit LumaProbePanel(LumaProbe* module) : Panel(module, 14, "Luma Probe"), sink{module} {
		controls(3);
		cvRow(module, LumaProbe::ROW, LumaProbe::ROW_CV, module ? &module->cv[LumaProbe::ROW] : nullptr, 0,
			"Scan row");
		cvRow(module, LumaProbe::POSITION, LumaProbe::POSITION_CV, module ? &module->cv[LumaProbe::POSITION] : nullptr, 1,
			"CV position");
		cvRow(module, LumaProbe::PITCH, LumaProbe::PITCH_CV, module ? &module->cv[LumaProbe::PITCH] : nullptr, 2,
			"Audio pitch");
		selectionButton(*this, Vec(inset, 158), Vec(box.size.x - 2.f * inset, choiceHeight), [module] {
			return LumaProbe::modes()[module ? module->mode() : 0];
		}, [module] { if (module) parameterMenu(module, LumaProbe::MODE, LumaProbe::modes()); });
		selectionButton(*this, Vec(inset, 158 + choicePitch), Vec(box.size.x - 2.f * inset, choiceHeight), [module] {
			if (module && module->mode()>=luma::Mono)
				return std::string(module->mode()==luma::Mono ? "48 × 27" : "192 × 108") + "   Engine sync";
			return rasterLabel(module ? rasterIndex(*module, LumaProbe::RASTER_SIZE) : defaultRaster);
		}, [module] { if (module && module->mode()<luma::Mono) openRasterMenu(module, LumaProbe::RASTER_SIZE); });
		addChild(new Section({Vec(inset, 158 + 2.f * choicePitch), Vec(box.size.x - 2.f * inset, 31)}, Section::Glass));
		inputSection(2);
		videoIn(LumaProbe::IMAGE);
		signalIn(LumaProbe::SYNC_IN, 1, "SYNC");
		outputSection(LumaProbe::OUTPUTS);
		const char* labels[] = {"CV", "AUDIO", "SYNC"};
		for (int port = 0; port < LumaProbe::OUTPUTS; ++port)
			signalOut(port, port, LumaProbe::OUTPUTS, labels[port]);
	}

	void step() override {
		auto* converter = sink.converter;
		if (converter && glfwGetCurrentContext()) {
			const bool isRaster = converter->rasterMode();
			const double time = APP->window->getFrameTime();
			if (time != sink.lastRead && std::isfinite(time)) {
				sink.lastRead = time;
				sink.readSignal(time, isRaster);
			}
		}
		Panel::step();
	}

	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		drawText(args.vg, Vec(box.size.x / 2.f, 245.5f), sink.status, 11, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		sink.release();
		Panel::onContextDestroy(event);
	}
};

} // namespace video
