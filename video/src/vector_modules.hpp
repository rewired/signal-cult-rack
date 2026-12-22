#pragma once

#include <sc/attribute_ui.hpp>
#include "../vector/include/scv/mesh.hpp"
#include "typography.hpp"

namespace video {

inline const std::vector<sc::AttributeDescriptor>& vectorSources(bool text = false) {
	static const std::vector<sc::AttributeDescriptor> sources{
		{"index", "Index"}, {"random", "Random"}, {"selection", "Selection"}};
	static const auto extended = [] {
        auto result = sources;
        for (auto item : typography::attributes) result.push_back({item.key,item.name});
        return result;
    }();
    return text ? extended : sources;
}

struct VectorParam {
	const char* name;
	float low, high, initial;
};

template<int N>
struct VectorControls : StyledModule {
	std::array<VectorParam, N> specs;
	std::array<TimedValue<float>, N> volts;
	std::array<std::atomic<bool>, N> connected{};
	static constexpr int vecIn = N;
	static constexpr int resetIn = N + 1;
	sc::SchmittGate resetGate;
	TimedValue<bool> neutral{false};

	VectorControls(std::array<VectorParam, N> controls, bool input, bool attributes, bool render,
		const std::vector<std::string>& choices = {}, int extraParams = 0, int extraInputs = 0)
		: specs(controls) {
		config(N * (attributes ? 3 : 2) + extraParams, N + int(input) + int(attributes) + extraInputs, render ? 2 : 1, 0);
		for (int i = 0; i < N; ++i) {
			const auto& p = specs[i];
			if (!i && !choices.empty())
				configSwitch(i, p.low, p.high, p.initial, p.name, choices);
			else
				configParam(i, p.low, p.high, p.initial, p.name);
			configParam(N+i, -1, 1, 0, std::string(p.name)+" CV influence", "%", 0, 100);
			if (attributes)
				configParam(2*N+i, -1, 1, 0, std::string(p.name)+" attribute amount", "%", 0, 100);
			configInput(i, std::string(p.name)+" CV");
			connected[i].store(false);
		}
		if (input)
			configInput(vecIn, "Vector scene");
		if (attributes)
			configInput(resetIn, "Neutral transform while high");
		configOutput(0, render ? "RGBA video" : "Vector scene");
		if (render)
			configOutput(1, "Coverage mask");
	}

	void process(const ProcessArgs& args) override {
		const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
		for (int i = 0; i < N; ++i) {
			const bool patched = inputs[i].isConnected();
			connected[i].store(patched, std::memory_order_relaxed);
			volts[i].store(patched ? inputs[i].getVoltage() : 0.f, std::memory_order_relaxed);
			if (capture)
				volts[i].sampleAt(args.frame);
		}
		if (inputs.size() > resetIn) {
			// A disconnected input must release a previously high gate.
			resetGate.process(inputs[resetIn].getNormalVoltage(0.f));
			neutral.store(resetGate.isHigh(), std::memory_order_relaxed);
			if (capture) neutral.sampleAt(args.frame);
		}
	}

	float base(int i) {
		const auto& p = specs[i];
		return (params[i].getValue()-p.low)/(p.high-p.low);
	}
	float offset(int i) {
		return clamp(volts[i].load(std::memory_order_relaxed)*.1f, -1.f, 1.f)*params[N+i].getValue();
	}
	float value(int i) {
		const auto& p = specs[i];
		return p.low + clamp(base(i)+offset(i), 0.f, 1.f)*(p.high-p.low);
	}
	sc::ui::CvKnobVisualState visual(int i) {
		sc::ui::CvKnobVisualState s;
		s.baseNorm = base(i);
		const auto range = sc::ui::evaluateCvModulation(s.baseNorm, params[N+i].getValue(),
			volts[i].load(std::memory_order_relaxed), -10, 10, false);
		s.cvConnected = connected[i].load(std::memory_order_relaxed);
		s.spanLow = range.spanLow;
		s.spanHigh = range.spanHigh;
		s.liveNorm = range.liveNorm;
		return s;
	}
};

struct VectorShape : VectorControls<3> {
	VectorShape() : VectorControls({{{"Shape",0,2,0},{"Radius",.005f,1,.08f},{"Aspect",.1f,4,1}}},
		false, false, false, {"Circle","Rectangle","Triangle"}) {}
};

struct VectorArray : VectorControls<6> {
	VectorArray() : VectorControls({{{"Layout",0,2,0},{"Columns",1,100,8},{"Rows",1,100,8},
		{"Spacing X",0,2,.25f},{"Spacing Y",0,2,.25f},{"Radius",0,2,.7f}}}, true, false, false,
		{"Grid","Line","Radial"}) {
		paramQuantities[1]->snapEnabled = paramQuantities[2]->snapEnabled = true;
	}
};

struct VectorTransform : VectorControls<6> {
	bool textSources = false;
	std::array<sc::AttributeMapping,6> mappings;
	inline static constexpr const char* keys[] = {"x","y","angle","sx","sy","skew"};
	VectorTransform() : VectorControls({{{"Shift X",-2,2,0},{"Shift Y",-2,2,0},{"Rotate",-180,180,0},
		{"Scale X",0,2,1},{"Scale Y",0,2,1},{"Skew",-75,75,0}}}, true, true, false) {}

