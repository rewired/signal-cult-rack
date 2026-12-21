#include <rack.hpp>
#include "../vector/include/scv/vector.hpp"

#include "gpu.hpp"
#include "graph_snapshot.hpp"
#include <set>

#include <atomic>
#include <limits>
#include <map>

using namespace rack;

#include "style.hpp"
#include "project_format.hpp"
#include "video_fader.hpp"
#ifdef SC_TAKE_LAB
#include "take.hpp"
#endif

namespace video {

struct Pattern : CvModule<4> {
#ifdef SC_TAKE_LAB
	take::Tap<take::Source> tap;
	void sampleTake(const ProcessArgs& args) {
		if (tap.busy.load()) {
			auto value = [&](int id) { return cv[id].value(getParam(id).getValue()); };
			tap.push(args, {value(SHAPE), value(FREQUENCY), float(phase), value(HUE), value(SPEED)});
		}
	}
#endif
	enum { SHAPE, FREQUENCY, SPEED, HUE, RESOLUTION, FREE_WIDTH, FREE_HEIGHT, PARAMS };
	enum { FREQ_CV, HUE_CV, SPEED_CV, SHAPE_CV, INPUTS };

	dsp::ClockDivider sampleControls;
	double phase = 0.0;
	TimedValue<float> framePhase{0.f};
	void snapshotMotion(int64_t frame) override { framePhase.sampleAt(frame); }

	Pattern() {
		config(PARAMS, INPUTS, 1, 0);
		configSwitch(SHAPE, 0, 2, 0, "Pattern", {"Rings", "Stripes", "Grid"});
		configParam(FREQUENCY, 1.f, 48.f, 8.f, "Frequency");
		configParam(SPEED, -2.f, 2.f, 0.18f, "Speed", " Hz");
		configParam(HUE, 0.f, 1.f, 0.12f, "Hue", "°", 0.f, 360.f);
		configParam(RESOLUTION, 0, freeMode, 0, "Resolution preset")->snapEnabled = true;
		configParam(FREE_WIDTH, 1, dimensionLimit, 1280, "Free width", " px")->snapEnabled = true;
		configParam(FREE_HEIGHT, 1, dimensionLimit, 720, "Free height", " px")->snapEnabled = true;
		configInput(FREQ_CV, "Frequency CV");
		configInput(HUE_CV, "Hue CV");
		configInput(SPEED_CV, "Speed CV");
		configInput(SHAPE_CV, "Pattern CV");
		configOutput(0, "Video");
		sampleControls.setDivision(16);
	}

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

	void processVideo(const ProcessArgs& args) override {
		if (!sampleControls.process()) {
#ifdef SC_TAKE_LAB
			sampleTake(args);
#endif
			return;
		}
		cv[SHAPE].update(getParam(SHAPE).getValue(), getInput(SHAPE_CV), .2f, 0.f, 2.f, false, true);
		cv[FREQUENCY].update(getParam(FREQUENCY).getValue(), getInput(FREQ_CV), 4.7f, 1.f, 48.f);
		const float speed = cv[SPEED].update(getParam(SPEED).getValue(), getInput(SPEED_CV), .4f, -2.f, 2.f);
		cv[HUE].update(getParam(HUE).getValue(), getInput(HUE_CV), .1f, 0.f, 1.f, true);
		phase += speed * args.sampleTime * sampleControls.getDivision();
		phase -= std::floor(phase);
		framePhase.store(phase, std::memory_order_relaxed);
#ifdef SC_TAKE_LAB
		sampleTake(args);
#endif
	}
};

struct Feedback : ResettableEffect<CvModule<3>> {
	enum { MIX, ROTATE, ZOOM, MODE, PARAMS };
	enum { IMAGE, MIX_CV, ROTATE_CV, ZOOM_CV, RESET, RETURN_IN, MASK, INPUTS };
	enum { OUT, SEND, OUTPUTS };

	Feedback() {
		config(PARAMS, INPUTS, OUTPUTS, 0);
		configParam(MIX, 0.f, 0.98f, 0.72f, "Previous-frame mix", "%", 0.f, 100.f);
		configParam(ROTATE, -15.f, 15.f, 2.f, "Rotation per frame", "°");
		configParam(ZOOM, 0.88f, 1.12f, 1.025f, "Zoom per frame", "×");
		configInput(IMAGE, "Video");
		configInput(MIX_CV, "Mix CV");
		configInput(ROTATE_CV, "Rotation CV");
		configInput(ZOOM_CV, "Zoom CV");
		configInput(RESET, "Reset frame history trigger");
		configSwitch(MODE, 0.f, blendModes.size() - 1, 0.f, "Mix mode", blendModes);
		configInput(RETURN_IN, "Processed history return");
		configInput(MASK, "Feedback luminance mask");
		configOutput(OUT, "Video");
		configOutput(SEND, "Previous frame send");
		configBypass(IMAGE, 0);
	}

	int mixMode() {
		return clamp(int(getParam(MODE).getValue()), 0, int(blendModes.size()) - 1);
	}

#ifdef SC_TAKE_LAB
	take::Tap<take::Echo> tap;
#endif
	void processVideo(const ProcessArgs& args) override {
		effectReset.process(getInput(RESET));
		cv[MIX].update(getParam(MIX).getValue(), getInput(MIX_CV), .1f, 0.f, .98f);
		cv[ROTATE].update(getParam(ROTATE).getValue(), getInput(ROTATE_CV), 3.f, -15.f, 15.f);
		cv[ZOOM].update(getParam(ZOOM).getValue(), getInput(ZOOM_CV), .024f, .88f, 1.12f);
#ifdef SC_TAKE_LAB
		if (tap.busy.load()) {
			auto value = [&](int id) { return cv[id].value(getParam(id).getValue()); };
			tap.push(args, {value(MIX), value(ROTATE), value(ZOOM), mixMode(), effectReset.revision.load()});
		}
#endif
	}
};

struct Monitor : StyledModule {
	Monitor() {
		config(0, 1, 0, 0);
		configInput(0, "Video");
	}
};

static std::string megapixelLabel(Size size) {
	const double mp = size.megapixels();
	return mp < 0.01 ? string::f("%.6g MP", mp) : string::f("%.2f MP", mp);
}

static std::string sizeLabel(Size size) {
	return string::f("%d × %d  ·  %s", size.width, size.height, megapixelLabel(size).c_str());
}

inline uint64_t contentVersion(){
	static thread_local uint64_t counter=0;
	return ++counter;
}
struct Frame {
	Texture texture;
	const char* error = nullptr;
	// Zero is volatile. Only producers with complete change detection opt in.
	uint64_t version=0;
	std::shared_ptr<const scv::Scene> scene = nullptr;
	// Only producers guaranteeing R == G == B and A == 1 may opt in.
	bool opaqueGray = false;
	bool compactGray = false;
};

} // namespace video
#include "image_operations_gl.hpp"
namespace video {

struct RenderContext;
struct VideoConsumer {
	virtual ~VideoConsumer() = default;
	// Opt in only if compact texels never reach a raw reader on this route.
	virtual bool samplesOnly(int, const GraphSnapshot&) const { return false; }
};

struct VideoEvaluator : VideoConsumer {
	virtual bool acceptsVideoInput(int) const { return false; }
	virtual bool providesVideoOutput(int port) const { return port == 0; }
	virtual Frame render(const RenderContext& context, int output) = 0;
};

// The export owns the evaluators. Only stable IDs enter the graph.
struct ReplayRoutes {
	GraphSnapshot graph;
	std::map<int64_t, VideoEvaluator*> nodes;
};
struct RenderContext {
	const ReplayRoutes* offline = nullptr;
	GraphInput samplerInput{-1,-1};
	bool sampledOnly(GraphOutput output) const;
	VideoProgram& program;
	ProjectFormat format;
	double time;

