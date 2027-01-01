#pragma once

#include <sc/attribute_ui.hpp>
#include "../vector/include/scv/mesh.hpp"
#include "typography.hpp"

namespace video {

inline const std::vector<sc::AttributeDescriptor>& vectorSources(bool text = false) {
	static const std::vector<sc::AttributeDescriptor> sources{
		{"index", "Index"}, {"random", "Random"}, {"selection", "Selection"}, {"layer", "Layer"}};
	static const auto extended = [] {
		auto result = sources;
		for (auto item : typography::attributes) result.push_back({item.key, item.name});
		return result;
	}();
	return text ? extended : sources;
}

struct VectorParam {
	const char* name;
	float low, high, initial;
};

template<int N, int Original = N, bool AppendControls = false>
struct VectorControls : StyledModule {
	// The first 2.1.4 builds already have patches using the expanded banks.
	// Keep each patch's native IDs, including the ones used by MIDI mappings.
	bool layout213 = false;
	int baseId(int row) const { return (AppendControls || layout213) && row >= Original ? Original + row : row; }
	int influenceId(int row) const { return ((AppendControls || layout213) && row < Original ? Original : N) + row; }
	int cvId(int row) const { return layout213 && row >= Original && inputs.size() > N ? row + 1 : row; }

	void fromJson(json_t* root) override {
		if constexpr (Original < N && !AppendControls) {
			// Only select a layout when creating the module, before any widgets
			// or cables bind to its parameters and ports.
			const char* version = json_string_value(json_object_get(root, "version"));
			if (id < 0 && !layout213 && ((version && std::string(version) == "2.1.3")
					|| json_is_true(json_object_get(json_object_get(root, "data"), "layout213")))) {
				layout213 = true;
				// Move the added base controls behind the original Influence bank.
				std::rotate(params.begin()+Original, params.begin()+N, params.begin()+N+Original);
				std::rotate(paramQuantities.begin()+Original, paramQuantities.begin()+N, paramQuantities.begin()+N+Original);
				for (int i = Original; i < N + Original; ++i)
					paramQuantities[i]->paramId = i;
				if (inputs.size() > N) {
					std::rotate(inputInfos.begin()+Original, inputInfos.begin()+N, inputInfos.begin()+N+1);
					for (int i = Original; i <= N; ++i)
						inputInfos[i]->portId = i;
				}
			}
		}
		StyledModule::fromJson(root);
	}

	json_t* dataToJson() override {
		auto* data = StyledModule::dataToJson();
		if (layout213) json_object_set_new(data, "layout213", json_true());
		return data;
	}
	std::array<VectorParam, N> specs;
	std::vector<std::string> choiceNames;
	std::array<TimedValue<float>, N> volts;
	std::array<std::atomic<bool>, N> connected{};
	static constexpr int vecIn = N;
	static constexpr int resetIn = N + 1;
	sc::SchmittGate resetGate;
	TimedValue<bool> neutral{false};

	VectorControls(std::array<VectorParam, N> controls, bool input, bool attributes, bool render,
		const std::vector<std::string>& choices = {}, int extraParams = 0, int extraInputs = 0, int extraOutputs = 0)
		: specs(controls), choiceNames(choices) {
		config(N * (attributes ? 3 : 2) + extraParams, N + int(input) + int(attributes) + extraInputs, (render ? 4 : 1) + extraOutputs, 0);
		for (int i = 0; i < N; ++i) {
			const auto& p = specs[i];
			if (!i && !choices.empty())
				configSwitch(baseId(i), p.low, p.high, p.initial, p.name, choices);
			else
				configParam(baseId(i), p.low, p.high, p.initial, p.name);
			configParam(influenceId(i), -1, 1, 0, std::string(p.name)+" CV influence", "%", 0, 100);
			if (attributes)
				configParam(2*N+i, -1, 1, 0, std::string(p.name)+" attribute amount", "%", 0, 100);
			configInput(cvId(i), std::string(p.name)+" CV");
			connected[i].store(false);
		}
		if (input)
			configInput(vecIn, "Vector scene");
		if (attributes)
			configInput(resetIn, "Neutral while high");
		configOutput(0, render ? "RGBA video" : "Vector scene");
		if (render) {
			configOutput(1, "Coverage mask");
			configOutput(2, "Object ID pass");
			configOutput(3, "Signed distance field");
		}
	}

	void process(const ProcessArgs& args) override {
		const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
		for (int i = 0; i < N; ++i) {
			const bool patched = inputs[cvId(i)].isConnected();
			connected[i].store(patched, std::memory_order_relaxed);
			volts[i].store(patched ? inputs[cvId(i)].getVoltage() : 0.f, std::memory_order_relaxed);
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
		return (params[baseId(i)].getValue()-p.low)/(p.high-p.low);
	}
	float offset(int i) {
		return clamp(volts[i].load(std::memory_order_relaxed)*.1f, -1.f, 1.f)*params[influenceId(i)].getValue();
	}
	float value(int i) {
		const auto& p = specs[i];
		return p.low + clamp(base(i)+offset(i), 0.f, 1.f)*(p.high-p.low);
	}
	sc::ui::CvKnobVisualState visual(int i) {
		sc::ui::CvKnobVisualState s;
		s.baseNorm = base(i);
		const auto range = sc::ui::evaluateCvModulation(s.baseNorm, params[influenceId(i)].getValue(),
			volts[i].load(std::memory_order_relaxed), -10, 10, false);
		s.cvConnected = connected[i].load(std::memory_order_relaxed);
		s.spanLow = range.spanLow;
		s.spanHigh = range.spanHigh;
		s.liveNorm = range.liveNorm;
		return s;
	}
};

struct VectorShape : VectorControls<5, 3> {
	VectorShape() : VectorControls({{
		{"Shape", 0, 9, 0},
		{"Radius", .005f, 1.f, .08f},
		{"Aspect", .1f, 4.f, 1.f},
		{"Sides", 3.f, 24.f, 5.f},
		{"Detail", .05f, .95f, .45f}
	}}, false, false, false, {
		"Circle", "Rectangle", "Triangle", "Polygon", "Star",
		"Ring", "Rounded", "Line", "Arc", "Cross"
	}) {
		paramQuantities[baseId(3)]->snapEnabled = true;
	}