	json_t* dataToJson() override {
		auto* data = sc::ModuleBase::dataToJson();
		auto* attributes = json_object();
		for (int i=0; i<6; ++i)
			json_object_set_new(attributes, keys[i], sc::attributeToJson(mappings[i]));
		json_object_set_new(data, "attributes", attributes);
		return data;
	}
	void dataFromJson(json_t* data) override {
		sc::ModuleBase::dataFromJson(data);
		auto* attributes = json_object_get(data,"attributes");
		for (int i=0; i<6; ++i)
			mappings[i] = sc::attributeFromJson(json_object_get(attributes, keys[i]));
	}
};

struct VectorRender : VectorControls<4> {
	VectorRender() : VectorControls({{{"Red",0,1,1},{"Green",0,1,1},{"Blue",0,1,1},{"Alpha",0,1,1}}},
		true, false, true) {}
};

struct VectorState : EvaluationState {
	explicit VectorState(int input = -1) : inputId(input) {}
	bool accepts(int port) const { return port == inputId; }
	// Hold only the last successful result per outlet. Compare the exact values
	// used for evaluation so automation and offline seeks cannot stale the cache.
	struct Cache {
		uint64_t source = 0;
		std::vector<double> controls;
		Frame frame;
		bool matches(uint64_t version, const std::vector<double>& values) const {
			return frame.version && source == version && controls == values;
		}
		Frame store(uint64_t version, std::vector<double> values, Frame next) {
			source = version;
			controls = std::move(values);
			next.version = contentVersion();
			frame = std::move(next);
			return frame;
		}
	};
	std::array<Cache,2> cache;
	uint64_t sourceVersion = 0;
	void releaseState() override {
		cache = {};
	}
	Frame renderNode(const RenderContext& context, int output) final {
		if (!module || module->isBypassed())
			return {};
		try {
			const scv::Scene* scene = nullptr;
			Frame source;
			if (inputId >= 0) {
				source = readGraphInput(getInput(inputId),context,nullptr);
				if (source.error) return source;
				if (!source.scene) return {{}, "Connect a VEC output"};
				scene = source.scene.get();
			}
			sourceVersion = source.version;
			return evaluateVector(context, output, scene);
		} catch (const std::exception&) {
			return {{}, "Invalid vector scene or instance limit exceeded"};
		}
	}
	int inputId = -1;
	virtual Frame evaluateVector(const RenderContext&, int, const scv::Scene*) = 0;
	static Frame result(scv::Scene scene) {
		return {{},nullptr,0,std::make_shared<const scv::Scene>(std::move(scene))};
	}
};

struct VectorPanel : VideoNode {
	VectorPanel(StyledModule* m, const char* title, int hp = 12) : VideoNode(m, hp, title) {}
	static const sc::AccentSpec& accent() { return sc::kSignalCultRed; }

	void ports(int input, bool reset = false, bool render = false) {
		if (input >= 0) {
			inputSection(reset ? 2 : 1);
			videoIn(input, 0, "VEC")->kind = VideoKind::Vector;
			if (reset)
				signalIn(input+1, 1, "RESET");
		}
		outputSection(render ? 2 : 1);
		if (render) {
			videoOutput(0,0,2,"VIDEO");
			videoOutput(1,1,2,"MASK",VideoKind::Mask);
		} else
			videoOutput(0,0,1,"VEC",VideoKind::Vector);
	}