	RenderContext(VideoProgram& shader, double now) : program(shader) {
		const auto frame = projectFrameAt(now);
		format = frame.format;
		time = frame.time;
	}
};


// Live VideoNode already caches each outlet. Detached evaluators need the
// same per-output guarantees when a graph fans out or loops back on itself.
template<int Outputs, int PublicOutputs = Outputs>
struct CachedVideoEvaluator : VideoEvaluator {
	struct Outlet {
		bool rendering = false;
		double lastTime = std::numeric_limits<double>::quiet_NaN();
		Frame frame;
	};
	std::array<Outlet, Outputs> outlets;

	// Blend+ needs private solo mixes that cannot be wired as take outputs.
	static_assert(PublicOutputs <= Outputs);
	bool providesVideoOutput(int port) const final { return port >= 0 && port < PublicOutputs; }
	Frame render(const RenderContext& context, int output) final {
		if (output < 0 || output >= Outputs) return {};
		auto& outlet = outlets[output];
		if (outlet.rendering) return {{}, "Cable loop. Use Feedback for frame history."};
		if (context.offline && outlet.lastTime == context.time) return outlet.frame;
		outlet.rendering = true;
		struct Finish { bool& active; ~Finish() { active = false; } } finish{outlet.rendering};
		auto result = evaluate(context, output);
		if (context.offline) {
			outlet.lastTime = context.time;
			outlet.frame = result;
		}
		return result;
	}

	virtual Frame evaluate(const RenderContext& context, int output) = 0;
};

struct FrameStats {
	std::array<double,240> intervals{};
	size_t count=0;
	double last=-1, cpu=0, previousCpu=0;
	uint64_t passes=0, previousPasses=0, nodes=0, previousNodes=0;
	void sample(double now){
		if(last==now)return;
		if(last>=0 && now>last && now-last<1.)intervals[count++%intervals.size()]=(now-last)*1000.;
		else count=0;
		last=now;
		previousCpu=cpu;cpu=0;
		previousPasses=stats.passes-passes;passes=stats.passes;
		previousNodes=nodes;nodes=0;
	}
};
inline thread_local FrameStats frameStats;

struct GpuMeter {
	// Timestamp pairs delimit nested work, even if the child has an older
	// outstanding measurement. Query availability only on the last timestamp.
	std::vector<GLuint> queries;
	size_t used=0;
	bool pending=false, recording=false;
	double ms=-1, self=-1, last=-1;
	inline static thread_local GpuMeter* current=nullptr;
	void stamp(){
		if(used==queries.size()){
			queries.resize(used+2);
			glGenQueries(2,&queries[used]);
		}
		glQueryCounter(queries[used++],GL_TIMESTAMP);
	}
	bool begin(){
		if(!GLEW_ARB_timer_query)return false;
		if(pending){
			GLint ready=0;glGetQueryObjectiv(queries[used-1],GL_QUERY_RESULT_AVAILABLE,&ready);
			if(!ready)return false;
			GLuint64 first=0,prior=0,value=0,own=0;
			for(size_t i=0;i<used;i++){
				glGetQueryObjectui64v(queries[i],GL_QUERY_RESULT,&value);
				if(!i)first=value;
				else if(i%2 && value>=prior)own+=value-prior;
				prior=value;
			}
			if(value>=first){
				double elapsed=double(value-first)*1.e-6;
				ms=ms<0?elapsed:.85*ms+.15*elapsed;
				self=self<0?own*1.e-6:.85*self+.15*own*1.e-6;
				last=APP->window->getFrameTime();
			}
		}
		used=0;
		stamp();
		return true;
	}
	struct Scope {
		GpuMeter *parent,*meter;
		PerfClock::time_point start;
		explicit Scope(GpuMeter* active):parent(current),meter(active){
			if(!meter)return;
			if(parent && parent->recording)parent->stamp();
			if(!parent){
				frameStats.sample(APP->window->getFrameTime());
				start=PerfClock::now();
			}
			++frameStats.nodes;
			current=meter;
			meter->recording=meter->begin();
		}
		~Scope(){
			if(!meter)return;
			if(meter->recording){meter->stamp();meter->pending=true;meter->recording=false;}
			current=parent;
			if(parent && parent->recording)parent->stamp();
			if(!parent)frameStats.cpu+=millisSince(start);
		}
	};
	void release(){
		if(!queries.empty())glDeleteQueries(queries.size(),queries.data());
		queries.clear();pending=false;used=0;ms=self=last=-1;
	}
	~GpuMeter(){release();}
};
struct VideoNode;
Frame readVideo(PortWidget* input, const RenderContext& context, bool* patched = nullptr);

struct VideoNode : Panel, VideoEvaluator {
	GpuMeter meter;
	uint64_t targetBytes=0;
	std::vector<PortWidget*> inputsById;
	PortWidget* getInput(int id){
		if(id<0)return nullptr;
		if(size_t(id)>=inputsById.size())inputsById.resize(id+1);
		auto& port=inputsById[id];
		if(!port)port=Panel::getInput(id);
		return port;
	}
	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		if(profileGpu&&meter.ms>=0&&APP->window->getFrameTime()-meter.last<1.){
			drawText(args.vg,Vec(box.size.x-19,32),string::f("%.2f ms",meter.self),9,NVG_ALIGN_RIGHT,brandRed(true),"ShareTechMono-Regular.ttf");
		}
	}
	std::array<RenderTarget, 4> targets;
	int last = 0;
	struct Outlet {
		bool rendering = false;
		double lastTime = std::numeric_limits<double>::quiet_NaN();
		Frame frame;
		double capturedAt = -1.;
	};
	std::vector<Outlet> outlets;
	const EffectReset* reset = nullptr;
	unsigned resetRevision = 0;
	double lastResetSample = std::numeric_limits<double>::quiet_NaN();

	VideoNode(StyledModule* module, int hp, const std::string& name, const char* headerLogo = nullptr, int outputCount = 4)
		: Panel(module, hp, name, headerLogo), outlets(outputCount) {}

	Frame render(const RenderContext& context, int output) override {
		if (output < 0 || output >= static_cast<int>(outlets.size()))
			return {};
		// During a take, monitors and tooltips reuse the last captured result.
		// Advancing a feedback graph to wall time before the recorder catches
		// up would otherwise invalidate its history.
		auto& outlet = outlets[output];
		const bool capture = CaptureClock::sample >= 0;
		const double now = APP->window->getFrameTime();
		if (!capture && CaptureClock::readers.load(std::memory_order_relaxed)
			&& outlet.capturedAt >= 0. && now - outlet.capturedAt < .75)
			return outlet.frame;
		if (capture)
			outlet.capturedAt = now;
		if (reset && lastResetSample != context.time) {
			lastResetSample = context.time;
			const unsigned revision = reset->revision.load(std::memory_order_relaxed);
			if (revision != resetRevision) {
				resetRevision = revision;
				resetVideo();
				for (auto& outlet : outlets)
					outlet.lastTime = std::numeric_limits<double>::quiet_NaN();
			}
		}
		if (outlet.rendering)
			return {{}, "Cable loop. Use Feedback for frame history."};
		if (outlet.lastTime == context.time)
			return outlet.frame;
		outlet.rendering = true;
		TargetAccounting accounting(targetBytes);
		// Feedback may revisit a different outlet of this same node.
		GpuMeter::Scope timing(profileGpu && !context.offline && !meter.recording?&meter:nullptr);
		outlet.frame = renderNode(context, output);
		outlet.rendering = false;
		outlet.lastTime = context.time;
		return outlet.frame;
	}

	virtual Frame renderNode(const RenderContext& context, int output) = 0;
	virtual void resetVideo() {}

	template <typename Effect>
	void resetIn(Effect* effect, int id, int slot) {
		reset = effect ? &effect->effectReset : nullptr;
		signalIn(id, slot, "RESET");
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		meter.release();
		for (auto& target : targets)
			target.release();
		for (auto& outlet : outlets)
			outlet = {};
		Panel::onContextDestroy(event);
	}
};

