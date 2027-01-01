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
#include "monitor_window.hpp"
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
		if (!std::isfinite(phase))
			phase = 0.0;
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

	void onBypass(const BypassEvent& event) override {
		ResettableEffect<CvModule<3>>::onBypass(event);
		++effectReset.revision;
	}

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
		if(!queries.empty() && glfwGetCurrentContext())glDeleteQueries(queries.size(),queries.data());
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
		struct Finish { bool& active; ~Finish() { active = false; } } finish{outlet.rendering};
		TargetAccounting accounting(targetBytes);
		// Feedback may revisit a different outlet of this same node.
		GpuMeter::Scope timing(profileGpu && !context.offline && !meter.recording?&meter:nullptr);
		outlet.frame = renderNode(context, output);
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
	using Endpoints = std::tuple<int64_t, int, int64_t, int>;
	std::vector<Endpoints> cables;

	static Endpoints endpoints(app::CableWidget* cable) {
		auto* in = cable->inputPort;
		auto* out = cable->outputPort;
		return {in->module ? in->module->id : -1, in->portId,
			out->module ? out->module->id : -1, out->portId};
	}

	// A stacked input can stay connected without a port change event.
	// Compare complete cables in Rack order once per UI frame, without
	// rebuilding the graph or allocating on every downstream read.
	bool matches(widget::Widget* container) const {
		size_t i = 0;
		for (auto* child : container->children) {
			auto* cable = dynamic_cast<app::CableWidget*>(child);
			if (!cable || !cable->isComplete()) continue;
			if (i == cables.size() || cables[i++] != endpoints(cable)) return false;
		}
		return i == cables.size();
	}

	static const LiveRoutes& current() {
		static thread_local LiveRoutes routes;
		static thread_local app::RackWidget* owner = nullptr;
		static thread_local uint64_t captured = 0;
		auto* rack = APP->scene->rack;
		const auto revision = StyledModule::graphRevision.load();
		static thread_local double checkedFrame = -1;
		static thread_local size_t childCount = 0;
		auto* container = rack->getCableContainer();
		const double frame = APP->window->getFrameTime();
		const bool checked = checkedFrame == frame && childCount == container->children.size();
		checkedFrame = frame;
		childCount = container->children.size();
		if (owner == rack && captured == revision && (checked || routes.matches(container)))
			return routes;
#ifdef SC_PERF_TEST
		++videoCableScans;
#endif
		LiveRoutes next;
		for (auto* cable : rack->getCompleteCables()) {
			next.cables.push_back(endpoints(cable));
			auto* in = cable->inputPort;
			if (!dynamic_cast<VideoPorts*>(in->module))
				continue;
			GraphInput input{in->module->id, in->portId};
			auto* out = dynamic_cast<VideoPort*>(cable->outputPort);
			// Even a video sender delivers ordinary Rack voltages to CV,
			// gate and audio destinations. Only two video jacks form a graph edge.
			if (!out || !dynamic_cast<VideoPort*>(in))
				next.lanes.insert(input);
			else if (!out->module || !out->getAncestorOfType<VideoNode>())
				next.invalid.insert(input);
			else if (!next.graph.source(input) &&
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

static Frame readAnalogPort(VideoPort*,const RenderContext&);
static constexpr char needVector[] = "Rack voltage: VEC required";
static constexpr char needDistance[] = "Rack voltage: DIST required";
static Frame readGraphInput(GraphInput key, const RenderContext& context, bool* patched) {
	if (patched) *patched = false;
	const auto* replay = context.offline;
	const auto* live = replay ? nullptr : &LiveRoutes::current();
	const auto& graph = replay ? replay->graph : live->graph;
	const auto* output = graph.source(key);
	if (live && (live->lanes.count(key) || output)) {
		auto* panel=APP->scene->rack->getModule(key.module);
		auto* port=panel ? dynamic_cast<VideoPort*>(panel->getInput(key.port)) : nullptr;
		auto* m=port ? dynamic_cast<VideoPorts*>(port->module) : nullptr;
		if (port && !port->acceptsAnalog() && !output) {
			if (patched) *patched = true;
			return {{}, port->kind == VideoKind::Vector ? needVector : needDistance};
		}
		if (port && m && port->acceptsAnalog() && (!output || port->forcedAnalog())) {
			if (patched) *patched=true;
			return readAnalogPort(port,context);
		}
	}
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
	auto* dest = input ? dynamic_cast<VideoPorts*>(input->module) : nullptr;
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

struct Choice : sc::ui::PanelActionButton {
	std::function<std::string()> label;
	std::function<void()> open;
	std::function<bool()> showMenu;
	bool menuIndicator = true;
	bool iconOnly = false;

	Choice() {
		chevron = sc::ui::PanelIcon(pluginInstance, "expand_more");
		activate = [this] { if (open) open(); };
		hint = [this] { return label ? label() : text; };
	}
	void symbol(const char* name, bool only = false) {
		icon = sc::ui::PanelIcon(pluginInstance, name);
		iconOnly = only;
		if (only) menuIndicator = false;
	}
	bool hasMenu() const override { return showMenu ? showMenu() : menuIndicator; }
	std::string caption() const override { return label && !iconOnly ? label() : std::string(); }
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
	if (!pattern) return;
	const int64_t id = pattern->id;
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
	width->apply = height->apply = [id, width, height, message] {
		auto* target = sc::findModule<Source>(id);
		if (!target)
			return true;
		const int w = parseDimension(width->text);
		const int h = parseDimension(height->text);
		if (!w || !h) {
			message->text = "Enter two whole numbers from 1 to 4096";
			return false;
		}
		target->getParamQuantity(Source::FREE_WIDTH)->setValue(w);
		target->getParamQuantity(Source::FREE_HEIGHT)->setValue(h);
		target->getParamQuantity(Source::RESOLUTION)->setValue(freeMode);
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
	if (!pattern) return;
	const int64_t id = pattern->id;
	auto* menu = createMenu();
	for (int first = 0; first < freeMode;) {
		int end = first + 1;
		const std::string_view ratio = presets[first].ratio;
		while (end < freeMode && presets[end].ratio == ratio)
			++end;
		const int current = pattern->resolutionMode();
		const std::string selected = current >= first && current < end ? "✔" : "";
		menu->addChild(createSubmenuItem(std::string(ratio), selected, [id, first, end](ui::Menu* submenu) {
			for (int index = first; index < end; ++index) {
				submenu->addChild(createCheckMenuItem(sizeLabel(presets[index].size), "",
					[id, index] {
						auto* m = sc::findModule<Source>(id);
						return m && m->resolutionMode() == index;
					},
					[id, index] {
						if (auto* m = sc::findModule<Source>(id))
							m->getParamQuantity(Source::RESOLUTION)->setValue(index);
					}));
			}
		}));
		first = end;
	}
	menu->addChild(createMenuItem("Free…", pattern->resolutionMode() == freeMode ? "✔" : "",
		[id] {
			if (auto* m = sc::findModule<Source>(id))
				editFreeSize(m);
		}));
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
		drawText(args.vg, Vec(sc::ui::kCvCaptionX, rowY(0)), labels[shape], 11.f, NVG_ALIGN_LEFT, brandRed(), "ShareTechMono-Regular.ttf");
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
		const double elapsed = context.time - historyTime;
		if (feedback->isBypassed() || elapsed <= 0. || elapsed >= .5)
			history = 0;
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
		const bool hasHistory = history && previous.id == history && previous.size == size;
		Texture loop = previous;
		Frame mask;
		if (hasHistory) {
			mask = readSampledVideo(GraphInput{feedback->graphId(), Feedback::MASK}, context);
			if (mask.error)
				return mask;
			bool patched = false;
			const Frame returned = readSampledVideo(GraphInput{feedback->graphId(), Feedback::RETURN_IN}, context, &patched);
			if (returned.error)
				return returned;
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
struct VectorRenderState;
static Frame vectorHoverFrame(Frame source, Size canvas, Vec viewport,
	std::shared_ptr<VectorRenderState>& renderer);

// Rack dims the panel pass. Draw each live framebuffer exactly once, in
// the light pass for instruments or the regular pass for scene overlays.
struct VideoScreen : widget::OpenGlWidget {
	bool overlay = false;
	void draw(const DrawArgs& args) override {
		if (overlay)
			OpenGlWidget::draw(args);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (!overlay && layer == 1)
			OpenGlWidget::draw(args);
	}
};

struct Preview : VideoScreen {
	VideoProgram program;
	PortWidget* input = nullptr;
	std::function<Frame(const RenderContext&)> source;
	Frame frame;
	bool fullscreen = false;
	bool vectorScenePreview = false;
	Size vectorCanvas{};
	std::shared_ptr<VectorRenderState> vectorRenderer;

	const char* missingFrameStatus() const {
		if(input && input->module && !input->getPort()->isConnected())
			return "Connect a video source";
		if (frame.error)
			return frame.error;
		// Rack can defer the first framebuffer even after restoring the cable.
		return input && input->module && input->getPort()->isConnected()
			? "Waiting for video frame" : "Connect a video source";
	}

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
		if (vectorScenePreview && frame.scene) {
			const Size canvas = vectorCanvas.width > 0 ? vectorCanvas : context.format.canvas({1280, 720});
			frame = vectorHoverFrame(std::move(frame), canvas, viewport, vectorRenderer);
		}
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
		vectorRenderer.reset();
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
		preview->overlay = true;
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
		const size_t count = frame.scene ? frame.scene->size() : 0;
		const std::string info = (frame.error == needVector || frame.error == needDistance)
			? frame.error : preview->vectorScenePreview
			? (frame.scene && frame.texture.id ? string::f("VEC · %zu %s", count, count == 1 ? "element" : "elements")
				: (frame.error ? "Vector error" : "No VEC scene"))
			: (frame.texture.id ? sizeLabel(frame.texture.size) : (frame.error ? "Video error" : "No video frame"));
		drawText(vg, Vec(box.size.x / 2.f, 103.f), info, 10.f, NVG_ALIGN_CENTER, panelInk(), "ShareTechMono-Regular.ttf");
	}
};

VideoPort::~VideoPort() { closeHoverPreview(); }

void VideoPort::closeHoverPreview() {
	VideoHoverPreview::close(hoverPreview);
}

void VideoPort::onEnter(const EnterEvent& event) {
	SignalPort::onEnter(event);
	if ((type != engine::Port::OUTPUT && kind != VideoKind::Vector && kind != VideoKind::Distance) || !module || !settings::tooltips || APP->event->getDraggedWidget() || hoverPreview)
		return;
	if (previewNeedsCable && type == engine::Port::OUTPUT && !module->outputs[portId].isConnected())
		return;
	new VideoHoverPreview(hoverPreview);
	hoverPreview->preview->vectorScenePreview = kind == VideoKind::Vector;
	hoverPreview->preview->source = [this](const RenderContext& context) {
		if (type == engine::Port::INPUT)
			return readSignal(this, context, nullptr);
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
		preview->overlay = true;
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
			const char* status = preview->missingFrameStatus();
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
		fullscreen->symbol("open_in_full", true);
		fullscreen->label = [] { return "FULLSCREEN"; };
		fullscreen->open = [this] { openFullscreen(); };
		addChild(fullscreen);
		auto* window = new Choice;
		window->box = math::Rect(Vec(116, footerChoiceY), Vec(111, choiceHeight));
		window->menuIndicator = false;
		window->symbol("open_in_new");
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
			windowFailed = !detached.open(main, canvas, static_cast<Monitor*>(module)->windowSettings);
		}
		if (detached.handle) {
			detached.update(canvas);
			static_cast<Monitor*>(module)->windowSettings = detached.settings;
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
		if (!module) return;
		const int64_t id = module->id;
		auto findSelf = [id]() -> MonitorPanel* {
			auto* w = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(id) : nullptr;
			return dynamic_cast<MonitorPanel*>(w);
		};
		menu->addChild(createMenuItem("Fullscreen preview", "", [findSelf] {
			if (auto* self = findSelf()) self->openFullscreen();
		}));
		menu->addChild(createMenuItem("Open preview window", "", [findSelf] {
			if (auto* self = findSelf()) self->openWindow();
		}));
	}

	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		const Frame& frame = preview->frame;
		const bool disconnected = preview->input && preview->input->module && !preview->input->getPort()->isConnected();
		const std::string info = disconnected ? "Connect a video source" : windowFailed ? "Could not open the preview window" : frame.texture.id ? sizeLabel(frame.texture.size)
			: preview->missingFrameStatus();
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
#include "mesh_cv.hpp"
#include "shader_rite.hpp"
#include "shader_rite_cv.hpp"
#include "blend_plus.hpp"
#include "luma_probe.hpp"
#include "luma_drive.hpp"
#include "analog_ports.hpp"
#include "scan.hpp"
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
#include "vector_motion.hpp"
#include "sdf_to_vec.hpp"
#include "vector_extended.hpp"
#include "scenes_panel.hpp"
#include "analog_scope.hpp"
#include "ascend.hpp"

#ifdef SC_COMBINED
#include "strangepact_video.hpp"
#endif
#include "particles.hpp"
#include "replay_evaluators.hpp"
#ifdef _WIN32
__declspec(dllexport)
#endif
json_t* settingsToJson() {
	return json_pack("{s:b}", "videoDirectCvBipolar", int(video::defaultDirectCvBipolar.load()));
}

#ifdef _WIN32
__declspec(dllexport)
#endif
void settingsFromJson(json_t* root) {
	video::defaultDirectCvBipolar.store(json_is_true(json_object_get(root, "videoDirectCvBipolar")));
}

void registerVideo(rack::Plugin* plugin) {
#ifdef SC_COMBINED
    constexpr const char* plateSlug = "Plate8P";
#else
    constexpr const char* plateSlug = "Plate";
#endif
	using namespace video;
	pluginInstance = plugin;
#ifdef SC_COMBINED
	using namespace video::particleRack;
	plugin->addModel(createPortModel<Source, Face<Source>>("Dust"));
	plugin->addModel(createPortModel<Echo, Face<Echo>>("Decay"));
	plugin->addModel(createPortModel<Glitch, GlitchPanel>("Corrupt"));
#endif
#ifdef SC_TAKE_LAB
	plugin->addModel(createPortModel<TakeLab, TakePanel>("TakeLab"));
#endif
	plugin->addModel(createPortModel<FormatMaster, FormatMasterPanel>("FormatMaster"));
	plugin->addModel(createPortModel<Pattern, PatternPanel>("Pattern"));
	plugin->addModel(createPortModel<ColorSource, ColorSourcePanel>("ColorSource"));
	plugin->addModel(createPortModel<VectorText, VectorTextPanel>("VectorText"));
	plugin->addModel(createPortModel<TextCue, TextCuePanel>("TextCue"));
	plugin->addModel(createPortModel<VectorShape, VectorShapePanel>("VectorShape"));
	plugin->addModel(createPortModel<VectorSvg, VectorSvgPanel>("VectorSvg"));
	plugin->addModel(createPortModel<VectorMotion, VectorMotionPanel>("VectorMotion"));
	plugin->addModel(createPortModel<VectorArray, VectorArrayPanel>("VectorArray"));
	plugin->addModel(createPortModel<VectorMerge, VectorMergePanel>("VectorMerge"));
	plugin->addModel(createPortModel<VectorSelect, VectorSelectPanel>("VectorSelect"));
	plugin->addModel(createPortModel<VectorTransform, VectorTransformPanel>("VectorTransform"));
	plugin->addModel(createPortModel<VectorStyle, VectorStylePanel>("VectorStyle"));
	plugin->addModel(createPortModel<SdfToVec, SdfToVecPanel>("SdfToVec"));
	plugin->addModel(createPortModel<VectorRender, VectorRenderPanel>("VectorRender"));
	plugin->addModel(createPortModel<TimeField, StudioPanel<TimeField>>("TimeField"));
	plugin->addModel(createPortModel<Filter, StudioPanel<Filter>>("Filter"));
	plugin->addModel(createPortModel<Composite, StudioPanel<Composite>>("Composite"));
	plugin->addModel(createPortModel<Warp, WarpPanel>("Warp"));
	plugin->addModel(createPortModel<DistanceTransform, DistanceTransformPanel>("DistanceTransform"));
	plugin->addModel(createPortModel<Feedback, FeedbackPanel>("Feedback"));
	plugin->addModel(createPortModel<Monitor, MonitorPanel>("Monitor"));
	plugin->addModel(createPortModel<Splice, SplicePanel>("Splice"));
	plugin->addModel(createPortModel<VideoSend, SharingPanel<true>>("VideoSend"));
	plugin->addModel(createPortModel<VideoReceive, SharingPanel<false>>("VideoReceive"));
	plugin->addModel(createPortModel<ImageEffect<Pass::Blend>, ImageEffectPanel<Pass::Blend>>("Blend"));
	plugin->addModel(createPortModel<BlendPlus, BlendPlusPanel>("BlendPlus"));
	plugin->addModel(createPortModel<ImageEffect<Pass::Key>, ImageEffectPanel<Pass::Key>>("Key"));
	plugin->addModel(createPortModel<ImageEffect<Pass::Transform>, ImageEffectPanel<Pass::Transform>>("Transform"));
	plugin->addModel(createPortModel<Scatter, ScatterPanel>("Scatter"));
	plugin->addModel(createPortModel<TileSampler, TileSamplerPanel>("TileSampler"));
	plugin->addModel(createPortModel<VideoQuantizer, VideoQuantizerPanel>("VideoQuantizer"));
	plugin->addModel(createPortModel<ReactionDiffusion, ReactionDiffusionPanel>("ReactionDiffusion"));
	plugin->addModel(createPortModel<FlowField, FlowFieldPanel>("FlowField"));
	plugin->addModel(createPortModel<Relief, ReliefPanel>("Relief"));
	plugin->addModel(createPortModel<Islands, IslandsPanel>("Islands"));
	plugin->addModel(createPortModel<Media, MediaPanel>("Media"));
	plugin->addModel(createPortModel<Recorder, RecorderPanel>("Recorder"));
	plugin->addModel(createPortModel<ChannelSplit, ChannelSplitPanel>("ChannelSplit"));
	plugin->addModel(createPortModel<ChannelJoin, ChannelJoinPanel>("ChannelJoin"));
	plugin->addModel(createPortModel<LumaProbe, LumaProbePanel>("LumaProbe"));
	plugin->addModel(createPortModel<LumaDrive, LumaDrivePanel>("LumaDrive"));
	plugin->addModel(createPortModel<Scan, ScanPanel>("Scan"));
	plugin->addModel(createPortModel<ImageEffect<Pass::Grade>, ImageEffectPanel<Pass::Grade>>("Grade"));
	plugin->addModel(createPortModel<Curves, CurvesPanel>("Curves"));
	plugin->addModel(createPortModel<ColorRamp, ColorRampPanel>("ColorRamp"));
	plugin->addModel(createPortModel<BrokenFm, BrokenFmPanel>("BrokenFM"));
	plugin->addModel(createPortModel<Coordinates, VideoGeneratorPanel<Coordinates>>("Coordinates"));
	plugin->addModel(createPortModel<Volume<true>, VolumePanel<true>>("Fractal"));
	plugin->addModel(createPortModel<Volume<false>, VolumePanel<false>>("DistanceField3D"));
	plugin->addModel(createPortModel<FastBlur, FastBlurPanel>("FastBlur"));
	plugin->addModel(createPortModel<Pixelate, PixelatePanel>("Pixelate"));
	plugin->addModel(createPortModel<TransferFunction, TransferFunctionPanel>("TransferFunction"));
	plugin->addModel(createPortModel<FieldOscillator, FieldOscillatorPanel>("FieldOscillator"));
	plugin->addModel(createPortModel<ColorSynth, VideoGeneratorPanel<ColorSynth>>("ColorSynth"));
	plugin->addModel(createPortModel<DistanceField, VideoGeneratorPanel<DistanceField>>("DistanceField"));
	plugin->addModel(createPortModel<SdfBoolean, VideoGeneratorPanel<SdfBoolean>>("SdfBoolean"));
	plugin->addModel(createPortModel<Noise, VideoGeneratorPanel<Noise>>("Noise"));
	plugin->addModel(createPortModel<AnalogScope, AnalogScopePanel>("AS-01"));
	plugin->addModel(createPortModel<VectorScope, VectorScopePanel>("VectorScope"));
	plugin->addModel(createPortModel<InterferenceField, VideoGeneratorPanel<InterferenceField>>("InterferenceField"));
	plugin->addModel(createPortModel<RasterRupture, RasterRupturePanel>("RasterRupture"));
	plugin->addModel(createPortModel<GridRot, GridRotPanel>("GridRot"));
	plugin->addModel(createPortModel<BucketRot, BucketRotPanel>("BucketRot"));
	plugin->addModel(createPortModel<CrtSim, CrtSimPanel>("CrtSim"));
	plugin->addModel(createPortModel<Mesh, MeshPanel>("Mesh"));
	plugin->addModel(createPortModel<MeshCV, MeshCVPanel>("MeshCV"));
	plugin->addModel(createPortModel<ShaderRite, ShaderRitePanel>("ShaderRite"));
	plugin->addModel(createPortModel<ShaderRiteCV, ShaderRiteCVPanel>("ShaderRiteCV"));
	plugin->addModel(createPortModel<ShaderRiteAudio, ShaderRiteAudioPanel>("ShaderRiteAudio"));
	plugin->addModel(createPortModel<Scenes, ScenesPanel>("Scenes"));
	plugin->addModel(createPortModel<ScenesPlus, ScenesPlusPanel>("ScenesPlus"));
	plugin->addModel(createPortModel<ScenesPlus16, ScenesPlus16Panel>("ScenesPlus16"));
    plugin->addModel(createPortModel<Ascend, AscendPanel>("Ascend"));
    plugin->addModel(createPortModel<videoPlates::Plate, videoPlates::Panel>(plateSlug));
#ifdef SC_COMBINED
	plugin->addModel(createPortModel<Scanner, ScannerPanel>("Imprint"));
#endif
}

#ifndef SC_COMBINED
#ifdef _WIN32
__declspec(dllexport)
#endif
void init(rack::Plugin* plugin) {
    registerVideo(plugin);
}
#endif