	// A full-scale CV sweep in 2.1.3 covered Circle through Triangle.
	// Keep that response on reload, including after saving with a newer Rack.
	bool originalRange(int row) {
		return row == 0 && layout213 && params[0].getValue() <= 2.f;
	}
	float value(int row) {
		if (!originalRange(row)) return VectorControls::value(row);
		return 2.f * clamp(params[0].getValue() * .5f + offset(0), 0.f, 1.f);
	}
	sc::ui::CvKnobVisualState visual(int row) {
		auto state = VectorControls::visual(row);
		if (originalRange(row)) {
			const auto range = sc::ui::evaluateCvModulation(params[0].getValue() * .5f,
				params[influenceId(0)].getValue(), volts[0].load(std::memory_order_relaxed), -10, 10, false);
			state.spanLow = range.spanLow * (2.f / 9.f);
			state.spanHigh = range.spanHigh * (2.f / 9.f);
			state.liveNorm = range.liveNorm * (2.f / 9.f);
		}
		return state;
	}
};

struct VectorArray : VectorControls<6> {
	VectorArray() : VectorControls({{{"Layout",0,2,0},{"Columns",1,100,8},{"Rows",1,100,8},
		{"Spacing X",0,2,.25f},{"Spacing Y",0,2,.25f},{"Radius",0,2,.7f}}}, true, false, false,
		{"Grid","Line","Radial"}) {
		paramQuantities[1]->snapEnabled = paramQuantities[2]->snapEnabled = true;
	}
};

struct VectorTransform : VectorControls<6> {
	std::atomic<bool> textSources{false};
	std::array<sc::AttributeMapping,6> mappings;
	inline static constexpr const char* keys[] = {"x","y","angle","sx","sy","skew"};
	VectorTransform() : VectorControls({{{"Shift X",-2,2,0},{"Shift Y",-2,2,0},{"Rotate",-180,180,0},
		{"Scale X",0,2,1},{"Scale Y",0,2,1},{"Skew",-75,75,0}}}, true, true, false) {}

	void onReset(const ResetEvent& e) override {
		VectorControls::onReset(e);
		mappings = {};
		++*takeRevision;
	}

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

struct VectorRender : VectorControls<5, 4> {
	int scenePort() const { return layout213 ? 4 : vecIn; }
	VectorRender() : VectorControls({{
		{"Red", 0, 1, 1},
		{"Green", 0, 1, 1},
		{"Blue", 0, 1, 1},
		{"Alpha", 0, 1, 1},
		{"Dist range", 4, 512, 64}
	}}, true, false, true) {}
};

struct VectorState : EvaluationState {
	explicit VectorState(int input = -1) : inputId(input) {}
	virtual int scenePort() const { return inputId; }
	bool accepts(int port) const { return port == scenePort(); }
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
	std::array<Cache,4> cache;
	std::vector<double> keyScratch;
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
			const int port = scenePort();
			if (port >= 0) {
				source = readGraphInput(getInput(port),context,nullptr);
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
		if (render && box.size.x == 180.f) {
			// Keep the two original outputs and 12 HP footprint in saved racks.
			outlets.resize(4);
			outputSection(2);
			videoOutput(0, 0, 2, "VIDEO");
			videoOutput(1, 1, 2, "MASK", VideoKind::Mask);
			const float width = portGroupWidth(2);
			addChild(new Section({{box.size.x - inset - width, 237.f}, {width, 46.f}}, Section::OutputArea));
			for (int i = 0; i < 2; ++i) {
				const float x = outputX(i, 2);
				auto* port = createOutputCentered<VideoPort>({x, 254.f}, module, i + 2);
				port->kind = i ? VideoKind::Distance : VideoKind::Image;
				addOutput(port);
				addChild(new Caption({x, 274.f}, i ? "DIST" : "ID", NVG_ALIGN_CENTER, true));
			}
			return;
		}
		outputSection(render ? 4 : 1);
		if (render) {
			outlets.resize(4);
			videoOutput(0, 0, 4, "VIDEO");
			videoOutput(1, 1, 4, "MASK", VideoKind::Mask);
			videoOutput(2, 2, 4, "ID", VideoKind::Image);
			videoOutput(3, 3, 4, "DIST", VideoKind::Distance);
		} else
			videoOutput(0, 0, 1, "VEC", VideoKind::Vector);
	}

