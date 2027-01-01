#pragma once
#include "luma_analysis.hpp"
#include "analog_geometry.hpp"

namespace video {

struct AnalogCapture {
	std::unique_ptr<LatestFrame<luma::Picture>> pictures = std::make_unique<LatestFrame<luma::Picture>>();
	LatestFrame<luma::Window> windows;
	std::array<float,luma::count+2*luma::margin> history{};
	int historyPos=0, filled=0;
	int captureKey=-1;
	int64_t lastSample=-2;
	float lastRate=0.f;
	std::atomic<unsigned> generation{0};
	int format = -1;
	bool collecting = false;
	sc::SchmittGate pen;
	void invalidateAnalog() {
		++generation;
		captureKey=-1;
		historyPos=filled=0;
		collecting=false;
		pen.reset();
		format=-1;
	}
	void accept(engine::Input& port,const Module::ProcessArgs& args,int selected,int range,int delay) {
		const int channels=port.getChannels();
		const int key=(((selected*3+range)*65+delay)*17)+channels;
		if (captureKey!=key || args.frame!=lastSample+1 || args.sampleRate!=lastRate) {
			invalidateAnalog();
			captureKey=key;
			lastRate=args.sampleRate;
		}
		lastSample=args.frame;
		if (!channels) return;
		auto read=[&](int c) {
			float v=port.getVoltage(c);
			if (!std::isfinite(v)) return 0.f;
			if (selected == geometryInput::Gated && c == 2) return pen.isHigh() ? 1.f : 0.f;
			if (selected >= geometryInput::Closed && range == 2) return clamp(v * .5f,-80.f,80.f);
			if (range==1) v-=5.f;
			if (range==2 && channels==1) v/=16.f;
			return clamp(v,-80.f,80.f);
		};
		// Rack propagates a direct cable one sample later. Delay adds the
		// number of extra cable samples or fixed-latency DSP samples.
		const int i=luma::phaseIndex(args.frame,1+delay);
		if (geometryInput::analysisMode(selected)) {
			const int capacity=int(history.size());
			history[historyPos]=clamp(read(0)*.2f,-1.f,1.f);
			historyPos=(historyPos+1)%capacity;
			filled=std::min(filled+1,capacity);
			if (i!=luma::margin-1 || filled!=capacity) return;
			auto& next=windows.writing();
			next.mode=selected;
			next.generation=generation.load();
			std::copy(history.begin()+historyPos,history.end(),next.data.begin());
			std::copy(history.begin(),history.begin()+historyPos,next.data.begin()+capacity-historyPos);
			windows.publishWritten();
			return;
		}
		if (selected == geometryInput::Gated && channels >= 3) {
			const float gate = port.getVoltage(2);
			pen.process(std::isfinite(gate) ? gate : 0.f);
		}
		if (!i) collecting=true;
		if (!collecting) return;
		auto& next=pictures->writing();
		if (geometryInput::vectorMode(selected))
			next.channels=std::min(channels,selected==geometryInput::Gated ? 3 : 2);
		else
			next.channels=channels==16 && selected!=luma::Mono && selected!=geometryInput::Distance ? 16 : 1;
		for (int c=0;c<next.channels;++c) next.blocks[i][c]=read(c);
		if (i==luma::count-1) {
			next.mode=selected;
			next.generation=generation.load();
			pictures->publishWritten();
			collecting=false;
		}
	}

};

struct LumaDrive : StyledModule, AnalogCapture {
	enum { MODE, RANGE, RESOLUTION, FREE_WIDTH, FREE_HEIGHT, RASTER_SIZE, SYNC_DELAY, ANALOG_RANGE, PARAMS };
	enum { SIGNAL, SYNC, INPUTS };