#ifdef SC_PERF_TEST
static size_t videoCableScans=0;
#endif
// Rack capture adapter. Rebuild once per structural revision, including
// disconnected inputs. Non-video cables become sample lanes in a take.
struct LiveRoutes {
	GraphSnapshot graph;
	std::set<GraphInput> lanes;
	std::set<GraphInput> invalid;

	static const LiveRoutes& current() {
		static thread_local LiveRoutes routes;
		static thread_local app::RackWidget* owner = nullptr;
		static thread_local uint64_t captured = 0;
		auto* rack = APP->scene->rack;
		const auto revision = StyledModule::graphRevision.load();
		if (owner == rack && captured == revision)
			return routes;
#ifdef SC_PERF_TEST
		++videoCableScans;
#endif
		LiveRoutes next;
		for (auto* cable : rack->getCompleteCables()) {
			auto* in = cable->inputPort;
			if (!dynamic_cast<StyledModule*>(in->module))
				continue;
			GraphInput input{in->module->id, in->portId};
			auto* out = dynamic_cast<VideoPort*>(cable->outputPort);
			if (!out)
				next.lanes.insert(input);
			else if (!out->module || !out->getAncestorOfType<VideoNode>() ||
				!next.graph.connect(input, {out->module->id, out->portId}))
				next.invalid.insert(input);
		}
		routes = std::move(next);
		owner = rack;
		captured = revision;
		return routes;
	}
};

static VideoNode* liveNode(int64_t id) {
	return dynamic_cast<VideoNode*>(APP->scene->rack->getModule(id));
}

#ifdef SC_CHAIN_PROFILE
static ProjectFormat chainProfileFormat;
static Frame profileRender(VideoEvaluator*, const RenderContext&, GraphOutput, GraphInput);
#endif

static Frame readGraphInput(GraphInput key, const RenderContext& context, bool* patched) {
	if (patched) *patched = false;
	const auto* replay = context.offline;
	const auto* live = replay ? nullptr : &LiveRoutes::current();
	const auto& graph = replay ? replay->graph : live->graph;
	const auto* output = graph.source(key);
	if (live && (live->lanes.count(key) || live->invalid.count(key))) {
		if (patched) *patched = true;
		return {{}, "Connect a video output to this port"};
	}
	if (!output) return {};
	if (patched) *patched = true;
	auto* node = replay ? replay->nodes.at(output->module) : liveNode(output->module);
	if (!node) return {{}, "Video source unavailable"};
#ifdef SC_CHAIN_PROFILE
	return profileRender(node, context, *output, key);
#else
	return node->render(context, output->port);
#endif
}

// Legacy panel adapter. The routing lookup itself only needs the endpoint.
static Frame readSignal(PortWidget* input, const RenderContext& context, bool* patched) {
	auto* dest = input ? dynamic_cast<StyledModule*>(input->module) : nullptr;
	if (!dest) {
		if (patched) *patched = false;
		return {};
	}
	return readGraphInput({dest->graphId(), input->portId}, context, patched);
}

static Frame videoFrame(Frame frame) {
	if (frame.scene)
		return {{}, "Use Vector Render between VEC and video"};
	return frame;
}

Frame readVideo(PortWidget* input, const RenderContext& context, bool* patched) {
	return videoFrame(readSignal(input, context, patched));
}

static Frame readVideo(GraphInput input, const RenderContext& context, bool* patched = nullptr) {
	return videoFrame(readGraphInput(input, context, patched));
}

bool RenderContext::sampledOnly(GraphOutput output) const {
	if (samplerInput.port<0) return false;
	const auto& graph = offline ? offline->graph : LiveRoutes::current().graph;
	return graph.allConsumersAccept(samplerInput,output,[&](GraphInput input) {
		if (!offline) {
			auto* node = dynamic_cast<VideoConsumer*>(APP->scene->rack->getModule(input.module));
			return node && node->samplesOnly(input.port,graph);
		}
		auto it = offline->nodes.find(input.module);
		return it!=offline->nodes.end() && it->second && it->second->samplesOnly(input.port,graph);
	});
}

// Use only for sampler inputs. Expand compact frames before any raw
// readback, blit or forwarding to a consumer without a sampling contract.
static Frame readSampledVideo(GraphInput input, RenderContext context, bool* patched = nullptr) {
	context.samplerInput = input;
	return readVideo(input, context, patched);
}

// A peer may produce no image or a control may change to passthrough
// after another reader cached R16. Expand before raw forwarding or blits.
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

struct Choice : ui::Button {
	std::function<std::string()> label;
	std::function<void()> open;
	bool menuIndicator = true;

	void onAction(const ActionEvent&) override {
		if (open)
			open();
	}

	void draw(const DrawArgs& args) override {
		const NVGcolor ink = brandRed(true);
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0.f, 0.f, box.size.x, box.size.y, 3.f);
		nvgFillColor(args.vg, rgb(0x10100e));
		nvgFill(args.vg);
		nvgStrokeColor(args.vg, themed(0xa3a3a3, 0x383839));
		nvgStroke(args.vg);
		nvgSave(args.vg);
		nvgIntersectScissor(args.vg, 0.f, 0.f, box.size.x - (menuIndicator ? 19.f : 0.f), box.size.y);
		drawText(args.vg, Vec(7.f, box.size.y / 2.f), label(), 11.f, NVG_ALIGN_LEFT, ink, "ShareTechMono-Regular.ttf");
		nvgRestore(args.vg);
		if (menuIndicator)
			drawText(args.vg, Vec(box.size.x - 8.f, box.size.y / 2.f), "▾", 10.f, NVG_ALIGN_RIGHT, ink);
	}
};

struct DimensionField : ui::TextField {
	std::function<bool()> apply;

	void onSelectKey(const SelectKeyEvent& event) override {
		if (event.action == GLFW_PRESS && (event.key == GLFW_KEY_ESCAPE || event.key == GLFW_KEY_ENTER
			|| event.key == GLFW_KEY_KP_ENTER)) {
			if (event.key == GLFW_KEY_ESCAPE || apply())
				getAncestorOfType<ui::MenuOverlay>()->requestDelete();
			event.consume(this);
			return;
		}
		ui::TextField::onSelectKey(event);
	}
};

template <typename Source>
static void editFreeSize(Source* pattern) {
	auto* menu = createMenu();
	auto* message = createMenuLabel("1–4096 px per dimension. Enter to apply.");
	menu->addChild(message);
	const Size oldSize = pattern->freeSize();
	auto* width = new DimensionField;
	auto* height = new DimensionField;
	width->box.size = height->box.size = Vec(170.f, 22.f);
	width->setText(std::to_string(oldSize.width));
	height->setText(std::to_string(oldSize.height));
	width->nextField = height;
	height->prevField = width;
	width->apply = height->apply = [=] {
		const int w = parseDimension(width->text);
		const int h = parseDimension(height->text);
		if (!w || !h) {
			message->text = "Enter two whole numbers from 1 to 4096";
			return false;
		}
		pattern->getParamQuantity(Source::FREE_WIDTH)->setValue(w);
		pattern->getParamQuantity(Source::FREE_HEIGHT)->setValue(h);
		pattern->getParamQuantity(Source::RESOLUTION)->setValue(freeMode);
		return true;
	};
	menu->addChild(createMenuLabel("Width (px)"));
	menu->addChild(width);
	menu->addChild(createMenuLabel("Height (px)"));
	menu->addChild(height);
	width->selectAll();
	APP->event->setSelectedWidget(width);
}