	template<int N, class M>
	void rows(M* m, const std::array<const char*,N>& labels, bool selector = false) {
		const float bankW = box.size.x - 2.f * inset;
		const float readW = bankW - 74.f;
		addChild(new Section({{inset,64},{bankW,34.f*N}},Section::Controls,N));
		for (int i=0; i<N; ++i) {
			const float y = 81.f + 34.f*i;
			addInput(createInputCentered<CvPort>({31,y}, m, m ? m->cvId(i) : i));
			auto knobs = sc::ui::addCvKnobPair(*this, {box.size.x - 31.f,y}, m, m ? m->baseId(i) : i, m ? m->influenceId(i) : N+i,
				[m,i]{ return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent);
			registerCvRow(getInput(m ? m->cvId(i) : i), box.size.x - 31.f, knobs);
			addChild(new Caption({49,y-5}, labels[i], NVG_ALIGN_LEFT));
			auto* readout = new sc::ui::Caption({49,y}, {readW,13}, "");
			readout->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
			addChild(readout);
			readouts.push_back([m,i,readout,selector] {
				if (!m) return;
				if (selector && i==0 && !m->choiceNames.empty()) {
					const int idx = clamp(int(std::round(m->value(0))), 0, int(m->choiceNames.size()) - 1);
					readout->text = m->choiceNames[idx];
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
		const int kind = clamp(int(std::round(m.value(0))), 0, 9);
		const double r = m.value(1);
		const double aspect = m.value(2);
		const int sides = clamp(int(std::round(m.value(3))), 3, 24);
		const double detail = std::clamp(double(m.value(4)), .05, .95);
		keyScratch.assign({double(kind), r, aspect, double(sides), detail});
		if (cache[0].matches(0, keyScratch)) return cache[0].frame;
		std::vector<double> values = keyScratch;
		scv::Geometry shape;
		scv::Style style;
		using T = scv::Segment::Type;
		switch (kind) {
			case 1:
				shape.paths.push_back({{-r,r},{{T::Line,{r,r}},{T::Line,{r,-r}},{T::Line,{-r,-r}}},true});
				break;
			case 2:
				shape.paths.push_back({{0,r},{{T::Line,{r,-r}},{T::Line,{-r,-r}}},true});
				break;
			case 3:
				shape = scv::regularPolygon(r, sides);
				break;
			case 4:
				shape = scv::star(r, detail, sides);
				break;
			case 5:
				shape = scv::ring(r, detail);
				break;
			case 6:
				shape = scv::rectangle(r, r, r * detail);
				break;
			case 7:
				shape = scv::line(r);
				style.hasFill = false;
				style.strokeWidth = float(std::max(.006, r * detail * .25));
				break;
			case 8:
				shape = scv::arc(r, detail * sc::kFullRotation);
				style.hasFill = false;
				style.strokeWidth = float(std::max(.006, r * .12));
				break;
			case 9:
				shape = scv::cross(r, detail);
				break;
			default:
				shape = scv::circle(r);
				break;
		}
		scv::Scene scene({{shape}, {{1, 0}}}, 0, {style});
		return cache[0].store(0, std::move(values), result(scene.transform([aspect](size_t) {
			scv::Transform t;
			t.scale.x = aspect;
			return t;
		})));
	}
};

struct VectorShapePanel : EvaluationPanel<VectorPanel, VectorShapeState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorShapeState>;
	explicit VectorShapePanel(VectorShape* m) : Adapter(m, "Shape") {
		rows<5>(m, {"SHAPE", "RADIUS", "ASPECT", "SIDES", "DETAIL"}, true);
		ports(-1);
		constexpr float left = 49.f;
		const float width = box.size.x - inset - portGroupWidth(1) - 8.f - left;
		constexpr float top = 242.f;
		constexpr float height = ioTop + ioHeight - top;
		addChild(new Section({{left, top}, {width, height}}, Section::Glass));
		if (!m) return;
		auto* preview = new Preview;
		preview->box = {{left + 2.f, top + 2.f}, {width - 4.f, height - 4.f}};
		preview->fullscreen = true;
		preview->vectorScenePreview = true;
		preview->vectorCanvas = {int(width - 4.f), int(height - 4.f)};
		preview->source = [this, last = std::shared_ptr<const scv::Scene>{}, thumb = Frame{}]
				(const RenderContext& context) mutable {
			auto frame = render(context, 0);
			if (!frame.scene || renderer.keyScratch.size() < 3) return frame;
			if (last == frame.scene) return thumb;
			// Compress the radius range for legibility while preserving aspect
			// and visible size modulation. Only the thumbnail gets this zoom.
			const double r = renderer.keyScratch[1];
			const double aspect = renderer.keyScratch[2];
			const double zoom = .63 * std::pow(r, -.82) / std::max(1., aspect);
			thumb = VectorShapeState::result(frame.scene->transform([zoom](size_t) {
				scv::Transform t;
				t.scale.x = t.scale.y = zoom;
				return t;
			}));
			thumb.version = frame.version;
			last = frame.scene;
			return thumb;
		};
		addChild(preview);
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
		keyScratch.assign({double(layout), double(cols), double(lines), dx, dy, radius});
		if (cache[0].matches(sourceVersion, keyScratch)) return cache[0].frame;
		std::vector<double> values = keyScratch;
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
		m.textSources.store(scene->find("text.word") != nullptr, std::memory_order_relaxed);
		if (m.neutral.load(std::memory_order_relaxed))
			return {{},nullptr,sourceVersion,std::make_shared<const scv::Scene>(*scene)};
		struct Lane {
			sc::ResolvedAttribute mapping;
			const scv::Column* column;
			float base, offset, depth;
		};
		std::array<Lane,6> lanes;
		keyScratch.clear();
		keyScratch.reserve(36);
		for (int i=0; i<6; ++i) {
			const auto& a = m.mappings[i];
			lanes[i] = {sc::resolveAttribute(a,vectorSources(m.textSources)),scene->find(a.source),
				m.base(i),m.offset(i),m.params[i+12].getValue()};
			const auto& lane = lanes[i];
			keyScratch.insert(keyScratch.end(),{lane.base,lane.offset,lane.depth,double(lane.mapping.column),
				double(lane.mapping.mode),double(lane.mapping.bipolar)});
		}
		if (cache[0].matches(sourceVersion, keyScratch)) return cache[0].frame;
		std::vector<double> values = keyScratch;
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
				}, [](VectorTransform* t){ return vectorSources(t && t->textSources.load(std::memory_order_relaxed) && t->inputs[6].isConnected()); });
			auto knobs = sc::ui::addAttributeKnobPair(*this, {149.f,y}, m, i, 6+i, 12+i, binding,
				[m,i]{return m ? m->visual(i) : sc::ui::CvKnobVisualState{};}, accent,
				[m,i]{return m ? m->offset(i) : 0.f;});
			registerCvRow(getInput(i), 149.f, knobs);
			addChild(new Caption({49,y-5}, names[i], NVG_ALIGN_LEFT));
			auto* caption = new sc::ui::AttributeCaption(binding, [m,i] {
				if (!m) return std::string();
				return string::f("%.2f   %+.0f%%", m->params[i].getValue(), m->params[i+6].getValue()*100.f);
			}, [m,i]{return m ? m->params[i+12].getValue() : 0.f;});
			caption->box.pos = {49,y};
			addChild(caption);
		}
		ports(VectorTransform::vecIn,true);
	}
};

struct VectorRenderState : VectorState {
	static constexpr int outputCount = 4;
	int scenePort() const override {
		return module ? static_cast<VectorRender*>(module)->scenePort() : VectorRender::vecIn;
	}
	GLuint batchProgram = 0;
	GLuint gradientProgram = 0, gradientTexture = 0;
	GLint gradientSamplerLoc = -1, gradientCountLoc = -1, gradientTypeLoc = -1,
		gradientSpreadLoc = -1, gradientTintLoc = -1, gradientIdLoc = -1;
	GLuint resolveProgram = 0;
	GLint resolveSrcLoc = -1;
	GLint resolveMaskModeLoc = -1;
	RenderTarget workSurface;
	GLuint stencilRbo = 0;
	GLuint stencilFbo = 0;
	Size stencilSize{};
	bool hasStencil = false;
	RenderTarget distScratch[2];