	template<int N>
	void rows(VectorControls<N>* m, const std::array<const char*,N>& labels, bool selector = false) {
		addChild(new Section({{inset,64},{156,34*N}},Section::Controls,N));
		for (int i=0; i<N; ++i) {
			const float y = 81.f + 34.f*i;
			addInput(createInputCentered<CvPort>({31,y}, m, i));
			sc::ui::addCvKnobPair(*this, {62,y}, m, i, N+i,
				[m,i]{ return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent);
			addChild(new Caption({81,y-5}, labels[i], NVG_ALIGN_LEFT));
			auto* readout = new sc::ui::Caption({81,y}, {78,13}, "");
			readout->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
			addChild(readout);
			readouts.push_back([m,i,readout,selector] {
				if (!m) return;
				if (selector && i==0) {
					const char* names[] = {"Circle","Rectangle","Triangle","Grid","Line","Radial"};
					readout->text = names[(N==3 ? 0 : 3)+int(std::round(m->value(0)))];
				} else
					readout->text = string::f("%.3g",m->value(i));
			});
		}
	}
	std::vector<std::function<void()>> readouts;
	void step() override {
		for (auto& update : readouts) update();
		VideoNode::step();
	}

};

struct VectorShapeState : VectorState {
	static constexpr int outputCount = 1;
	Frame evaluateVector(const RenderContext&, int, const scv::Scene*) override {
		auto& m = *static_cast<VectorShape*>(module);
		const double r = m.value(1);
		const double aspect = m.value(2);
		const int kind = int(std::round(m.value(0)));
		std::vector<double> values{double(kind),r,aspect};
		if (cache[0].matches(0,values)) return cache[0].frame;
		scv::Geometry shape;
		using T = scv::Segment::Type;
		switch (kind) {
			case 1:
				shape.paths.push_back({{-r,r},{{T::Line,{r,r}},{T::Line,{r,-r}},{T::Line,{-r,-r}}},true});
				break;
			case 2:
				shape.paths.push_back({{0,r},{{T::Line,{r,-r}},{T::Line,{-r,-r}}},true});
				break;
			default: shape = scv::circle(r);
		}
		return cache[0].store(0,std::move(values),result(scv::Scene({{shape},{{1,0}}}).transform([aspect](size_t) {
			scv::Transform t;
			t.scale.x = aspect;
			return t;
		})));
	}
};

struct VectorShapePanel : EvaluationPanel<VectorPanel, VectorShapeState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorShapeState>;
	explicit VectorShapePanel(VectorShape* m) : Adapter(m, "Shape") {
		rows<3>(m, {"SHAPE","RADIUS","ASPECT"}, true);
		ports(-1);
	}
};

struct VectorArrayState : VectorState {
	static constexpr int outputCount = 1;
	VectorArrayState() : VectorState(VectorArray::vecIn) {}
	Frame evaluateVector(const RenderContext&, int, const scv::Scene* scene) override {
		auto& m = *static_cast<VectorArray*>(module);
		const int layout = int(std::round(m.value(0)));
		const size_t cols = size_t(std::round(m.value(1)));
		const size_t lines = layout == 0 ? size_t(std::round(m.value(2))) : 1;
		const double dx = m.value(3), dy = m.value(4), radius = m.value(5);
		std::vector<double> values{double(layout),double(cols),double(lines),dx,dy,radius};
		if (cache[0].matches(sourceVersion,values)) return cache[0].frame;
		return cache[0].store(sourceVersion,std::move(values),result(scene->replicate(cols*lines, 0, [=](size_t i) {
			if (layout == 2) {
				const double angle = sc::kFullRotation*i/cols;
				return scv::Affine::translate({radius*std::sin(angle), radius*std::cos(angle)});
			}
			return scv::Affine::translate({(double(i%cols)-.5*(cols-1))*dx,
				(.5*(lines-1)-double(i/cols))*dy});
		})));
	}
};

struct VectorArrayPanel : EvaluationPanel<VectorPanel, VectorArrayState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorArrayState>;
	explicit VectorArrayPanel(VectorArray* m) : Adapter(m, "Array") {
		rows<6>(m, {"LAYOUT","COLUMNS","ROWS","SPACING X","SPACING Y","RADIUS"}, true);
		ports(VectorArray::vecIn);
	}
};