template <typename Source>
static void openResolutions(Source* pattern) {
	auto* menu = createMenu();
	for (int first = 0; first < freeMode;) {
		int end = first + 1;
		const std::string_view ratio = presets[first].ratio;
		while (end < freeMode && presets[end].ratio == ratio)
			++end;
		const int current = pattern->resolutionMode();
		const std::string selected = current >= first && current < end ? "✔" : "";
		menu->addChild(createSubmenuItem(std::string(ratio), selected, [pattern, first, end](ui::Menu* submenu) {
			for (int index = first; index < end; ++index) {
				submenu->addChild(createCheckMenuItem(sizeLabel(presets[index].size), "",
					[pattern, index] { return pattern->resolutionMode() == index; },
					[pattern, index] { pattern->getParamQuantity(Source::RESOLUTION)->setValue(index); }));
			}
		}));
		first = end;
	}
	menu->addChild(createMenuItem("Free…", pattern->resolutionMode() == freeMode ? "✔" : "",
		[pattern] { editFreeSize(pattern); }));
}

// The module advances phase at audio rate. Rendering only samples it and
// owns the texture and content version for this playback session.
struct PatternEvaluator final : CachedVideoEvaluator<1> {
	Pattern& pattern;
	RenderTarget target;
	std::array<float,4> previous{};
	uint64_t version=0;

	explicit PatternEvaluator(Pattern& source) : pattern(source) {}

	Frame evaluate(const RenderContext& context, int) override {
		if (pattern.isBypassed())
			return {};
		const Size size = context.format.canvas(pattern.resolution());
		std::array<float,4> values{
			std::round(pattern.cv[Pattern::SHAPE].value(pattern.getParam(Pattern::SHAPE).getValue())),
			pattern.cv[Pattern::FREQUENCY].value(pattern.getParam(Pattern::FREQUENCY).getValue()),
			pattern.framePhase.load(std::memory_order_relaxed),
			pattern.cv[Pattern::HUE].value(pattern.getParam(Pattern::HUE).getValue())};
		if(version && values==previous && target.texture.size==size && target.texture.id){
			++stats.reused;
			return {target.texture,nullptr,version};
		}
		if (pointwise::useReference) {
			if (!target.resize(size))
				return {{}, "Could not allocate the video frame"};
			glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
			glViewport(0, 0, size.width, size.height);
			context.program.draw(Pass::Pattern,size,{},{},int(values[0]),values[1],values[2],values[3]);
		} else {
			const pointwise::Pattern op{pointwise::Pattern::Shape(int(values[0])), values[1], values[2], values[3]};
			auto frame = pointwise::render(context.program, target, size, op, "Could not allocate the video frame");
			if (frame.error) return frame;
		}
		previous=values;
		version=contentVersion();
		return {target.texture,nullptr,version};
	}
};

struct PatternPanel : VideoNode {
	std::unique_ptr<PatternEvaluator> evaluator;

	PatternPanel(Pattern* pattern) : VideoNode(pattern, 10, "Pattern") {
		controls(4);
		auto* selector = cvRow(pattern, Pattern::SHAPE, Pattern::SHAPE_CV, pattern ? &pattern->cv[Pattern::SHAPE] : nullptr, 0, nullptr);
		selector->speed = 24.f;
		selector->forceLinear = true;
		selector->cycleOnClick = true;
		cvRow(pattern, Pattern::FREQUENCY, Pattern::FREQ_CV, pattern ? &pattern->cv[Pattern::FREQUENCY] : nullptr, 1, "Frequency");
		cvRow(pattern, Pattern::SPEED, Pattern::SPEED_CV, pattern ? &pattern->cv[Pattern::SPEED] : nullptr, 2, "Speed");
		cvRow(pattern, Pattern::HUE, Pattern::HUE_CV, pattern ? &pattern->cv[Pattern::HUE] : nullptr, 3, "Hue");

		auto* resolution = new Choice;
		resolution->box = math::Rect(Vec(inset, lowerChoiceY), Vec(box.size.x - 2.f * inset, choiceHeight));
		resolution->label = [pattern] {
			const auto project = currentProjectFormat();
			if (project.master >= 0) {
				return string::f(project.halfPreview ? "Live 1/2  %s" : "Master  %s", megapixelLabel(project.size).c_str());
			}
			const int mode = pattern ? pattern->resolutionMode() : 0;
			const Size size = pattern ? pattern->resolution() : presets[0].size;
			return string::f("%s  %s", mode == freeMode ? "Free" : presets[mode].ratio, megapixelLabel(size).c_str());
		};
		if (pattern)
			resolution->open = [pattern] { if (currentProjectFormat().master < 0) openResolutions(pattern); };
		addChild(resolution);
		videoOut();
	}

	void draw(const DrawArgs& args) override {
		VideoNode::draw(args);
		auto* pattern = static_cast<Pattern*>(module);
		const char* labels[] = {"Rings", "Stripes", "Grid"};
		const int shape = pattern ? clamp(static_cast<int>(std::round(pattern->cv[Pattern::SHAPE].value(
			pattern->getParam(Pattern::SHAPE).getValue()))), 0, 2) : 0;
		drawText(args.vg, Vec(80.f, rowY(0)), labels[shape], 11.f, NVG_ALIGN_LEFT, brandRed(), "ShareTechMono-Regular.ttf");
		const auto size = currentProjectFormat().canvas(pattern ? pattern->resolution() : presets[0].size);
		drawText(args.vg, Vec(box.size.x / 2.f, lowerChoiceY - 9.f), string::f("%d × %d px", size.width, size.height),
			10.f, NVG_ALIGN_CENTER, panelInk(), "ShareTechMono-Regular.ttf");
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (!evaluator)
			evaluator = std::make_unique<PatternEvaluator>(*static_cast<Pattern*>(module));
		return evaluator->render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}
};

inline void parameterMenu(Module* module, int param, const std::vector<std::string>& labels);

static bool feedbackSamples(Module* module,int port) {
	return module && !module->isBypassed() &&
		(port==Feedback::IMAGE || port==Feedback::MASK || port==Feedback::RETURN_IN);
}

// One pair of history textures per playback session. OUT advances once per
// project frame. SEND only exposes the previous frame, even when OUT is read first.
struct FeedbackEvaluator final : CachedVideoEvaluator<Feedback::OUTPUTS> {
	Feedback& module;
	bool samplesOnly(int port,const GraphSnapshot&) const override { return feedbackSamples(&module,port); }
	VideoEvaluator& dispatch;
	std::array<RenderTarget, 2> targets;
	int last = 0;
	GLuint history = 0;
	double historyTime = 0.;
	double resetTime = std::numeric_limits<double>::quiet_NaN();
	unsigned resetRevision = 0;

	explicit FeedbackEvaluator(Feedback& source, VideoEvaluator* live = nullptr)
		: module(source), dispatch(live ? *live : *this) {}

	bool acceptsVideoInput(int port) const override {
		return port == Feedback::IMAGE || port == Feedback::MASK || port == Feedback::RETURN_IN;
	}