	struct BatchVertex {
		float x, y;
		float r, g, b, a;
	};
	std::vector<BatchVertex> batchVerts;
	std::vector<std::array<float, 4>> gradientStops;

	uint64_t worldCacheSource = 0;
	Size worldCacheSize{};
	bool worldCacheValid = false;
	std::vector<scv::Affine> cachedWorld;
	std::vector<double> cachedDensity;

	uint64_t surfaceSource = 0;
	std::vector<double> surfaceValues;
	bool surfaceValid = false;

	uint64_t meshRevision = 0;
	using Entry = std::pair<double, scv::Mesh>;
	std::vector<std::shared_ptr<Entry>> meshes;
	std::unordered_map<uint64_t, std::shared_ptr<Entry>> outlines;

	struct StrokeKey {
		size_t geom;
		int widthQ;
		int miterQ;
		uint8_t cap;
		uint8_t join;
		bool operator==(const StrokeKey& o) const {
			return geom == o.geom && widthQ == o.widthQ && miterQ == o.miterQ && cap == o.cap && join == o.join;
		}
	};
	struct StrokeHash {
		size_t operator()(const StrokeKey& k) const {
			size_t h = k.geom * 1315423911ULL;
			h ^= size_t(k.widthQ) * 2654435761ULL + (h << 6) + (h >> 2);
			h ^= (size_t(k.miterQ) << 8) ^ (size_t(k.cap) << 4) ^ size_t(k.join);
			return h;
		}
	};
	struct StrokeEntry {
		double density = 0.;
		uint64_t lastUsed = 0;
		scv::Mesh mesh;
	};
	uint64_t strokeFrameTick = 0;
	std::unordered_map<StrokeKey, StrokeEntry, StrokeHash> strokeMeshes;
	scv::Mesh transientStrokeMesh;

	void releaseStencil() {
		if (stencilRbo) glDeleteRenderbuffers(1, &stencilRbo);
		stencilRbo = 0;
		stencilFbo = 0;
		stencilSize = {};
		hasStencil = false;
	}
	void release() {
		if (batchProgram) glDeleteProgram(batchProgram);
		if (gradientProgram) glDeleteProgram(gradientProgram);
		if (gradientTexture) glDeleteTextures(1, &gradientTexture);
		if (resolveProgram) glDeleteProgram(resolveProgram);
		batchProgram = 0;
		gradientProgram = gradientTexture = 0;
		resolveProgram = 0;
		resolveSrcLoc = -1;
		resolveMaskModeLoc = -1;
		releaseStencil();
		workSurface.release();
		for (auto& s : distScratch) s.release();
		surfaceValid = false;
		surfaceSource = 0;
		surfaceValues.clear();
		worldCacheValid = false;
		worldCacheSource = 0;
		cachedWorld.clear();
		cachedDensity.clear();
		batchVerts.clear();
		gradientStops.clear();
	}
	~VectorRenderState() override { release(); }
	void releaseState() override {
		release();
		VectorState::releaseState();
	}

	bool ensurePrograms() {
		if (!batchProgram)
			batchProgram = VideoProgram::link(
				"#version 120\nvarying vec4 vColor;\n"
				"void main(){ vColor = gl_Color; gl_Position = gl_Vertex; }",
				"#version 120\nvarying vec4 vColor;\n"
				"void main(){ gl_FragColor = vColor; }");
		if (!resolveProgram) {
			resolveProgram = VideoProgram::link(
				"#version 120\nvarying vec2 vUv; void main(){vUv=gl_Vertex.xy*0.5+0.5; gl_Position=gl_Vertex;}",
				"#version 120\nuniform sampler2D src; uniform int maskMode; varying vec2 vUv;\n"
				"void main(){\n"
				"  vec4 c=texture2D(src,vUv);\n"
				"  if(maskMode!=0){ gl_FragColor=vec4(c.a,c.a,c.a,1.0); return; }\n"
				"  gl_FragColor = c.a > 1e-5 ? vec4(clamp(c.rgb / c.a, 0.0, 1.0), clamp(c.a, 0.0, 1.0)) : vec4(0.0);\n"
				"}");
			resolveSrcLoc = resolveProgram ? glGetUniformLocation(resolveProgram, "src") : -1;
			resolveMaskModeLoc = resolveProgram ? glGetUniformLocation(resolveProgram, "maskMode") : -1;
		}
		return batchProgram != 0 && resolveProgram != 0;
	}