struct VectorTransformState : VectorState {
	static constexpr int outputCount = 1;
	VectorTransformState() : VectorState(VectorTransform::vecIn) {}
	Frame evaluateVector(const RenderContext&, int, const scv::Scene* scene) override {
		auto& m = *static_cast<VectorTransform*>(module);
		m.textSources = scene->find("text.word") != nullptr;
		if (m.neutral.load(std::memory_order_relaxed))
			return {{},nullptr,sourceVersion,std::make_shared<const scv::Scene>(*scene)};
		struct Lane {
			sc::ResolvedAttribute mapping;
			const scv::Column* column;
			float base, offset, depth;
		};
		std::array<Lane,6> lanes;
		std::vector<double> values;
		values.reserve(36);
		for (int i=0; i<6; ++i) {
			const auto& a = m.mappings[i];
			lanes[i] = {sc::resolveAttribute(a,vectorSources(m.textSources)),scene->find(a.source),
				m.base(i),m.offset(i),m.params[i+12].getValue()};
			const auto& lane = lanes[i];
			values.insert(values.end(),{lane.base,lane.offset,lane.depth,double(lane.mapping.column),
				double(lane.mapping.mode),double(lane.mapping.bipolar)});
		}
		if (cache[0].matches(sourceVersion,values)) return cache[0].frame;
		return cache[0].store(sourceVersion,std::move(values),result(scene->transform([&](size_t row) {
			auto get = [&](int i) {
				const auto& lane = lanes[i];
				const auto& p = m.specs[i];
				const double u = lane.mapping.evaluate(lane.base,lane.offset,
					lane.column ? lane.column->at(row) : NAN,lane.depth);
				return p.low + u*(p.high-p.low);
			};
			const double rad = sc::kFullRotation / 360.;
			return scv::Transform{{get(0),get(1)}, {}, {get(3),get(4)}, get(2)*rad, std::tan(get(5)*rad)};
		})));
	}
};

struct VectorTransformPanel : EvaluationPanel<VectorPanel, VectorTransformState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorTransformState>;
	explicit VectorTransformPanel(VectorTransform* m) : Adapter(m, "Vector Transform") {
		auto* toggle = new sc::ui::AttributeSwitch;
		toggle->box.pos = {87,49};
		addChild(toggle);
		addChild(new Caption({48,59}, "INFLUENCE"));
		addChild(new Section({{inset,71.5f},{156,198}},Section::Controls,6));
		const char* names[] = {"SHIFT X","SHIFT Y","ROTATE","SCALE X","SCALE Y","SKEW"};
		for (int i=0; i<6; ++i) {
			const float y = 88.f + 33.f*i;
			addInput(createInputCentered<CvPort>({31,y}, m, i));
			auto binding = sc::ui::bindAttribute(toggle->layer, m,
				[i](VectorTransform* p){ return p->mappings[i]; },
				[i](VectorTransform* p, const sc::AttributeMapping& a){
					p->mappings[i] = a;
					++*p->takeRevision;
				}, [](VectorTransform* t){ return vectorSources(t && t->textSources && t->inputs[6].isConnected()); });
			sc::ui::addAttributeKnobPair(*this, {62,y}, m, i, 6+i, 12+i, binding,
				[m,i]{return m ? m->visual(i) : sc::ui::CvKnobVisualState{};}, accent,
				[m,i]{return m ? m->offset(i) : 0.f;});
			addChild(new Caption({81,y-5}, names[i], NVG_ALIGN_LEFT));
			auto* caption = new sc::ui::AttributeCaption(binding, [m,i] {
				if (!m) return std::string();
				return string::f("%.2f   %+.0f%%", m->params[i].getValue(), m->params[i+6].getValue()*100.f);
			}, [m,i]{return m ? m->params[i+12].getValue() : 0.f;});
			caption->box.pos = {81,y};
			addChild(caption);
		}
		ports(VectorTransform::vecIn,true);
	}
};

// Phase 3 emits single convex contours. Do not silently fill holes or open paths.
struct VectorRenderState : VectorState {
	static constexpr int outputCount = 2;
	VectorRenderState() : VectorState(VectorRender::vecIn) {}
	GLuint program = 0;
	ScratchTarget scratch;

	uint64_t meshRevision = 0;
	using Entry=std::pair<double,scv::Mesh>;
	std::vector<std::shared_ptr<Entry>> meshes;
	std::unordered_map<uint64_t,std::shared_ptr<Entry>> outlines;
	void release() {
		if (program) glDeleteProgram(program);
		program = 0;
		scratch.release();
	}
	~VectorRenderState() override { release(); }
	void releaseState() override {
		release();
		VectorState::releaseState();
	}