	Frame evaluate(const RenderContext& context, int output) override {
		auto* feedback = &module;
		// The DSP counts reset edges at sample rate. Consume them on the first
		// request for either outlet so a pulse between frames cannot be lost.
		if (resetTime != context.time) {
			resetTime = context.time;
			const auto revision = feedback->effectReset.revision.load(std::memory_order_relaxed);
			if (revision != resetRevision) {
				resetRevision = revision;
				history = 0;
			}
		}
		// SEND only reads the previous buffer. Never pull the return from this branch.
		if (output == Feedback::SEND) {
			const auto previous = targets[last].texture;
			return history && previous.id == history && !feedback->isBypassed()
				? Frame{previous, nullptr} : Frame{};
		}
		const Frame image = readSampledVideo(GraphInput{feedback->graphId(), Feedback::IMAGE}, context);
		if (!image.texture.id || feedback->isBypassed()) {
			history = 0;
			return image;
		}
		const Size size = image.texture.size;
		const Texture previous = targets[last].texture;
		// Cache SEND before swapping buffers, even if a monitor reads it after OUT.
		dispatch.render(context, Feedback::SEND);
		auto& target = targets[1 - last];
		if (!target.resize(size))
			return {{}, "Could not allocate the video frame"};
		const double elapsed = context.time - historyTime;
		const bool hasHistory = history && previous.id == history && previous.size == size && elapsed > 0. && elapsed < .5;
		Texture loop = previous;
		Frame mask;
		if (hasHistory) {
			mask = readSampledVideo(GraphInput{feedback->graphId(), Feedback::MASK}, context);
			if (mask.error)
				return mask;
			bool patched = false;
			const Frame returned = readSampledVideo(GraphInput{feedback->graphId(), Feedback::RETURN_IN}, context, &patched);
			if (patched && returned.texture.id && returned.texture.id != target.texture.id)
				loop = returned.texture;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		const float referenceFrames = hasHistory ? static_cast<float>(elapsed * 60.) : 1.f;
		const auto value = [feedback](int index) { return feedback->cv[index].value(feedback->getParam(index).getValue()); };
		const float mix = hasHistory ? std::pow(value(Feedback::MIX), referenceFrames) : 0.f;
		context.program.draw(Pass::Feedback, size, image.texture, hasHistory ? loop : Texture{}, feedback->mixMode(),
			mix, value(Feedback::ROTATE) * 0.017453293f * referenceFrames, std::pow(value(Feedback::ZOOM), referenceFrames), 0.f, mask.texture);
		last = 1 - last;
		history = target.texture.id;
		historyTime = context.time;
		return {target.texture, nullptr};
	}
};

struct FeedbackPanel : VideoNode {
	std::unique_ptr<FeedbackEvaluator> evaluator;
	bool samplesOnly(int port,const GraphSnapshot&) const override { return feedbackSamples(module,port); }

	FeedbackPanel(Feedback* feedback) : VideoNode(feedback, 12, "Feedback") {
		controls(3);
		cvRow(feedback, Feedback::MIX, Feedback::MIX_CV, feedback ? &feedback->cv[Feedback::MIX] : nullptr, 0, "Mix");
		cvRow(feedback, Feedback::ROTATE, Feedback::ROTATE_CV, feedback ? &feedback->cv[Feedback::ROTATE] : nullptr, 1, "Rotation");
		cvRow(feedback, Feedback::ZOOM, Feedback::ZOOM_CV, feedback ? &feedback->cv[Feedback::ZOOM] : nullptr, 2, "Zoom");
		auto* mode = createWidget<BlendStripButton>(Vec(inset, 151.f));
		mode->box.size = Vec(box.size.x - 2.f * inset, 20.f);
		mode->label = [feedback] { return "MIX  ·  " + blendModes[feedback ? feedback->mixMode() : 0]; };
		mode->fire = [feedback] { if (feedback) parameterMenu(feedback, Feedback::MODE, blendModes); };
		addChild(mode);
		addChild(new Caption(Vec(90, 193), "FEEDBACK INSERT"));
		addChild(new Section({Vec(27, 207), Vec(60, ioHeight)}, Section::OutputArea));
		addChild(new Section({Vec(93, 207), Vec(60, ioHeight)}, Section::InputArea));
		addOutput(createOutputCentered<VideoPort>(Vec(57, 227), module, Feedback::SEND));
		addInput(createInputCentered<VideoPort>(Vec(123, 227), module, Feedback::RETURN_IN));
		addChild(new Caption(Vec(57, 248), "SEND", NVG_ALIGN_CENTER, true));
		addChild(new Caption(Vec(123, 248), "RTN"));
		inputSection(3);
		videoIn(Feedback::IMAGE);
		videoIn(Feedback::MASK, 1, "MASK");
		signalIn(Feedback::RESET, 2, "RESET");
		videoOut();
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (!evaluator)
			evaluator = std::make_unique<FeedbackEvaluator>(*static_cast<Feedback*>(module), this);
		return evaluator->render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}
};

// Only monitors patched to the same output as an exporting recorder opt in.
Frame offlinePreview(PortWidget* input);

struct Preview : widget::OpenGlWidget {
	VideoProgram program;
	PortWidget* input = nullptr;
	std::function<Frame(const RenderContext&)> source;
	Frame frame;
	bool fullscreen = false;

	Frame readSource(const RenderContext& context) {
		if ((!input || !input->module) && !source)
			return {};
		if (!program.initialize())
			return {{}, "Video shader could not start"};
		if (source)
			return source(context);
		if (auto* monitor=dynamic_cast<Monitor*>(input->module)) {
			auto offline=offlinePreview(input);
			if (offline.texture.id) return offline;
			return readSampledVideo({monitor->graphId(),0},context);
		}
		return readVideo(input, context);
	}

	void drawFramebuffer() override {
		ScopedGlState state;
		const Vec viewport = getFramebufferSize();
		const RenderContext context{program, APP->window->getFrameTime()};
		frame = readSource(context);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, state.drawFramebuffer);
		glViewport(0, 0, viewport.x, viewport.y);
		if (fullscreen)
			glClearColor(0.f, 0.f, 0.f, 1.f);
		else
			glClearColor(0.022f, 0.038f, 0.045f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		if (!frame.texture.id)
			return;

		const Size size = frame.texture.size;
		const float scale = std::min(viewport.x / size.width, viewport.y / size.height);
		const int width = std::max(1, static_cast<int>(size.width * scale));
		const int height = std::max(1, static_cast<int>(size.height * scale));
		glViewport((viewport.x - width) / 2, (viewport.y - height) / 2, width, height);
		program.draw(Pass::Preview, size, frame.texture);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		program.release();
		OpenGlWidget::onContextDestroy(event);
	}
};

struct VideoHoverPreview : widget::TransparentWidget {
	VideoHoverPreview** owner;
	Preview* preview = new Preview;
	const double enteredAt = system::getTime();
	bool ready = false;

	explicit VideoHoverPreview(VideoHoverPreview*& slot) : owner(&slot) {
		box.size = Vec(174, 114);
		preview->box = math::Rect(Vec(5, 5), Vec(164, 87));
		slot = this;
		preview->fullscreen = true;
		addChild(preview);
	}

	~VideoHoverPreview() override {
		if (owner)
			*owner = nullptr;
	}

	static void close(VideoHoverPreview*& slot) {
		if (!slot)
			return;
		slot->owner = nullptr;
		slot->preview->source = {};
		slot->requestDelete();
		slot = nullptr;
	}

	void step() override {
		if (!owner)
			return;
		if (!settings::tooltips || APP->event->getDraggedWidget()) {
			close(*owner);
			return;
		}
		const auto mouse = APP->scene->getMousePos();
		const auto area = APP->scene->box.size;
		box.pos = Vec(clamp(mouse.x - box.size.x / 2.f, 4.f, std::max(4.f, area.x - box.size.x - 4.f)),
			std::max(4.f, mouse.y - box.size.y - 16.f));
		ready = system::getTime() - enteredAt >= .25;
		if (ready) {
			TransparentWidget::step();
			// Rack can defer new framebuffers under load. Prime the first image
			// before displaying the tooltip's resolution or no-signal message.
			if (!preview->getFramebuffer() && glfwGetCurrentContext())
				preview->render();
		}
	}

	void draw(const DrawArgs& args) override {
		if (!ready || !owner)
			return;
		auto* vg = args.vg;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.f, 0.f, box.size.x, box.size.y, 5.f);
		nvgFillColor(vg, themed(0xe9e9e8, 0x242425));
		nvgFill(vg);
		nvgStrokeColor(vg, themed(0xa3a3a3, 0x555557));
		nvgStrokeWidth(vg, .8f);
		nvgStroke(vg);
		TransparentWidget::draw(args);
		const auto& frame = preview->frame;
		const std::string info = frame.texture.id ? sizeLabel(frame.texture.size) : (frame.error ? "Video error" : "No video frame");
		drawText(vg, Vec(box.size.x / 2.f, 103.f), info, 10.f, NVG_ALIGN_CENTER, panelInk(), "ShareTechMono-Regular.ttf");
	}
};