	bool ensureGradientProgram() {
		if (!gradientProgram) {
			gradientProgram = VideoProgram::link(
				"#version 120\nvarying vec2 vGradient;\n"
				"void main(){vGradient=gl_MultiTexCoord0.xy; gl_Position=gl_Vertex;}",
				R"GLSL(#version 120
uniform sampler2D stops;
uniform int stopCount, gradientType, spreadMode, idMode;
uniform vec4 tint;
varying vec2 vGradient;
vec4 stopColor(int i) { return texture2D(stops, vec2((float(i)+0.5)/float(stopCount),0.25)); }
float stopOffset(int i) { return texture2D(stops, vec2((float(i)+0.5)/float(stopCount),0.75)).r; }
void main() {
    float t = gradientType == 0 ? vGradient.y : length(vGradient);
    if (spreadMode == 1) t = 1.0-abs(mod(t,2.0)-1.0);
    else if (spreadMode == 2) t = fract(t);
    else t = clamp(t,0.0,1.0);
    // Upper-bound search preserves duplicate stop offsets as hard edges.
    int lo=0, hi=stopCount;
    for (int i=0; i<13; ++i) {
        if (lo>=hi) break;
        int mid=(lo+hi)/2;
        if (stopOffset(mid)<=t) lo=mid+1; else hi=mid;
    }
    vec4 c;
    if (lo==0) c=stopColor(0);
    else if (lo==stopCount) c=stopColor(stopCount-1);
    else {
        float a=stopOffset(lo-1), b=stopOffset(lo);
        c=mix(stopColor(lo-1),stopColor(lo),clamp((t-a)/(b-a),0.0,1.0));
    }
    float alpha=clamp(c.a*tint.a,0.0,1.0);
    if (idMode!=0) {
        if (alpha<=1e-5) discard;
        gl_FragColor=vec4(tint.rgb,1.0);
    } else gl_FragColor=vec4(c.rgb*tint.rgb*alpha,alpha);
})GLSL");
			if (!gradientProgram) return false;
			gradientSamplerLoc = glGetUniformLocation(gradientProgram, "stops");
			gradientCountLoc = glGetUniformLocation(gradientProgram, "stopCount");
			gradientTypeLoc = glGetUniformLocation(gradientProgram, "gradientType");
			gradientSpreadLoc = glGetUniformLocation(gradientProgram, "spreadMode");
			gradientTintLoc = glGetUniformLocation(gradientProgram, "tint");
			gradientIdLoc = glGetUniformLocation(gradientProgram, "idMode");
		}
		if (!gradientTexture) glGenTextures(1, &gradientTexture);
		return gradientTexture != 0;
	}

	bool ensureWorkSurface(Size work) {
		if (!workSurface.resize(work, GL_RGBA16)) {
			releaseStencil();
			return false;
		}
		if (stencilFbo != workSurface.fbo || !(stencilSize == work)) {
			releaseStencil();
			glGenRenderbuffers(1, &stencilRbo);
			glBindRenderbuffer(GL_RENDERBUFFER, stencilRbo);
			glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, work.width, work.height);
			glBindFramebuffer(GL_FRAMEBUFFER, workSurface.fbo);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, stencilRbo);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
				stencilFbo = workSurface.fbo;
				stencilSize = work;
				hasStencil = true;
			} else {
				glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
				releaseStencil();
			}
			glBindRenderbuffer(GL_RENDERBUFFER, 0);
		}
		return true;
	}

	void prepareMeshes(const scv::Scene& scene, const std::vector<scv::Affine>& world,
	                   Size size, std::vector<double>& density) {
		const auto& topology = scene.topology();
		const auto& styles = scene.styles();
		density.assign(topology.library.size(), 1.);
		std::vector<bool> needFill(topology.library.size(), false);
		for (size_t i = 0; i < world.size(); ++i) {
			const auto& row = topology.rows[i];
			const bool filled = styles[i].hasFill && styles[i].fill.a > 0.f;
			auto track = [&](size_t k, const scv::Affine& t) {
				density[k] = std::max(density[k], size.height * std::hypot(std::hypot(t.a, t.b), std::hypot(t.c, t.d)));
				if (filled) needFill[k] = true;
			};
			if (row.geometry != scv::group) track(row.geometry, world[i]);
			if (row.parts)
				for (const auto& part : *row.parts)
					track(part.geometry, world[i] * part.placement);
		}
		if (meshRevision != scene.revisions().topology) {
			meshRevision = scene.revisions().topology;
			meshes.clear();
			strokeMeshes.clear();
			if (outlines.size() > 512) {
				// Large SVGs may contain thousands of unchanged outlines during a
				// morph. Retain the current scene's immutable tokens and evict old ones.
				std::unordered_set<uint64_t> current;
				for (const auto& geometry : topology.library)
					if (geometry.outlineRevision) current.insert(geometry.outlineRevision);
				for (auto it = outlines.begin(); it != outlines.end(); )
					it = current.count(it->first) ? std::next(it) : outlines.erase(it);
			}
			for (const auto& geometry : topology.library) {
				const auto token = geometry.outlineRevision;
				if (!token) meshes.push_back(std::make_shared<Entry>());
				else {
					auto& entry = outlines[token];
					if (!entry) entry = std::make_shared<Entry>();
					meshes.push_back(entry);
				}
			}
		}
		for (size_t k = 0; k < density.size(); ++k) {
			if (!needFill[k]) continue;
			auto& mesh = *meshes[k];
			if (mesh.first < density[k]) {
				const double bucket = std::exp2(std::ceil(std::log2(density[k])));
				mesh = {bucket, scv::triangulate(topology.library[k], .5 / bucket)};
			}
		}
	}

	void ensureWorldAndMeshes(const scv::Scene& scene, Size size) {
		if (worldCacheValid && worldCacheSource == sourceVersion && worldCacheSize == size)
			return;
		cachedWorld = scene.world();
		prepareMeshes(scene, cachedWorld, size, cachedDensity);
		worldCacheSource = sourceVersion;
		worldCacheSize = size;
		worldCacheValid = true;
	}

	template<class Fn>
	static void forEachGeometry(const scv::Row& row, const scv::Affine& worldMat, Fn&& fn) {
		if (row.geometry != scv::group)
			fn(row.geometry, worldMat);
		if (row.parts)
			for (const auto& part : *row.parts)
				fn(part.geometry, worldMat * part.placement);
	}