	LatestFrame<RasterFrame> completed;
	// Set only on detached take decoders. The recording can begin at any
	// point in a raster, including after waiting in the armed state.
	const engine::Input* takePhase = nullptr;
	bool takeAuto = false;
	int takeGeometry = 0;
	int mode() {
		if (takeGeometry) return takeGeometry;
		if (takeAuto) return inputs[SIGNAL].getChannels()==16 ? luma::Distributed : luma::Adaptive;
		return clamp(int(std::round(getParam(MODE).getValue())),0,7);
	}
	static const std::vector<std::string>& modes() {
		static const std::vector<std::string> names{"Level","Raster","Mono 48","RAW 16","Distributed","Adaptive","Waveform","Phase"};
		return names;
	}
	static const std::vector<std::string>& ranges() {
		static const std::vector<std::string> names{"±5 V","0–10 V","Sum ÷ 16"};
		return names;
	}
	int analogRange() { return clamp(int(std::round(getParam(ANALOG_RANGE).getValue())),0,2); }
	void onPortChange(const PortChangeEvent& e) override {
		StyledModule::onPortChange(e);
		if (e.type==engine::Port::INPUT && mode()>=luma::Mono) invalidateAnalog();
	}
	void onBypass(const BypassEvent& e) override {
		StyledModule::onBypass(e);
		invalidateAnalog();
	}
	void onReset(const ResetEvent& e) override {
		StyledModule::onReset(e);
		invalidateAnalog();
	}
	uint64_t routing = 0;
	dsp::SchmittTrigger syncTrigger;
	RasterFrame assembling;
	std::atomic<float> level{0.f};
	int pixel = 0;
	int countdown = -1;
	bool external = false;