VideoPort::~VideoPort() { closeHoverPreview(); }

void VideoPort::closeHoverPreview() {
	VideoHoverPreview::close(hoverPreview);
}

void VideoPort::onEnter(const EnterEvent& event) {
	SignalPort::onEnter(event);
	if (kind == VideoKind::Vector)
		return;
	if (type != engine::Port::OUTPUT || !module || !settings::tooltips || APP->event->getDraggedWidget() || hoverPreview)
		return;
	new VideoHoverPreview(hoverPreview);
	hoverPreview->preview->source = [this](const RenderContext& context) {
		auto* node = getAncestorOfType<VideoNode>();
		return module && node ? node->render(context, portId) : Frame{};
	};
	APP->scene->addChild(hoverPreview);
}

void VideoPort::onLeave(const LeaveEvent& event) {
	closeHoverPreview();
	SignalPort::onLeave(event);
}

void VideoPort::onDragStart(const DragStartEvent& event) {
	closeHoverPreview();
	SignalPort::onDragStart(event);
}

struct FullscreenPreview : widget::OpaqueWidget {
	const int64_t moduleId;
	const bool wasFullscreen;
	Preview* preview = new Preview;
	bool closing = false;

	explicit FullscreenPreview(int64_t id)
		: moduleId(id), wasFullscreen(APP->window->isFullScreen()) {
		box.size = APP->scene->box.size;
		preview->box.size = box.size;
		preview->fullscreen = true;
		addChild(preview);
	}

	void close() {
		if (closing)
			return;
		closing = true;
		APP->window->setFullScreen(wasFullscreen);
		requestDelete();
	}

	void step() override {
		auto* monitor = APP->scene->rack->getModule(moduleId);
		preview->input = monitor ? monitor->getInput(0) : nullptr;
		if (!monitor) {
			close();
			return;
		}
		box.size = APP->scene->box.size;
		preview->box.size = box.size;
		OpaqueWidget::step();
	}

	void draw(const DrawArgs& args) override {
		nvgBeginPath(args.vg);
		nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
		nvgFillColor(args.vg, rgb(0x000000));
		nvgFill(args.vg);
		OpaqueWidget::draw(args);
		if (!preview->frame.texture.id) {
			const char* status = preview->frame.error ? preview->frame.error : "Connect a video source";
			drawText(args.vg, box.size.div(2.f), status, 16.f, NVG_ALIGN_CENTER, rgb(0xf4f3ef), "Nunito-Bold.ttf");
		}
	}

	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT)
			close();
		e.consume(this);
	}

	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS && e.key == GLFW_KEY_ESCAPE)
			close();
		e.consume(this);
	}

	void onHoverKey(const HoverKeyEvent& e) override {
		if (e.action == GLFW_PRESS && e.key == GLFW_KEY_ESCAPE)
			close();
		e.consume(this);
		e.stopPropagating();
	}
};

struct PixelPreviewWindow {
	GLFWwindow* handle = nullptr;
	Size canvas;

	NVGcontext* overlay = nullptr;
	int font = -1;
	enum Hit { None, Title, Minimize, Close };
	Hit pressed = None;
	double anchorX = 0, anchorY = 0;

	struct Bar {
		int width, height;
		int buttonWidth;
		Hit hit(double x, double y) const {
			if (x < 0 || x >= width || y < 0 || y >= height)
				return None;
			if (x >= width - buttonWidth)
				return Close;
			if (x >= width - 2 * buttonWidth)
				return Minimize;
			return Title;
		}
	};

	Bar bar() const {
		int width, height;
		glfwGetWindowSize(handle, &width, &height);
		float scaleX, scaleY;
		glfwGetWindowContentScale(handle, &scaleX, &scaleY);
		return {width, std::min(height, int(32 * scaleY)), std::min(width / 3, int(42 * scaleX))};
	}

	void mouseButton(int action, double x, double y) {
		const Hit hit = bar().hit(x, y);
		if (action == GLFW_PRESS) {
			pressed = hit;
			anchorX = x;
			anchorY = y;
			return;
		}
		const Hit previous = pressed;
		pressed = None;
		if (previous == hit && hit == Close)
			glfwSetWindowShouldClose(handle, GLFW_TRUE);
		else if (previous == hit && hit == Minimize)
			glfwIconifyWindow(handle);
	}

	void drawBar(int pixelWidth, int pixelHeight) {
		double x, y;
		glfwGetCursorPos(handle, &x, &y);
		const Bar layout = bar();
		Hit hover = layout.hit(x, y);
		if (pressed == Title) {
			int left, top;
			glfwGetWindowPos(handle, &left, &top);
			if (x != anchorX || y != anchorY)
				glfwSetWindowPos(handle, left + int(std::round(x - anchorX)), top + int(std::round(y - anchorY)));
			hover = Title;
		}
		else if (hover == None || !glfwGetWindowAttrib(handle, GLFW_HOVERED))
			return;

		if (!overlay) {
			overlay = nvgCreateGL2(NVG_ANTIALIAS);
			if (!overlay)
				return;
			const auto path = asset::plugin(pluginInstance, "res/brand/Oxanium-SemiBold.ttf");
			font = nvgCreateFont(overlay, "title", path.c_str());
		}
		int width, height;
		glfwGetWindowSize(handle, &width, &height);
		glViewport(0, 0, pixelWidth, pixelHeight);
		nvgBeginFrame(overlay, width, height, float(pixelWidth) / width);
		const float h = layout.height, w = layout.buttonWidth;
		const float titleWidth = width - 2 * w;
		const auto fill = [&](float left, float span, NVGcolor color) {
			nvgBeginPath(overlay);
			nvgRect(overlay, left, 0, span, h);
			nvgFillColor(overlay, color);
			nvgFill(overlay);
		};
		fill(0, width, nvgRGBA(22, 22, 24, 226));
		fill(0, std::min(titleWidth, h * .12f), brandRed());
		if (hover == Close)
			fill(width - w, w, brandRed());
		else if (hover == Minimize)
			fill(titleWidth, w, nvgRGB(70, 70, 72));
		const auto white = nvgRGB(250, 250, 250);
		if (font >= 0) {
			nvgFontFaceId(overlay, font);
			nvgFontSize(overlay, h * .43f);
			nvgTextAlign(overlay, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			const auto size = string::f("%d × %d", canvas.width, canvas.height);
			const auto title = "SIGNAL CULT MONITOR    " + size;
			const float available = titleWidth - h * .8f;
			const auto& label = nvgTextBounds(overlay, 0, 0, title.c_str(), nullptr, nullptr) <= available ? title : size;
			if (nvgTextBounds(overlay, 0, 0, label.c_str(), nullptr, nullptr) <= available) {
				nvgFillColor(overlay, white);
				nvgText(overlay, h * .4f, h * .5f, label.c_str(), nullptr);
			}
		}
		const float r = std::min(w, h) * .16f;
		const float cx = width - w / 2, cy = h / 2;
		nvgBeginPath(overlay);
		nvgMoveTo(overlay, cx - w - r, cy);
		nvgLineTo(overlay, cx - w + r, cy);
		nvgMoveTo(overlay, cx - r, cy - r);
		nvgLineTo(overlay, cx + r, cy + r);
		nvgMoveTo(overlay, cx - r, cy + r);
		nvgLineTo(overlay, cx + r, cy - r);
		nvgStrokeColor(overlay, white);
		nvgStrokeWidth(overlay, std::max(1.f, h * .05f));
		nvgStroke(overlay);
		nvgEndFrame(overlay);
		glDisable(GL_BLEND);
	}

	~PixelPreviewWindow() { close(); }

	void close() {
		pressed = None;
		if (overlay) {
			auto* previous = glfwGetCurrentContext();
			glfwMakeContextCurrent(handle);
			nvgDeleteGL2(overlay);
			overlay = nullptr;
			glfwMakeContextCurrent(previous);
		}
		if (handle)
			glfwDestroyWindow(handle);
		handle = nullptr;
		canvas = {};
	}

	bool open(GLFWwindow* main, Size initial) {
		glfwDefaultWindowHints();
		glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
		glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
		glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
		glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);
		handle = glfwCreateWindow(initial.width, initial.height, "Signal Cult Monitor", nullptr, main);
		glfwDefaultWindowHints();
		if (!handle)
			return false;

		glfwSetWindowUserPointer(handle, this);
		glfwSetMouseButtonCallback(handle, [](GLFWwindow* window, int button, int action, int) {
			if (button != GLFW_MOUSE_BUTTON_LEFT)
				return;
			double x, y;
			glfwGetCursorPos(window, &x, &y);
			static_cast<PixelPreviewWindow*>(glfwGetWindowUserPointer(window))->mouseButton(action, x, y);
		});
		glfwSetKeyCallback(handle, [](GLFWwindow* window, int key, int, int action, int) {
			if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
				glfwSetWindowShouldClose(window, GLFW_TRUE);
		});
		int x = 0, y = 0;
		glfwGetWindowPos(main, &x, &y);
		glfwSetWindowPos(handle, x + 36, y + 44);
		setCanvas(initial);
		glfwMakeContextCurrent(handle);
		glfwSwapInterval(0);
		glfwMakeContextCurrent(main);
		glfwShowWindow(handle);
		return true;
	}