	const scv::Mesh& strokeMeshFor(const scv::Topology& topology, size_t k,
	                               const scv::Style& style, double geomDensity) {
		const int wq = std::max(1, int(std::round(style.strokeWidth * 1000.f)));
		const int mq = std::max(10, int(std::round(style.miterLimit * 10.f)));
		const StrokeKey key{k, wq, mq, uint8_t(style.cap), uint8_t(style.join)};
		const auto build = [&](double bucket) {
			return scv::triangulateStroke(topology.library[k], double(wq) / 1000.,
			                              style.cap, style.join, double(mq) / 10., .5 / bucket);
		};
		auto bucketFor = [&] {
			return std::exp2(std::ceil(std::log2(std::max(1., geomDensity))));
		};
		if (auto it = strokeMeshes.find(key); it != strokeMeshes.end()) {
			it->second.lastUsed = strokeFrameTick;
			if (it->second.density < geomDensity) {
				const double bucket = bucketFor();
				it->second.density = bucket;
				it->second.mesh = build(bucket);
			}
			return it->second.mesh;
		}
		if (strokeMeshes.size() >= 1024) {
			const uint64_t curTick = strokeFrameTick;
			for (auto e = strokeMeshes.begin(); e != strokeMeshes.end(); )
				e = (e->second.lastUsed < curTick) ? strokeMeshes.erase(e) : std::next(e);
		}
		const double bucket = bucketFor();
		// Avoid wiping the hot cache when a single frame exceeds 2048 unique stroke keys.
		if (strokeMeshes.size() >= 2048) {
			transientStrokeMesh = build(bucket);
			return transientStrokeMesh;
		}
		auto& entry = strokeMeshes[key];
		entry.lastUsed = strokeFrameTick;
		entry.density = bucket;
		entry.mesh = build(bucket);
		return entry.mesh;
	}

	void appendBatch(const scv::Mesh& mesh, const scv::Affine& t, double invAspect,
	                 float cr, float cg, float cb, float ca, const scv::Gradient* gradient = nullptr) {
		if (mesh.empty()) return;
		const size_t base = batchVerts.size();
		batchVerts.resize(base + mesh.size());
		BatchVertex* dst = batchVerts.data() + base;
		for (size_t i = 0; i < mesh.size(); ++i) {
			const auto p = t(mesh[i]);
			// The gradient shader uses the color slots as texture coordinates.
			// Solid batches retain their original vertex size and bandwidth.
			if (gradient) {
				const auto uv = gradient->localToGradient(mesh[i]);
				dst[i] = {float(p.x * invAspect), float(p.y), float(uv.x), float(uv.y), 0.f, 1.f};
			} else dst[i] = {float(p.x * invAspect), float(p.y), cr, cg, cb, ca};
		}
	}

	void flushBatch(bool gradient = false) {
		if (batchVerts.empty()) return;
		GLint prevArrayBuf = 0;
		glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevArrayBuf);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
		glUseProgram(gradient ? gradientProgram : batchProgram);
		glEnableClientState(GL_VERTEX_ARRAY);
		glEnableClientState(GL_COLOR_ARRAY);
		glVertexPointer(2, GL_FLOAT, sizeof(BatchVertex), &batchVerts[0].x);
		glColorPointer(4, GL_FLOAT, sizeof(BatchVertex), &batchVerts[0].r);
		if (gradient) {
			glClientActiveTexture(GL_TEXTURE0);
			glEnableClientState(GL_TEXTURE_COORD_ARRAY);
			glTexCoordPointer(2, GL_FLOAT, sizeof(BatchVertex), &batchVerts[0].r);
		}
		glDrawArrays(GL_TRIANGLES, 0, GLsizei(batchVerts.size()));
		glPopClientAttrib();
		glBindBuffer(GL_ARRAY_BUFFER, prevArrayBuf);
		batchVerts.clear();
	}