	Frame evaluateVector(const RenderContext& context, int output, const scv::Scene* scene) override {
		auto& m = *static_cast<VectorRender*>(module);
		const Size size = context.format.canvas({1280,720});
		const bool mask = output == 1;
		const float r=m.value(0), g=m.value(1), b=m.value(2), a=m.value(3);
		std::vector<double> values{double(size.width),double(size.height),r,g,b,a};
		auto& cached = cache.at(output);
		if (cached.matches(sourceVersion,values)) return cached.frame;
		cached.frame = {};
		const auto& topology = scene->topology();
		const auto world = scene->world();
		const double invAspect = double(size.height)/size.width;
		std::vector<double> density(topology.library.size(),1.);
		auto visit = [&](auto draw) {
			for (size_t i=0; i<world.size(); ++i) {
				const auto& row=topology.rows[i];
				if (row.geometry != scv::group) draw(row.geometry,world[i]);
				if (row.parts)
					for (const auto& part : *row.parts)
						draw(part.geometry,world[i]*part.placement);
			}
		};
		visit([&](size_t k,const scv::Affine& t) {
			density[k]=std::max(density[k],size.height*std::hypot(std::hypot(t.a,t.b),std::hypot(t.c,t.d)));
		});
		if (meshRevision!=scene->revisions().topology) {
			meshRevision=scene->revisions().topology;
			meshes.clear();
			if (outlines.size()>512) outlines.clear();
			for (auto& geometry:topology.library) {
				auto token=geometry.outlineRevision;
				if (!token) meshes.push_back(std::make_shared<Entry>());
				else {
					auto& entry=outlines[token];
					if (!entry) entry=std::make_shared<Entry>();
					meshes.push_back(entry);
				}
			}
		}
		for (size_t k=0;k<density.size();++k) {
			auto& mesh=*meshes[k];
			if (mesh.first<density[k]) {
				const double bucket=std::exp2(std::ceil(std::log2(density[k])));
				mesh={bucket,scv::triangulate(topology.library[k],.5/bucket)};
			}
		}

		ScopedGlState guard;
		if (!program)
			program = VideoProgram::link(
				"#version 120\nvoid main(){gl_Position=gl_Vertex;}",
				"#version 120\nuniform vec4 ink; void main(){gl_FragColor=ink;}");
		if (!program) return {{}, "Vector shader unavailable"};
		auto& target = targets[output];
		if (!target.resize(size,GL_RGBA16)) return {{}, "Vector target allocation failed"};
		// Limit scratch memory for large Format Master canvases.
		const int scale = size.megapixels() <= 2.1 ? 2 : 1;
		const Size work{size.width*scale,size.height*scale};
		if (scale == 1) scratch.release();
		auto* surface = scale == 1 ? &target : scratch.get(work,0,GL_RGBA16);
		if (!surface) return {{}, "Vector antialias buffer unavailable"};
		glBindFramebuffer(GL_FRAMEBUFFER,surface->fbo);
		glViewport(0,0,work.width,work.height);
		if (mask) glClearColor(0,0,0,1);
		else glClearColor(r,g,b,0);
		glClear(GL_COLOR_BUFFER_BIT);
		glUseProgram(program);
		const GLint ink = glGetUniformLocation(program, "ink");
		if (mask) glUniform4f(ink,a,a,a,1);
		else glUniform4f(ink,r,g,b,a);
		glBegin(GL_TRIANGLES);
		visit([&](size_t k,const scv::Affine& t) {
			for (auto point : meshes[k]->second) {
				const auto p=t(point);
				glVertex2d(p.x*invAspect,p.y);
			}
		});
		glEnd();
		if (scale != 1) {
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target.fbo);
			glBlitFramebuffer(0,0,work.width,work.height,0,0,size.width,size.height,GL_COLOR_BUFFER_BIT,GL_LINEAR);
		}
		return cached.store(sourceVersion,std::move(values),{target.texture});
	}
};

struct VectorRenderPanel : EvaluationPanel<VectorPanel, VectorRenderState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorRenderState>;
	explicit VectorRenderPanel(VectorRender* m) : Adapter(m, "Vector Render") {
		rows<4>(m, {"RED","GREEN","BLUE","ALPHA"});
		ports(VectorRender::vecIn,false,true);
	}
};

} // namespace video