	void setCanvas(Size size) {
		if (canvas != size) {
			canvas = size;
			const auto title = string::f("Signal Cult Monitor - %d x %d", canvas.width, canvas.height);
			glfwSetWindowTitle(handle, title.c_str());
		}
		int logicalWidth = 0, logicalHeight = 0, pixelsWide = 0, pixelsHigh = 0;
		glfwGetWindowSize(handle, &logicalWidth, &logicalHeight);
		glfwGetFramebufferSize(handle, &pixelsWide, &pixelsHigh);
		if (pixelsWide < 1 || pixelsHigh < 1)
			return;
		const int width = std::max(1, static_cast<int>(std::lround(double(logicalWidth) * canvas.width / pixelsWide)));
		const int height = std::max(1, static_cast<int>(std::lround(double(logicalHeight) * canvas.height / pixelsHigh)));
		if (width != logicalWidth || height != logicalHeight)
			glfwSetWindowSize(handle, width, height);
	}

	void present(GLFWwindow* main, VideoProgram& program, Texture texture) {
		if (glfwGetWindowAttrib(handle, GLFW_ICONIFIED))
			return;
		int width = 0, height = 0;
		glfwGetFramebufferSize(handle, &width, &height);
		if (!width || !height)
			return;

		// The framebuffer belongs to the preview window. The video texture is
		// shared with Rack and must finish its reads before Rack can reuse it.
		const bool fences = glFenceSync && glWaitSync && glDeleteSync;
		GLsync ready = nullptr;
		if (texture.id) {
			if (fences)
				ready = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
			if (ready)
				glFlush();
			else
				glFinish();
		}
		glfwMakeContextCurrent(handle);
		if (ready) {
			glWaitSync(ready, 0, GL_TIMEOUT_IGNORED);
			glDeleteSync(ready);
		}
		glViewport(0, 0, width, height);
		glClearColor(0.f, 0.f, 0.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		if (texture.id) {
			const double scale = std::min(double(canvas.width) / texture.size.width, double(canvas.height) / texture.size.height);
			const int fittedWidth = std::min(canvas.width, std::max(1, static_cast<int>(std::lround(texture.size.width * scale))));
			const int fittedHeight = std::min(canvas.height, std::max(1, static_cast<int>(std::lround(texture.size.height * scale))));
			glViewport((width - fittedWidth) / 2, (height - fittedHeight) / 2, fittedWidth, fittedHeight);
			program.draw(Pass::Preview, texture.size, texture);
		}
		GLsync done = nullptr;
		if (texture.id) {
			if (fences)
				done = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
			if (done)
				glFlush();
			else
				glFinish();
		}
		drawBar(width, height);
		glfwSwapBuffers(handle);
		glfwMakeContextCurrent(main);
		if (done) {
			glWaitSync(done, 0, GL_TIMEOUT_IGNORED);
			glDeleteSync(done);
		}
	}
};

struct MonitorPanel : Panel, VideoConsumer {
	bool samplesOnly(int port,const GraphSnapshot&) const override {
		return module && !module->isBypassed() && port==0;
	}
#ifdef SC_VECTOR_PROBE
	void checkVectors();
#endif
	Preview* preview = nullptr;
	PixelPreviewWindow detached;
	bool requestWindow = false;
	bool windowFailed = false;

	MonitorPanel(Monitor* monitor) : Panel(monitor, 24, "Monitor") {
		addChild(new Section({Vec(inset, bodyTop), Vec(336, 219)}, Section::Glass));
		inputSection(1);
		auto* input = videoIn(0);
		preview = new Preview;
		preview->box = math::Rect(Vec(16, bodyTop + 4), Vec(328, 186));
		preview->input = input;
		addChild(preview);
		auto* fullscreen = new Choice;
		fullscreen->box = math::Rect(Vec(237, footerChoiceY), Vec(111, choiceHeight));
		fullscreen->menuIndicator = false;
		fullscreen->label = [] { return "FULLSCREEN"; };
		fullscreen->open = [this] { openFullscreen(); };
		addChild(fullscreen);
		auto* window = new Choice;
		window->box = math::Rect(Vec(116, footerChoiceY), Vec(111, choiceHeight));
		window->menuIndicator = false;
		window->label = [] { return "WINDOW 1:1"; };
		window->open = [this] { openWindow(); };
		addChild(window);
	}

	void openWindow() {
		if (!module)
			return;
		if (detached.handle) {
			glfwRestoreWindow(detached.handle);
			glfwFocusWindow(detached.handle);
		}
		else {
			requestWindow = true;
		}
	}

	void step() override {
		Panel::step();
#ifdef SC_VECTOR_PROBE
		checkVectors();
#endif
		if (detached.handle && glfwWindowShouldClose(detached.handle))
			detached.close();
		if (!requestWindow && !detached.handle)
			return;
		GLFWwindow* main = APP->window ? APP->window->win : nullptr;
		if (!main || glfwGetCurrentContext() != main)
			return;
		ScopedGlState state;
		const RenderContext context{preview->program, APP->window->getFrameTime()};
		const auto frame = preview->readSource(context);
		const Size source = frame.texture.id ? frame.texture.size : (detached.canvas.width ? detached.canvas : Size{640, 360});
		const Size canvas = context.format.canvas(source);
		if (requestWindow) {
			requestWindow = false;
			windowFailed = !detached.open(main, canvas);
		}
		if (detached.handle) {
			detached.setCanvas(canvas);
			detached.present(main, preview->program, frame.texture);
		}
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		detached.close();
		requestWindow = false;
		Panel::onContextDestroy(event);
	}

	void openFullscreen() {
		if (!module || module->id < 0 || APP->scene->getFirstDescendantOfType<FullscreenPreview>())
			return;
		auto* overlay = new FullscreenPreview(module->id);
		APP->scene->addChild(overlay);
		APP->event->setSelectedWidget(overlay);
		APP->window->setFullScreen(true);
	}

	void appendContextMenu(ui::Menu* menu) override {
		Panel::appendContextMenu(menu);
		menu->addChild(createMenuItem("Fullscreen preview", "", [this] { openFullscreen(); }));
		menu->addChild(createMenuItem("Open 1:1 preview window", "", [this] { openWindow(); }));
	}

	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		const Frame& frame = preview->frame;
		const std::string info = windowFailed ? "Could not open the preview window" : frame.texture.id ? sizeLabel(frame.texture.size)
			: (frame.error ? frame.error : "Connect a video source");
		drawText(args.vg, Vec(box.size.x / 2, 264), info, 11.f, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
	}
};

} // namespace video