	void uploadGradient(const scv::Gradient& gradient, float r, float g, float b, float a, bool idPass) {
		const size_t count = gradient.stops.size();
		gradientStops.resize(count*2);
		for (size_t i = 0; i < count; ++i) {
			const auto& stop = gradient.stops[i];
			gradientStops[i] = {stop.color.r, stop.color.g, stop.color.b, stop.color.a};
			gradientStops[count+i] = {stop.offset, 0.f, 0.f, 0.f};
		}
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, gradientTexture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
		GLint previousUnpackBuffer = 0;
		glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &previousUnpackBuffer);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
		glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, GLsizei(count), 2, 0, GL_RGBA, GL_FLOAT, gradientStops.data());
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER, previousUnpackBuffer);
		glPopClientAttrib();
		glUseProgram(gradientProgram);
		glUniform1i(gradientSamplerLoc, 0);
		glUniform1i(gradientCountLoc, int(count));
		glUniform1i(gradientTypeLoc, int(gradient.type));
		glUniform1i(gradientSpreadLoc, int(gradient.spread));
		glUniform1i(gradientIdLoc, idPass ? 1 : 0);
		glUniform4f(gradientTintLoc, r, g, b, a);
	}

	bool ensureSceneGradients(const scv::Scene& scene) {
		for (const auto& style : scene.styles())
			if (style.fillGradient || style.strokeGradient) return ensureGradientProgram();
		return true;
	}

	bool renderWorkSurface(const scv::Scene& scene, Size size, float r, float g, float b, float a) {
		keyScratch.assign({double(size.width), double(size.height), r, g, b, a});
		if (surfaceValid && surfaceSource == sourceVersion && surfaceValues == keyScratch && workSurface.texture.id)
			return true;
		surfaceValid = false;
		const auto& topology = scene.topology();
		const auto& styles = scene.styles();
		if (!ensureSceneGradients(scene)) return false;
		ensureWorldAndMeshes(scene, size);
		const auto& world = cachedWorld;
		const auto& density = cachedDensity;
		const int scale = size.megapixels() <= 2.1 ? 2 : 1;
		const Size work{size.width * scale, size.height * scale};
		if (!ensureWorkSurface(work)) return false;

		const double invAspect = double(size.height) / size.width;
		bool allDefault = true;
		for (const auto& st : styles) {
			if (!st.isDefault()) { allDefault = false; break; }
		}

		glPushAttrib(GL_STENCIL_BUFFER_BIT);
		glBindFramebuffer(GL_FRAMEBUFFER, workSurface.fbo);
		glViewport(0, 0, work.width, work.height);
		glClearColor(0.f, 0.f, 0.f, 0.f);
		glClearStencil(0);
		glClear(GL_COLOR_BUFFER_BIT | (hasStencil ? GL_STENCIL_BUFFER_BIT : 0));

		batchVerts.clear();
		if (allDefault) {
			glDisable(GL_BLEND);
			glDisable(GL_STENCIL_TEST);
			const float pr = r * a, pg = g * a, pb = b * a;
			for (size_t i = 0; i < world.size(); ++i)
				forEachGeometry(topology.rows[i], world[i], [&](size_t k, const scv::Affine& t) {
					appendBatch(meshes[k]->second, t, invAspect, pr, pg, pb, a);
				});
			flushBatch();
		} else {
			++strokeFrameTick;
			glEnable(GL_BLEND);
			glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			glDisable(GL_STENCIL_TEST);
			int stencilRef = 0;
			auto beginStencil = [&] {
				if (++stencilRef > 255) {
					glStencilMask(0xFF);
					glClearStencil(0);
					glClear(GL_STENCIL_BUFFER_BIT);
					stencilRef = 1;
				}
				glEnable(GL_STENCIL_TEST);
				glStencilMask(0xFF);
				glStencilFunc(GL_NOTEQUAL, stencilRef, 0xFF);
				glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
			};
			auto drawLayer = [&](const scv::Row& row, const scv::Affine& wm,
			                     float cr, float cg, float cb, float ca, auto&& meshFor) {
				if (ca < 0.999f && hasStencil) {
					flushBatch();
					beginStencil();
					forEachGeometry(row, wm, [&](size_t k, const scv::Affine& t) {
						appendBatch(meshFor(k), t, invAspect, cr, cg, cb, ca);
					});
					flushBatch();
					glDisable(GL_STENCIL_TEST);
				} else {
					forEachGeometry(row, wm, [&](size_t k, const scv::Affine& t) {
						appendBatch(meshFor(k), t, invAspect, cr, cg, cb, ca);
					});
				}
			};
			auto drawGradient = [&](const scv::Row& row, const scv::Affine& wm, const scv::Gradient& gradient,
			                        float opacity, auto&& meshFor) {
				flushBatch();
				if (hasStencil) beginStencil();
				uploadGradient(gradient, r, g, b, opacity, false);
				forEachGeometry(row, wm, [&](size_t k, const scv::Affine& t) {
					appendBatch(meshFor(k), t, invAspect, 1.f, 1.f, 1.f, 1.f, &gradient);
				});
				flushBatch(true);
				glDisable(GL_STENCIL_TEST);
			};
			for (size_t i = 0; i < world.size(); ++i) {
				const auto& row = topology.rows[i];
				const auto& st = styles[i];
				const float effOp = clamp(st.opacity * a, 0.f, 1.f);
				if (effOp <= 1e-5f) continue;

				if (st.hasFill && st.fill.a > 1e-5f) {
					const float fa = clamp(st.fill.a * effOp, 0.f, 1.f);
					auto mesh = [&](size_t k) -> const scv::Mesh& { return meshes[k]->second; };
					if (st.fillGradient) drawGradient(row, world[i], *st.fillGradient, effOp, mesh);
					else drawLayer(row, world[i], st.fill.r * r * fa, st.fill.g * g * fa, st.fill.b * b * fa, fa, mesh);
				}
				if (st.strokeWidth > 1e-5f && st.stroke.a > 1e-5f) {
					const float sa = clamp(st.stroke.a * effOp, 0.f, 1.f);
					auto mesh = [&](size_t k) -> const scv::Mesh& { return strokeMeshFor(topology, k, st, density[k]); };
					if (st.strokeGradient) drawGradient(row, world[i], *st.strokeGradient, effOp, mesh);
					else drawLayer(row, world[i], st.stroke.r * r * sa, st.stroke.g * g * sa, st.stroke.b * b * sa, sa, mesh);
				}
			}
			flushBatch();
			glDisable(GL_STENCIL_TEST);
			glDisable(GL_BLEND);
		}
		glPopAttrib();
		surfaceSource = sourceVersion;
		surfaceValues = keyScratch;
		surfaceValid = true;
		return true;
	}

	bool resolveSurface(RenderTarget& target, Size size, bool mask) {
		if (!target.resize(size, GL_RGBA16)) return false;
		glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
		glViewport(0, 0, size.width, size.height);
		glDisable(GL_BLEND);
		glUseProgram(resolveProgram);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, workSurface.texture.id);
		glUniform1i(resolveSrcLoc, 0);
		glUniform1i(resolveMaskModeLoc, mask ? 1 : 0);
		glBegin(GL_TRIANGLE_STRIP);
		glVertex2f(-1.f, -1.f);
		glVertex2f(1.f, -1.f);
		glVertex2f(-1.f, 1.f);
		glVertex2f(1.f, 1.f);
		glEnd();
		return true;
	}

	Frame evaluateVector(const RenderContext& context, int output, const scv::Scene* scene) override {
		auto& m = *static_cast<VectorRender*>(module);
		const Size size = context.format.canvas({1280, 720});
		const float r = m.value(0), g = m.value(1), b = m.value(2), a = m.value(3);
		const float distRange = m.value(4);
		if (output == 3)
			keyScratch.assign({double(size.width), double(size.height), r, g, b, a, distRange});
		else
			keyScratch.assign({double(size.width), double(size.height), r, g, b, a});
		auto& cached = cache.at(output);
		if (cached.matches(sourceVersion, keyScratch)) return cached.frame;
		std::vector<double> values = keyScratch;
		cached.frame = {};

		ScopedGlState guard;
		if (!ensurePrograms()) return {{}, "Vector shader unavailable"};

		if (output == 3) {
			// DIST pass reuses the raster JFA+1 distance transform on the coverage mask.
			Frame maskFrame = evaluateVector(context, 1, scene);
			if (maskFrame.error || !maskFrame.texture.id) return maskFrame;
			for (auto& t : distScratch)
				if (!t.resize(size, GL_RGBA16)) return {{}, "Vector distance buffer allocation failed"};
			auto& target = targets[3];
			if (!target.resize(size, GL_RGBA16)) return {{}, "Vector distance target allocation failed"};
			SignalDraw sig;
			sig.parameters[0] = {0.5f, 0.f, 0.f, 1.f};
			sig.parameters[1] = {distRange, 0.f, 1.f, 2048.f};
			sig.parameters[2] = {0.f, 0.f, -1024.f, 1024.f};
			sig.parameters[3] = {2.f, 0.f, 0.f, 128.f};
			Texture nearest{};
			auto runDist = [&](RenderTarget& dst, int step) {
				glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
				glViewport(0, 0, size.width, size.height);
				context.program.draw(Pass::DistanceTransform, size, maskFrame.texture, nearest, 0, float(step), 0.f, 0.f, 0.f, {}, {}, nullptr, &sig);
			};
			runDist(distScratch[0], 0);
			nearest = distScratch[0].texture;
			int step = 1, idx = 0;
			while (step < std::max(size.width, size.height)) step *= 2;
			auto jump = [&](int stride) {
				idx = 1 - idx;
				runDist(distScratch[idx], stride);
				nearest = distScratch[idx].texture;
			};
			while (step > 1) { step /= 2; jump(step); }
			jump(1); // JFA+1 refinement
			runDist(target, -1);
			return cached.store(sourceVersion, std::move(values), {target.texture});
		}

		if (output == 2) {
			// ID pass: native resolution, zero blending, background strictly 0, row i -> (i+1)/N.
			// GL_RGBA16 provides exact distinct IDs up to 65,535 rows.
			auto& target = targets[2];
			if (!target.resize(size, GL_RGBA16)) return {{}, "Vector ID target allocation failed"};
			const auto& topology = scene->topology();
			const auto& styles = scene->styles();
			if (!ensureSceneGradients(*scene)) return {{}, "Vector gradient shader unavailable"};
			ensureWorldAndMeshes(*scene, size);
			const auto& world = cachedWorld;
			const auto& density = cachedDensity;
			const double invAspect = double(size.height) / size.width;
			glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
			glViewport(0, 0, size.width, size.height);
			glClearColor(0.f, 0.f, 0.f, 1.f);
			glClear(GL_COLOR_BUFFER_BIT);
			++strokeFrameTick;
			batchVerts.clear();
			const size_t n = world.size();
			for (size_t i = 0; i < n; ++i) {
				const auto& st = styles[i];
				if (st.opacity * a <= 1e-5f) continue;
				const bool fillVis = st.hasFill && st.fill.a > 1e-5f;
				const bool strokeVis = st.strokeWidth > 1e-5f && st.stroke.a > 1e-5f;
				if (!fillVis && !strokeVis) continue;
				const float idVal = float(i + 1) / float(n);
				const auto& row = topology.rows[i];
				auto draw = [&](const scv::GradientPtr& gradient, auto&& meshFor) {
					if (gradient) { flushBatch(); uploadGradient(*gradient, idVal, idVal, idVal, st.opacity*a, true); }
					forEachGeometry(row, world[i], [&](size_t k, const scv::Affine& t) {
						appendBatch(meshFor(k), t, invAspect, idVal, idVal, idVal, 1.f, gradient.get());
					});
					if (gradient) flushBatch(true);
				};
				if (fillVis) draw(st.fillGradient, [&](size_t k) -> const scv::Mesh& { return meshes[k]->second; });
				if (strokeVis) draw(st.strokeGradient, [&](size_t k) -> const scv::Mesh& { return strokeMeshFor(topology, k, st, density[k]); });
			}
			flushBatch();
			return cached.store(sourceVersion, std::move(values), {target.texture});
		}

		// VIDEO (0) and MASK (1): render shared premultiplied supersampled surface, then resolve.
		if (!renderWorkSurface(*scene, size, r, g, b, a))
			return {{}, "Vector antialias buffer unavailable"};
		auto& target = targets[output];
		if (!resolveSurface(target, size, output == 1)) return {{}, "Vector target allocation failed"};
		return cached.store(sourceVersion, std::move(values), {target.texture});
	}
};