	LumaDrive() {
		config(PARAMS, INPUTS, 1, 0);
		configSwitch(MODE, 0.f, 7.f, 0.f, "Mode", modes());
		configSwitch(ANALOG_RANGE,0.f,2.f,0.f,"Analog input",ranges());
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

	void process(const ProcessArgs& args) override {
		const int inputMode=mode();
		if (inputMode>=luma::Mono) {
			auto clock=args;
			if (takePhase) clock.frame+=int(clamp(takePhase->voltages[0],0.f,float(luma::count-1)));
			return accept(getInput(SIGNAL),clock,inputMode,analogRange(),clamp(int(getParam(SYNC_DELAY).getValue()),0,64));
		}
		if (captureKey!=-1) invalidateAnalog();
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

struct LumaDriveState : EvaluationState {
	static constexpr int outputCount = 1;
	bool accepts(int) const { return false; }
	RasterFrame current;
	bool uploaded = false;
	std::unique_ptr<luma::Analysis> analyzer;
	const luma::Window* window=nullptr;
	const luma::Picture* picture=nullptr;
	std::vector<float> gray;
	VideoProgram projection;
	bool fresh=false;
	int displayMode=-1;
	Frame traceFrame;
	const char* status="Waiting for input";
	void drainAnalog(AnalogCapture& m,int selected) {
		auto revision=m.generation.load();
		if (displayMode!=selected || (picture && picture->generation!=revision) || (window && window->generation!=revision)) {
			window=nullptr;
			picture=nullptr;
			displayMode=selected;
			traceFrame={};
			status="Waiting for input";
		}
		if (geometryInput::analysisMode(selected)) {
			if (auto* p=m.windows.consume()) {
				window=p->generation==revision && p->mode==selected ? p : nullptr;
				fresh=true;
			}
		} else if (auto* p=m.pictures->consume()) {
			picture=p->generation==revision && p->mode==selected ? p : nullptr;
			fresh=true;
		}
	}

	Frame renderAnalog(const RenderContext& context,AnalogCapture& m,int selected,Size canvas,bool take=false) {
		drainAnalog(m,selected);
		if (geometryInput::vectorMode(selected)) {
			if (!picture || picture->channels < (selected==geometryInput::Gated ? 3 : 2)) {
				if (!take && !picture) return {{}, "Waiting for XY scan"};
				if (!take) return {{},selected==geometryInput::Gated ? "Need X/Y/gate" : "Need X/Y pair"};
				if (!traceFrame.scene) traceFrame=VectorState::result(scv::Scene{});
			} else if (fresh) {
				traceFrame=VectorState::result(geometryInput::trace(*picture));
				traceFrame.version=contentVersion();
				fresh=false;
			}
			return traceFrame;
		}
		auto& target=targets[0];
		if (!picture && !window) {
			if (!take) return {{}, "Waiting for analog input"};
			// A take has no pre-roll. Never borrow a frame from the future.
			if (!target.resize({1,1},GL_RGBA16)) return {{}, "Analog target unavailable"};
			glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
			const float bg = selected >= geometryInput::Distance ? 1.f : 0.f;
			glClearColor(bg,bg,bg,1.f);
			glClear(GL_COLOR_BUFFER_BIT);
			return {target.texture,nullptr};
		}
		if (window) {
			if (!analyzer) analyzer=std::make_unique<luma::Analysis>();
			auto& a=*analyzer;
			const Size output=context.format.canvas(canvas);
			const bool redraw=fresh || target.texture.size!=output || !target.texture.id;
			if (!projection.initialize(luma::reconstruction) || !target.resize(output,GL_RGBA16))
				return {{}, "Analog reconstruction unavailable"};
			if (redraw) {
				a.prepare(*window);
				auto& table=targets[1];
				Size dims{a.stride,a.rows*a.layers};
				if (!table.resize(dims,GL_RGBA32F)) return {{}, "Analog table unavailable"};
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D,table.texture.id);
				glTexSubImage2D(GL_TEXTURE_2D,0,0,0,dims.width,dims.height,GL_RGBA,GL_FLOAT,a.table.data());
				glBindFramebuffer(GL_FRAMEBUFFER,target.fbo);
				glViewport(0,0,output.width,output.height);
				projection.draw(Pass::ReadRaster,output,table.texture,{},a.path,float(a.group),float(a.layers));
				fresh=false;
				status=a.name();
			}
		} else {
			const bool poly=picture->channels==16;
			const Size size=poly ? Size{192,108} : Size{48,27};
			const bool redraw=fresh || target.texture.size!=size || !target.texture.id;
			if (!target.resize(size,GL_RGBA16)) return {{}, "Analog raster unavailable"};
			if (redraw) {
				gray.resize(size.width*size.height*4);
				for (int i=0;i<luma::count;++i) {
					const auto& block=picture->blocks[i];
					const auto pixels=poly && (selected==luma::Distributed || selected==geometryInput::DistributedDistance) ? luma::codec.decode(block) : block;
					for (int c=0;c<picture->channels;++c) {
						int pos=poly ? luma::offset(i,c) : textureIndex(size,i);
						float* rgba=gray.data()+4*pos;
						rgba[0]=rgba[1]=rgba[2]=clamp(.5f+.1f*pixels[c],0.f,1.f);
						rgba[3]=1.f;
					}
				}
				glActiveTexture(GL_TEXTURE0);
				glBindTexture(GL_TEXTURE_2D,target.texture.id);
				glTexSubImage2D(GL_TEXTURE_2D,0,0,0,size.width,size.height,GL_RGBA,GL_FLOAT,gray.data());
				fresh=false;
				status=poly ? "16 channels / 192 x 108" : "Channel 1 / 48 x 27";
			}
		}
		return {target.texture,nullptr};
	}
	std::array<uint16_t, maxRasterSamples * 4> transfer{};

	void drainFrames() {
		auto* converter = static_cast<LumaDrive*>(module);
		if (!converter)
			return;
		if (converter->mode()>=luma::Mono) return drainAnalog(*converter,converter->mode());
		if (displayMode>=0) {
			displayMode=-1;
			picture=nullptr;
			window=nullptr;
			current.valid=false;
			uploaded=false;
		}
		const bool raster = converter->rasterMode();
		const Size size = rasterSizes[rasterIndex(*converter, LumaDrive::RASTER_SIZE)].size;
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
		auto* converter = static_cast<LumaDrive*>(module);
		if (converter->isBypassed())
			return {};
		int selected=converter->mode();
		if (selected>=luma::Mono) {
			auto canvas=context.offline ? context.format.size : converter->resolution();
			return renderAnalog(context,*converter,selected,canvas,context.offline!=nullptr);
		}
		const bool isRaster = converter->rasterMode();
		drainFrames();
		const Size size = isRaster ? rasterSizes[rasterIndex(*converter, LumaDrive::RASTER_SIZE)].size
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
		projection.release();
		fresh=true;
		uploaded = false;
	}
};

struct LumaDrivePanel : EvaluationPanel<VideoNode, LumaDriveState> {
	using Adapter = EvaluationPanel<VideoNode, LumaDriveState>;
	LumaDrive* converter;
	Choice* alignChoice = nullptr;
	explicit LumaDrivePanel(LumaDrive* module) : Adapter(module, 16, "Luma Drive"), converter(module) {
		selectionButton(*this, Vec(inset, bodyTop), Vec(102, choiceHeight), [this] {
			return LumaDrive::modes()[converter ? converter->mode() : 0];
		}, [this] { if (converter) parameterMenu(converter, LumaDrive::MODE, LumaDrive::modes()); });
		selectionButton(*this, Vec(126, bodyTop), Vec(102, choiceHeight), [this] {
			if (converter && converter->mode()>=luma::Mono) return LumaDrive::ranges()[converter->analogRange()].c_str();
			return converter && converter->getParam(LumaDrive::RANGE).getValue() >= .5f ? "±5 V" : "0–10 V";
		}, [this] { if (converter && converter->mode()>=luma::Mono) parameterMenu(converter,LumaDrive::ANALOG_RANGE,LumaDrive::ranges());
			else if (converter) parameterMenu(converter, LumaDrive::RANGE, {"0–10 V", "±5 V"}); });
		selectionButton(*this, Vec(inset, bodyTop + choicePitch), Vec(216, choiceHeight), [this] {
			if (converter && converter->mode()>=luma::Mono && converter->mode()<luma::Adaptive)
				return std::string(converter->mode()==luma::Mono ? "48 × 27" : "192 × 108") + "   Engine sync";
			if (converter && converter->mode()==luma::Raster)
				return rasterLabel(rasterIndex(*converter, LumaDrive::RASTER_SIZE));
			const auto project = currentProjectFormat();
			if (project.master >= 0)
				return "Master  " + sizeLabel(project.size);
			const int mode = converter ? converter->resolutionMode() : 0;
			return std::string(mode == freeMode ? "Free" : presets[mode].ratio) + "   "
				+ sizeLabel(converter ? converter->resolution() : presets[0].size);
		}, [this] {
			if (!converter)
				return;
			if (converter->mode()>=luma::Mono && converter->mode()<luma::Adaptive) return;
			if (converter->mode()==luma::Raster)
				openRasterMenu(converter, LumaDrive::RASTER_SIZE);
			else if (currentProjectFormat().master < 0)
				openResolutions(converter);
		});
		alignChoice = new Choice;
		alignChoice->box = math::Rect(Vec(inset, bodyTop + 2.f * choicePitch), Vec(216, choiceHeight));
		alignChoice->label = [this] {
			return string::f(converter && converter->mode()>=luma::Mono ? "Extra delay: %d samples" : "Sync delay: %d samples", converter ? static_cast<int>(converter->getParam(LumaDrive::SYNC_DELAY).getValue()) : 0);
		};
		alignChoice->open = [this] {
			if (!converter)
				return;
			auto* menu = createMenu();
			const int64_t id = converter->id;
			for (int delay : {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64}) {
				menu->addChild(createCheckMenuItem(std::to_string(delay) + " samples", "",
					[id, delay] {
						auto* m = sc::findModule<LumaDrive>(id);
						return m && m->getParam(LumaDrive::SYNC_DELAY).getValue() == delay;
					},
					[id, delay] {
						if (auto* m = sc::findModule<LumaDrive>(id))
							setVideoParamWithHistory(*m, LumaDrive::SYNC_DELAY, float(delay));
					}));
			}
		};
		alignChoice->visible = false;
		addChild(alignChoice);
		addChild(new Section({Vec(inset, bodyTop + 3.f * choicePitch), Vec(216, 42)}, Section::Glass));
		inputSection(2);
		signalIn(LumaDrive::SIGNAL, 0, "SIGNAL");
		signalIn(LumaDrive::SYNC, 1, "SYNC");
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
		const std::string label = converter && converter->mode()>=luma::Mono ? this->renderer.status : raster ? (this->renderer.current.valid ? "Receiving pixels" : "Waiting for a frame")
			: string::f("Brightness  %.1f%%", converter ? converter->level.load(std::memory_order_relaxed) * 100.f : 0.f);
		drawText(args.vg, Vec(box.size.x / 2.f, bodyTop + 3.f * choicePitch + 21.f), label, 11.f, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
	}
};

} // namespace video