#include "module_evaluator.hpp"
#include "raster.hpp"
#include "effects.hpp"
#include "scatter.hpp"
#include "tile_sampler.hpp"
#include "flow_field.hpp"
#include "relief.hpp"
#include "islands.hpp"
#include "reaction_diffusion.hpp"
#include "media_panel.hpp"
#include "channels.hpp"
#include "color_source.hpp"
#include "tone_map.hpp"
#include "vector_modules.hpp"
#include "mesh.hpp"
#include "blend_plus.hpp"
#include "video_to_signal.hpp"
#include "signal_to_video.hpp"
#include "broken_fm.hpp"
#include "video_synth.hpp"
#include "shape_noise.hpp"
#include "trace_interference.hpp"
#include "raster_rupture.hpp"
#include "crt_sim.hpp"
#include "bucket_rot.hpp"
#include "grid_rot.hpp"
#include "tone_panel.hpp"
#include "ramps_shaper.hpp"
#include "pixelate.hpp"
#include "volume.hpp"
#include "recorder_panel.hpp"
#include "format_master_panel.hpp"
#include "displacement.hpp"
#include "studio.hpp"
#include "splice.hpp"
#include "sharing_panel.hpp"
#ifdef SC_TAKE_LAB
#include "take_lab.hpp"
#endif

#include "plate.hpp"
#include "vector_text.hpp"
#include "replay_evaluators.hpp"
void registerVideo(rack::Plugin* plugin) {
#ifdef SC_COMBINED
    constexpr const char* plateSlug = "Plate8P";
#else
    constexpr const char* plateSlug = "Plate";
#endif
	using namespace video;
	pluginInstance = plugin;
#ifdef SC_TAKE_LAB
	plugin->addModel(createModel<TakeLab, TakePanel>("TakeLab"));
#endif
	plugin->addModel(createModel<FormatMaster, FormatMasterPanel>("FormatMaster"));
	plugin->addModel(createModel<Pattern, PatternPanel>("Pattern"));
	plugin->addModel(createModel<ColorSource, ColorSourcePanel>("ColorSource"));
	plugin->addModel(createModel<VectorText, VectorTextPanel>("VectorText"));
	plugin->addModel(createModel<VectorShape, VectorShapePanel>("VectorShape"));
	plugin->addModel(createModel<VectorArray, VectorArrayPanel>("VectorArray"));
	plugin->addModel(createModel<VectorTransform, VectorTransformPanel>("VectorTransform"));
	plugin->addModel(createModel<VectorRender, VectorRenderPanel>("VectorRender"));
	plugin->addModel(createModel<TimeField, StudioPanel<TimeField>>("TimeField"));
	plugin->addModel(createModel<Filter, StudioPanel<Filter>>("Filter"));
	plugin->addModel(createModel<Composite, StudioPanel<Composite>>("Composite"));
	plugin->addModel(createModel<Warp, WarpPanel>("Warp"));
	plugin->addModel(createModel<DistanceTransform, DistanceTransformPanel>("DistanceTransform"));
	plugin->addModel(createModel<Feedback, FeedbackPanel>("Feedback"));
	plugin->addModel(createModel<Monitor, MonitorPanel>("Monitor"));
	plugin->addModel(createModel<Splice, SplicePanel>("Splice"));
	plugin->addModel(createModel<VideoSend, SharingPanel<true>>("VideoSend"));
	plugin->addModel(createModel<VideoReceive, SharingPanel<false>>("VideoReceive"));
	plugin->addModel(createModel<ImageEffect<Pass::Blend>, ImageEffectPanel<Pass::Blend>>("Blend"));
	plugin->addModel(createModel<BlendPlus, BlendPlusPanel>("BlendPlus"));
	plugin->addModel(createModel<ImageEffect<Pass::Key>, ImageEffectPanel<Pass::Key>>("Key"));
	plugin->addModel(createModel<ImageEffect<Pass::Transform>, ImageEffectPanel<Pass::Transform>>("Transform"));
	plugin->addModel(createModel<Scatter, ScatterPanel>("Scatter"));
	plugin->addModel(createModel<TileSampler, TileSamplerPanel>("TileSampler"));
	plugin->addModel(createModel<VideoQuantizer, VideoQuantizerPanel>("VideoQuantizer"));
	plugin->addModel(createModel<ReactionDiffusion, ReactionDiffusionPanel>("ReactionDiffusion"));
	plugin->addModel(createModel<FlowField, FlowFieldPanel>("FlowField"));
	plugin->addModel(createModel<Relief, ReliefPanel>("Relief"));
	plugin->addModel(createModel<Islands, IslandsPanel>("Islands"));
	plugin->addModel(createModel<Media, MediaPanel>("Media"));
	plugin->addModel(createModel<Recorder, RecorderPanel>("Recorder"));
	plugin->addModel(createModel<ChannelSplit, ChannelSplitPanel>("ChannelSplit"));
	plugin->addModel(createModel<ChannelJoin, ChannelJoinPanel>("ChannelJoin"));
	plugin->addModel(createModel<VideoToSignal, VideoToSignalPanel>("VideoToSignal"));
	plugin->addModel(createModel<SignalToVideo, SignalToVideoPanel>("SignalToVideo"));
	plugin->addModel(createModel<ImageEffect<Pass::Grade>, ImageEffectPanel<Pass::Grade>>("Grade"));
	plugin->addModel(createModel<Curves, CurvesPanel>("Curves"));
	plugin->addModel(createModel<ColorRamp, ColorRampPanel>("ColorRamp"));
	plugin->addModel(createModel<BrokenFm, BrokenFmPanel>("BrokenFM"));
	plugin->addModel(createModel<Coordinates, VideoGeneratorPanel<Coordinates>>("Coordinates"));
	plugin->addModel(createModel<Volume<true>, VolumePanel<true>>("Fractal"));
	plugin->addModel(createModel<Volume<false>, VolumePanel<false>>("DistanceField3D"));
	plugin->addModel(createModel<FastBlur, FastBlurPanel>("FastBlur"));
	plugin->addModel(createModel<Pixelate, PixelatePanel>("Pixelate"));
	plugin->addModel(createModel<TransferFunction, TransferFunctionPanel>("TransferFunction"));
	plugin->addModel(createModel<FieldOscillator, FieldOscillatorPanel>("FieldOscillator"));
	plugin->addModel(createModel<ColorSynth, VideoGeneratorPanel<ColorSynth>>("ColorSynth"));
	plugin->addModel(createModel<DistanceField, VideoGeneratorPanel<DistanceField>>("DistanceField"));
	plugin->addModel(createModel<SdfBoolean, VideoGeneratorPanel<SdfBoolean>>("SdfBoolean"));
	plugin->addModel(createModel<Noise, VideoGeneratorPanel<Noise>>("Noise"));
	plugin->addModel(createModel<VectorScope, VectorScopePanel>("VectorScope"));
	plugin->addModel(createModel<InterferenceField, VideoGeneratorPanel<InterferenceField>>("InterferenceField"));
	plugin->addModel(createModel<RasterRupture, RasterRupturePanel>("RasterRupture"));
	plugin->addModel(createModel<GridRot, GridRotPanel>("GridRot"));
	plugin->addModel(createModel<BucketRot, BucketRotPanel>("BucketRot"));
	plugin->addModel(createModel<CrtSim, CrtSimPanel>("CrtSim"));
	plugin->addModel(createModel<Mesh, MeshPanel>("Mesh"));
    plugin->addModel(createModel<videoPlates::Plate, videoPlates::Panel>(plateSlug));
}

#ifndef SC_COMBINED
#ifdef _WIN32
__declspec(dllexport)
#endif
void init(rack::Plugin* plugin) {
    registerVideo(plugin);
}
#endif