static Frame vectorHoverFrame(Frame source, Size canvas, Vec viewport,
	std::shared_ptr<VectorRenderState>& renderer) {
	if (!source.scene || canvas.width <= 0 || canvas.height <= 0 || viewport.x <= 0.f || viewport.y <= 0.f)
		return source;
	// Rasterize only the thumbnail, keeping the project's aspect ratio and
	// original graph resolution. The tooltip owns its buffers and mesh cache.
	const float scale = std::min({viewport.x / canvas.width, viewport.y / canvas.height,
		320.f / std::max(canvas.width, canvas.height)});
	const Size size{std::max(1, int(canvas.width * scale)), std::max(1, int(canvas.height * scale))};
	try {
		ScopedGlState guard;
		if (!renderer) renderer = std::make_shared<VectorRenderState>();
		renderer->sourceVersion = source.version ? source.version : contentVersion();
		auto& target = renderer->targets[0];
		// Use the same fill, stroke, compositing and resolve as Vector Render,
		// with a neutral tint because the connector contains geometry, not RGB video.
		if (!renderer->ensurePrograms() || !renderer->renderWorkSurface(*source.scene, size, 1.f, 1.f, 1.f, 1.f)
				|| !renderer->resolveSurface(target, size, false))
			return {{}, "Vector preview unavailable"};
		source.texture = target.texture;
		return source;
	} catch (const std::exception&) {
		return {{}, "Invalid vector scene or instance limit exceeded"};
	}
}

struct VectorRenderPanel : EvaluationPanel<VectorPanel, VectorRenderState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorRenderState>;
	explicit VectorRenderPanel(VectorRender* m) : Adapter(m, "Vector Render", m && m->layout213 ? 12 : 16) {
		rows<5>(m, {"RED", "GREEN", "BLUE", "ALPHA", "DIST RANGE"});
		ports(m ? m->scenePort() : VectorRender::vecIn, false, true);
	}
};

} // namespace video
