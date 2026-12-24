#pragma once

#include "vector_modules.hpp"
#include "svg_document.hpp"
#include <osdialog.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>

namespace video {

namespace vecui {

struct CompactButton : ui::Button {
	std::function<std::string()> labelFn;
	std::function<void()> actionFn;
	std::function<bool()> activeFn;
	bool alignLeft = false;

	void onAction(const ActionEvent&) override {
		if (actionFn) actionFn();
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const bool dark = settings::preferDarkPanels;
		const bool active = activeFn && activeFn();
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.f, 0.f, box.size.x, box.size.y, 3.f);
		nvgFillColor(vg, active ? brandRed() : (dark ? nvgRGB(38, 38, 41) : nvgRGB(224, 224, 226)));
		nvgFill(vg);
		nvgStrokeColor(vg, dark ? nvgRGB(68, 68, 72) : nvgRGB(178, 178, 182));
		nvgStrokeWidth(vg, .75f);
		nvgStroke(vg);
		const std::string text = labelFn ? labelFn() : std::string();
		const auto font = APP->window->uiFont;
		if (font && !text.empty()) {
			nvgScissor(vg, 3.f, 0.f, std::max(0.f, box.size.x - 6.f), box.size.y);
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 9.5f);
			nvgFillColor(vg, active ? nvgRGB(252, 252, 252) : (dark ? nvgRGB(234, 234, 236) : nvgRGB(24, 24, 26)));
			nvgTextAlign(vg, (alignLeft ? NVG_ALIGN_LEFT : NVG_ALIGN_CENTER) | NVG_ALIGN_MIDDLE);
			nvgText(vg, alignLeft ? 6.f : box.size.x * .5f, box.size.y * .5f, text.c_str(), nullptr);
		}
		nvgRestore(vg);
	}
};

inline CompactButton* addButton(widget::Widget* parent, math::Rect rect,
                                std::function<std::string()> label,
                                std::function<void()> action,
                                std::function<bool()> active = {},
                                bool alignLeft = false) {
	auto* b = new CompactButton;
	b->box = rect;
	b->labelFn = std::move(label);
	b->actionFn = std::move(action);
	b->activeFn = std::move(active);
	b->alignLeft = alignLeft;
	parent->addChild(b);
	return b;
}


} // namespace vecui

// ============================================================================
// 1. Vector Style (12 HP) — per-object Fill, Opacity & Stroke with CV + ATTR
// ============================================================================

struct VectorStyle : VectorControls<6> {
	enum { TARGET_PARAM = 18, CAP_PARAM = 19, JOIN_PARAM = 20 };
	inline static constexpr const char* keys[] = {"hue", "sat", "light", "opacity", "width", "mix"};
	inline static const std::vector<std::string> targets{"Fill", "Outline", "Stroke", "Both"};
	inline static const std::vector<std::string> caps{"Butt", "Round", "Square"};
	inline static const std::vector<std::string> joins{"Miter", "Round", "Bevel"};

	std::atomic<bool> textSources{false};
	std::array<sc::AttributeMapping, 6> mappings;

	VectorStyle() : VectorControls({{
		{"Hue", 0.f, 360.f, 350.f},
		{"Saturation", 0.f, 1.f, .82f},
		{"Lightness", 0.f, 1.f, .55f},
		{"Opacity", 0.f, 1.f, 1.f},
		{"Stroke width", 0.f, .15f, .02f},
		{"Style mix", 0.f, 1.f, 1.f}
	}}, true, true, false, {}, 3, 0) {
		configSwitch(TARGET_PARAM, 0, 3, 0, "Paint target", targets);
		configSwitch(CAP_PARAM, 0, 2, 1, "Stroke cap", caps);
		configSwitch(JOIN_PARAM, 0, 2, 1, "Stroke join", joins);
	}

	json_t* dataToJson() override {
		auto* data = sc::ModuleBase::dataToJson();
		auto* attributes = json_object();
		for (int i = 0; i < 6; ++i)
			json_object_set_new(attributes, keys[i], sc::attributeToJson(mappings[i]));
		json_object_set_new(data, "attributes", attributes);
		return data;
	}
	void dataFromJson(json_t* data) override {
		sc::ModuleBase::dataFromJson(data);
		auto* attributes = json_object_get(data, "attributes");
		for (int i = 0; i < 6; ++i)
			mappings[i] = sc::attributeFromJson(json_object_get(attributes, keys[i]));
	}
};

struct VectorStyleState : VectorState {
	static constexpr int outputCount = 1;
	VectorStyleState() : VectorState(VectorStyle::vecIn) {}

	Frame evaluateVector(const RenderContext&, int, const scv::Scene* scene) override {
		auto& m = *static_cast<VectorStyle*>(module);
		const bool hasText = scene->find("text.word") != nullptr;
		m.textSources.store(hasText, std::memory_order_relaxed);
		if (m.neutral.load(std::memory_order_relaxed))
			return {{}, nullptr, sourceVersion, std::make_shared<const scv::Scene>(*scene)};
		const int targetMode = clamp(int(std::round(m.params[VectorStyle::TARGET_PARAM].getValue())), 0, 3);
		const auto cap = scv::LineCap(clamp(int(std::round(m.params[VectorStyle::CAP_PARAM].getValue())), 0, 2));
		const auto join = scv::LineJoin(clamp(int(std::round(m.params[VectorStyle::JOIN_PARAM].getValue())), 0, 2));
		struct Lane {
			sc::ResolvedAttribute mapping;
			const scv::Column* column;
			float base, offset, depth;
		};
		std::array<Lane, 6> lanes;
		keyScratch.clear();
		keyScratch.reserve(40);
		keyScratch.push_back(double(targetMode));
		keyScratch.push_back(double(cap));
		keyScratch.push_back(double(join));
		for (int i = 0; i < 6; ++i) {
			const auto& a = m.mappings[i];
			lanes[i] = {sc::resolveAttribute(a, vectorSources(hasText)), scene->find(a.source),
				m.base(i), m.offset(i), m.params[i + 12].getValue()};
			const auto& lane = lanes[i];
			keyScratch.insert(keyScratch.end(), {lane.base, lane.offset, lane.depth, double(lane.mapping.column),
				double(lane.mapping.mode), double(lane.mapping.bipolar)});
		}
		if (cache[0].matches(sourceVersion, keyScratch)) return cache[0].frame;
		std::vector<double> values = keyScratch;

		return cache[0].store(sourceVersion, std::move(values), result(scene->style([&](size_t row, const scv::Style& cur) {
			auto getNorm = [&](int i) {
				const auto& lane = lanes[i];
				return lane.mapping.evaluate(lane.base, lane.offset,
					lane.column ? lane.column->at(row) : NAN, lane.depth);
			};
			auto getVal = [&](int i) {
				const auto& p = m.specs[i];
				return p.low + float(getNorm(i)) * (p.high - p.low);
			};
			const float hue = float(getNorm(0));
			const float sat = getVal(1);
			const float light = getVal(2);
			const float opacity = getVal(3);
			const float width = getVal(4);
			const float mix = getVal(5);
			const scv::Color col = scv::hslToRgb(hue, sat, light, 1.f);

			scv::Style target = cur;
			target.opacity = opacity;
			target.cap = cap;
			target.join = join;
			switch (targetMode) {
				case 0: // Fill
					target.hasFill = true;
					target.fill = col;
					target.fillGradient.reset();
					break;
				case 1: // Outline (no fill, stroke only)
					target.hasFill = false;
					target.stroke = col;
					target.strokeGradient.reset();
					target.strokeWidth = width;
					break;
				case 2: // Stroke (keep existing fill)
					target.stroke = col;
					target.strokeGradient.reset();
					target.strokeWidth = width;
					break;
				default: // Both (fill + stroke)
					target.hasFill = true;
					target.fill = col;
					target.fillGradient.reset();
					target.stroke = col;
					target.strokeGradient.reset();
					target.strokeWidth = width;
					break;
			}
			return scv::blendStyle(cur, target, mix);
		})));
	}
};

struct VectorStylePanel : EvaluationPanel<VectorPanel, VectorStyleState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorStyleState>;
	explicit VectorStylePanel(VectorStyle* m) : Adapter(m, "Vector Style") {
		vecui::addButton(this, {{inset, 49.f}, {72.f, 19.f}},
			[m] {
				const int t = m ? clamp(int(std::round(m->params[VectorStyle::TARGET_PARAM].getValue())), 0, 3) : 0;
				return VectorStyle::targets[t];
			},
			[m] {
				if (!m) return;
				auto* menu = createMenu();
				menu->addChild(createMenuLabel("Paint target"));
				const int cur = clamp(int(std::round(m->params[VectorStyle::TARGET_PARAM].getValue())), 0, 3);
				for (int i = 0; i < 4; ++i)
					menu->addChild(createMenuItem(VectorStyle::targets[i], CHECKMARK(cur == i),
						[id = m->id, i] {
							if (auto* t = sc::findModule<VectorStyle>(id))
								t->getParamQuantity(VectorStyle::TARGET_PARAM)->setValue(float(i));
						}));
			});
		auto* toggle = new sc::ui::AttributeSwitch;
		toggle->box.pos = {88.f, 49.f};
		addChild(toggle);
		addChild(new Section({{inset, 71.5f}, {156.f, 198.f}}, Section::Controls, 6));
		const char* names[] = {"HUE", "SAT", "LIGHT", "OPACITY", "STROKE", "MIX"};
		for (int i = 0; i < 6; ++i) {
			const float y = 88.f + 33.f * i;
			addInput(createInputCentered<CvPort>({31, y}, m, i));
			auto binding = sc::ui::bindAttribute(toggle->layer, m,
				[i](VectorStyle* p) { return p->mappings[i]; },
				[i](VectorStyle* p, const sc::AttributeMapping& a) {
					p->mappings[i] = a;
					++*p->takeRevision;
				},
				[](VectorStyle* s) { return vectorSources(s && s->textSources.load(std::memory_order_relaxed) && s->inputs[VectorStyle::vecIn].isConnected()); });
			auto knobs = sc::ui::addAttributeKnobPair(*this, {149.f, y}, m, i, 6 + i, 12 + i, binding,
				[m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent,
				[m, i] { return m ? m->offset(i) : 0.f; });
			registerCvRow(getInput(i), 149.f, knobs);
			addChild(new Caption({49, y - 5}, names[i], NVG_ALIGN_LEFT));
			auto* caption = new sc::ui::AttributeCaption(binding, [m, i] {
				if (!m) return std::string();
				const float v = m->params[i].getValue();
				if (i == 0) return string::f("%.0f°  %+.0f%%", v, m->params[i + 6].getValue() * 100.f);
				if (i == 4) return string::f("%.3f  %+.0f%%", v, m->params[i + 6].getValue() * 100.f);
				return string::f("%.0f%%  %+.0f%%", v * 100.f, m->params[i + 6].getValue() * 100.f);
			}, [m, i] { return m ? m->params[i + 12].getValue() : 0.f; });
			caption->box.pos = {49, y};
			addChild(caption);
		}
		// Compact CAP / JOIN pickers in the gap between inputSection(2) and outputSection(1)
		vecui::addButton(this, {{85.f, 290.f}, {42.f, 20.f}},
			[m] {
				const int c = m ? clamp(int(std::round(m->params[VectorStyle::CAP_PARAM].getValue())), 0, 2) : 1;
				static const char* abbr[] = {"Butt", "Rnd", "Sq"};
				return std::string(abbr[c]);
			},
			[m] {
				if (!m) return;
				auto* menu = createMenu();
				menu->addChild(createMenuLabel("Stroke cap"));
				const int cur = clamp(int(std::round(m->params[VectorStyle::CAP_PARAM].getValue())), 0, 2);
				for (int i = 0; i < 3; ++i)
					menu->addChild(createMenuItem(VectorStyle::caps[i], CHECKMARK(cur == i),
						[id = m->id, i] {
							if (auto* t = sc::findModule<VectorStyle>(id))
								t->getParamQuantity(VectorStyle::CAP_PARAM)->setValue(float(i));
						}));
			});
		vecui::addButton(this, {{85.f, 314.f}, {42.f, 20.f}},
			[m] {
				const int j = m ? clamp(int(std::round(m->params[VectorStyle::JOIN_PARAM].getValue())), 0, 2) : 1;
				static const char* abbr[] = {"Mitr", "Rnd", "Bvl"};
				return std::string(abbr[j]);
			},
			[m] {
				if (!m) return;
				auto* menu = createMenu();
				menu->addChild(createMenuLabel("Stroke join"));
				const int cur = clamp(int(std::round(m->params[VectorStyle::JOIN_PARAM].getValue())), 0, 2);
				for (int i = 0; i < 3; ++i)
					menu->addChild(createMenuItem(VectorStyle::joins[i], CHECKMARK(cur == i),
						[id = m->id, i] {
							if (auto* t = sc::findModule<VectorStyle>(id))
								t->getParamQuantity(VectorStyle::JOIN_PARAM)->setValue(float(i));
						}));
			});
		ports(VectorStyle::vecIn, true);
	}
};

// ============================================================================
// 2. Vector Merge (12 HP) — combine up to 4 VEC scenes with per-layer gating
// ============================================================================

struct VectorMerge : StyledModule {
	enum { ON_A, ON_B, ON_C, ON_D, ORDER_PARAM, NUM_PARAMS };
	enum { VEC_A, VEC_B, VEC_C, VEC_D, GATE_A, GATE_B, GATE_C, GATE_D, NUM_INPUTS };
	std::array<sc::SchmittGate, 4> gates;
	std::array<TimedValue<bool>, 4> gateHigh{TimedValue<bool>(true), TimedValue<bool>(true),
	                                         TimedValue<bool>(true), TimedValue<bool>(true)};
	std::array<std::atomic<int>, 4> rowCounts{};
	std::atomic<int> totalRows{0};

	VectorMerge() {
		config(NUM_PARAMS, NUM_INPUTS, 1, 0);
		const char* letters = "ABCD";
		for (int i = 0; i < 4; ++i) {
			const std::string l(1, letters[i]);
			configSwitch(ON_A + i, 0, 1, 1, "Layer " + l + " enable", {"Off", "On"});
			configInput(VEC_A + i, "Vector scene " + l);
			configInput(GATE_A + i, "Layer " + l + " gate");
			rowCounts[i].store(-1, std::memory_order_relaxed);
		}
		configSwitch(ORDER_PARAM, 0, 1, 0, "Layer order", {"A to D", "D to A"});
		configOutput(0, "Merged vector scene");
	}

	void process(const ProcessArgs& args) override {
		const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
		for (int i = 0; i < 4; ++i) {
			const bool active = inputs[GATE_A + i].isConnected()
				? (gates[i].process(inputs[GATE_A + i].getVoltage()), gates[i].isHigh())
				: (gates[i].process(0.f), true);
			gateHigh[i].store(active, std::memory_order_relaxed);
			if (capture) gateHigh[i].sampleAt(args.frame);
		}
	}
};

struct VectorMergeState : EvaluationState {
	static constexpr int outputCount = 1;
	bool accepts(int port) const { return port >= 0 && port < 4; }
	VectorState::Cache cache;
	std::vector<double> keyScratch;

	void releaseState() override { cache = {}; keyScratch.clear(); }

	Frame renderNode(const RenderContext& context, int) override {
		if (!module || module->isBypassed()) {
			if (module) {
				auto& m = *static_cast<VectorMerge*>(module);
				for (int i = 0; i < 4; ++i)
					m.rowCounts[i].store(-1, std::memory_order_relaxed);
				m.totalRows.store(0, std::memory_order_relaxed);
			}
			cache = {};
			return {};
		}
		auto& m = *static_cast<VectorMerge*>(module);
		const bool reverse = m.params[VectorMerge::ORDER_PARAM].getValue() >= .5f;
		keyScratch.clear();
		keyScratch.reserve(9);
		keyScratch.push_back(double(reverse));
		std::array<std::shared_ptr<const scv::Scene>, 4> owners;
		std::vector<const scv::Scene*> scenes;
		scenes.reserve(4);
		uint64_t combinedVersion = 0x9e3779b97f4a7c15ULL;
		for (int step = 0; step < 4; ++step) {
			const int slot = reverse ? (3 - step) : step;
			const bool on = m.params[VectorMerge::ON_A + slot].getValue() >= .5f &&
			                m.gateHigh[slot].load(std::memory_order_relaxed);
			keyScratch.push_back(double(on));
			if (!on) {
				m.rowCounts[slot].store(-2, std::memory_order_relaxed); // muted
				keyScratch.push_back(0.);
				continue;
			}
			bool patched = false;
			const Frame src = readGraphInput(getInput(VectorMerge::VEC_A + slot), context, &patched);
			if (!patched) {
				m.rowCounts[slot].store(-1, std::memory_order_relaxed);
				keyScratch.push_back(0.);
				continue;
			}
			if (src.error) return src;
			if (!src.scene) return {{}, "Connect a VEC output"};
			m.rowCounts[slot].store(int(src.scene->size()), std::memory_order_relaxed);
			combinedVersion = scv::mix(combinedVersion ^ scv::mix(src.version + uint64_t(slot) * 17ULL));
			keyScratch.push_back(double(src.version));
			owners[step] = src.scene;
			scenes.push_back(src.scene.get());
		}
		if (cache.matches(combinedVersion, keyScratch)) {
			m.totalRows.store(int(cache.frame.scene ? cache.frame.scene->size() : 0), std::memory_order_relaxed);
			return cache.frame;
		}
		std::vector<double> key = keyScratch;
		try {
			scv::Scene merged = scv::Scene::merge(scenes, 0);
			m.totalRows.store(int(merged.size()), std::memory_order_relaxed);
			return cache.store(combinedVersion, std::move(key), VectorState::result(std::move(merged)));
		} catch (const std::exception&) {
			return {{}, "Merged vector scene limit exceeded"};
		}
	}
};

struct VectorMergePanel : EvaluationPanel<VectorPanel, VectorMergeState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorMergeState>;
	explicit VectorMergePanel(VectorMerge* m) : Adapter(m, "Vector Merge") {
		vecui::addButton(this, {{inset, 48.f}, {156.f, 19.f}},
			[m] {
				const bool rev = m && m->params[VectorMerge::ORDER_PARAM].getValue() >= .5f;
				return rev ? "Order: D -> A (top last)" : "Order: A -> D (top last)";
			},
			[m] {
				if (!m) return;
				auto* q = m->getParamQuantity(VectorMerge::ORDER_PARAM);
				q->setValue(q->getValue() >= .5f ? 0.f : 1.f);
			});
		addChild(new Section({{inset, 72.f}, {156.f, 196.f}}, Section::Controls, 4));
		const char* letters = "ABCD";
		for (int i = 0; i < 4; ++i) {
			const float y = 96.5f + 49.f * i;
			auto* vp = createInputCentered<VideoPort>({31.f, y}, m, VectorMerge::VEC_A + i);
			vp->kind = VideoKind::Vector;
			addInput(vp);
			addInput(createInputCentered<CvPort>({63.f, y}, m, VectorMerge::GATE_A + i));
			vecui::addButton(this, {{82.f, y - 10.f}, {26.f, 20.f}},
				[i, letters] { return std::string(1, letters[i]); },
				[m, i] {
					if (!m) return;
					auto* q = m->getParamQuantity(VectorMerge::ON_A + i);
					q->setValue(q->getValue() >= .5f ? 0.f : 1.f);
				},
				[m, i] { return m && m->params[VectorMerge::ON_A + i].getValue() >= .5f && m->gateHigh[i].load(std::memory_order_relaxed); });
			addChild(new Caption({114.f, y - 5.f}, std::string("LAYER ") + letters[i], NVG_ALIGN_LEFT));
			auto* readout = new sc::ui::Caption({114.f, y + 1.f}, {52.f, 12.f}, "");
			readout->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
			addChild(readout);
			readouts.push_back([m, i, readout] {
				if (!m) { readout->text = "—"; return; }
				const int c = m->rowCounts[i].load(std::memory_order_relaxed);
				if (c == -2) readout->text = "muted";
				else if (c < 0) readout->text = "open";
				else readout->text = string::f("%d obj", c);
			});
		}
		auto* summary = new sc::ui::Caption({inset + 4.f, 306.f}, {106.f, 14.f}, "");
		summary->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
		addChild(summary);
		readouts.push_back([m, summary] {
			if (!m) { summary->text = "0 objects"; return; }
			summary->text = string::f("%d objects", m->totalRows.load(std::memory_order_relaxed));
		});
		ports(-1);
	}
};

// ============================================================================
// 3. Vector Select (12 HP) — drive per-object `selection` attribute [0, 1]
// ============================================================================

struct VectorSelect : VectorControls<6> {
	enum { COMBINE_PARAM = 12, INVERT_PARAM = 13 };
	static constexpr int maskIn = vecIn + 1;
	inline static const std::vector<std::string> modes{"Range", "Step", "Random", "Wave", "Radial", "Mask", "Uniform"};
	inline static const std::vector<std::string> combines{"Replace", "Multiply", "Add", "Max", "Subtract"};

	std::atomic<bool> textSources{false};
	std::string sourceKey = "index";
	std::mutex sourceMutex;

	VectorSelect() : VectorControls({{
		{"Mode", 0.f, 6.f, 0.f},
		{"Start", 0.f, 1.f, 0.f},
		{"Span", 0.f, 1.f, .5f},
		{"Softness", 0.f, 1.f, .05f},
		{"Rate / Y", 0.f, 1.f, .25f},
		{"Amount", 0.f, 1.f, 1.f}
	}}, true, false, false, modes, 2, 1) {
		configSwitch(COMBINE_PARAM, 0, 4, 0, "Combine mode", combines);
		configSwitch(INVERT_PARAM, 0, 1, 0, "Invert selection", {"Normal", "Invert"});
		configInput(maskIn, "Mask video (used in Mask mode)");
	}

	std::string getSource() {
		std::lock_guard<std::mutex> lock(sourceMutex);
		return sourceKey;
	}
	void setSource(std::string key) {
		{
			std::lock_guard<std::mutex> lock(sourceMutex);
			sourceKey = std::move(key);
		}
		++*takeRevision;
	}

	json_t* dataToJson() override {
		auto* data = sc::ModuleBase::dataToJson();
		const std::string src = getSource();
		json_object_set_new(data, "source", json_string(src.c_str()));
		return data;
	}
	void dataFromJson(json_t* data) override {
		sc::ModuleBase::dataFromJson(data);
		if (auto* s = json_object_get(data, "source"); s && json_is_string(s))
			setSource(json_string_value(s));
	}
};

struct VectorSelectState : VectorState {
	static constexpr int outputCount = 1;
	VectorSelectState() : VectorState(VectorSelect::vecIn) {}
	bool accepts(int port) const { return port == VectorSelect::vecIn || port == VectorSelect::maskIn; }

	RenderTarget maskDown;
	static constexpr int kMaskW = 128, kMaskH = 72;
	std::vector<uint8_t> maskPixels;
	std::string cachedSourceKey;
	uint64_t cachedMaskVer = 0;
	bool cachedHasMask = false;
	double lastUnversionedRead = -1.;

	void releaseState() override {
		maskDown.release();
		maskPixels.clear();
		cachedSourceKey.clear();
		cachedMaskVer = 0;
		cachedHasMask = false;
		lastUnversionedRead = -1.;
		VectorState::releaseState();
	}
	~VectorSelectState() override { maskDown.release(); }

	static float smoothEdge(float edge0, float edge1, float x) {
		if (edge1 <= edge0 + 1e-6f) return x >= edge0 ? 1.f : 0.f;
		const float t = clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
		return t * t * (3.f - 2.f * t);
	}

	float sampleMask(double worldX, double worldY, double aspect) const {
		if (maskPixels.size() < size_t(kMaskW * kMaskH * 4)) return 0.f;
		const double u = .5 + worldX / (2. * aspect);
		const double v = .5 + worldY * .5;
		if (u < 0. || u > 1. || v < 0. || v > 1.) return 0.f;
		const double fx = std::clamp(u * (kMaskW - 1), 0., double(kMaskW - 1));
		const double fy = std::clamp(v * (kMaskH - 1), 0., double(kMaskH - 1));
		const int x0 = int(fx), y0 = int(fy);
		const int x1 = std::min(x0 + 1, kMaskW - 1), y1 = std::min(y0 + 1, kMaskH - 1);
		const float tx = float(fx - x0), ty = float(fy - y0);
		auto lumaAt = [&](int x, int y) {
			const size_t k = size_t(y * kMaskW + x) * 4;
			const float r = maskPixels[k] / 255.f;
			const float g = maskPixels[k + 1] / 255.f;
			const float b = maskPixels[k + 2] / 255.f;
			const float a = maskPixels[k + 3] / 255.f;
			return (.2126f * r + .7152f * g + .0722f * b) * a;
		};
		const float a = lumaAt(x0, y0) * (1.f - tx) + lumaAt(x1, y0) * tx;
		const float b = lumaAt(x0, y1) * (1.f - tx) + lumaAt(x1, y1) * tx;
		return a * (1.f - ty) + b * ty;
	}

	Frame evaluateVector(const RenderContext& context, int, const scv::Scene* scene) override {
		auto& m = *static_cast<VectorSelect*>(module);
		m.textSources.store(scene->find("text.word") != nullptr, std::memory_order_relaxed);
		const int mode = clamp(int(std::round(m.value(0))), 0, 6);
		const float start = m.value(1);
		const float span = m.value(2);
		const float soft = m.value(3);
		const float rateY = m.value(4);
		const float amount = m.value(5);
		const int combine = clamp(int(std::round(m.params[VectorSelect::COMBINE_PARAM].getValue())), 0, 4);
		const bool invert = m.params[VectorSelect::INVERT_PARAM].getValue() >= .5f;
		const std::string srcKey = m.getSource();

		uint64_t maskVer = 0;
		bool hasMask = false;
		Frame mf;
		const Size canvas = context.format.canvas({1280, 720});
		const double aspect = double(canvas.width) / std::max(1, canvas.height);

		if (mode == 5) {
			bool maskPatched = false;
			mf = readGraphInput(getInput(VectorSelect::maskIn), context, &maskPatched);
			if (maskPatched && !mf.error && mf.texture.id) {
				hasMask = true;
				if (mf.version) {
					maskVer = mf.version;
				} else if (context.offline) {
					maskVer = uint64_t(std::llround(context.time * 1000000.));
				} else {
					// Live upstream without content version: throttle readbacks to ~30 Hz.
					if (lastUnversionedRead < 0. || context.time < lastUnversionedRead ||
					    context.time - lastUnversionedRead >= (1. / 30.)) {
						maskVer = cachedMaskVer + 1;
						lastUnversionedRead = context.time;
					} else {
						maskVer = cachedMaskVer;
					}
				}
			}
		}

		keyScratch.assign({double(mode), start, span, soft, rateY, amount,
		                   double(combine), double(invert),
		                   double(maskVer), mode == 4 || mode == 5 ? aspect : 0.});
		if (cachedSourceKey == srcKey && cachedHasMask == hasMask && cache[0].matches(sourceVersion, keyScratch))
			return cache[0].frame;
		std::vector<double> values = keyScratch;

		if (mode == 5 && hasMask && (!cachedHasMask || cachedMaskVer != maskVer)) {
			ScopedGlState guard;
			if (maskDown.resize({kMaskW, kMaskH}, GL_RGBA8)) {
				glBindFramebuffer(GL_FRAMEBUFFER, maskDown.fbo);
				glViewport(0, 0, kMaskW, kMaskH);
				context.program.draw(Pass::Preview, {kMaskW, kMaskH}, mf.texture);
				maskPixels.resize(size_t(kMaskW * kMaskH * 4));
				GLint prevPackBuf = 0;
				glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPackBuf);
				glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
				glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
				glPixelStorei(GL_PACK_ALIGNMENT, 1);
				glReadPixels(0, 0, kMaskW, kMaskH, GL_RGBA, GL_UNSIGNED_BYTE, maskPixels.data());
				glPopClientAttrib();
				glBindBuffer(GL_PIXEL_PACK_BUFFER, prevPackBuf);
				cachedMaskVer = maskVer;
				cachedHasMask = true;
			} else {
				hasMask = false;
				cachedHasMask = false;
				cachedMaskVer = 0;
			}
		} else if (!hasMask) {
			cachedHasMask = false;
			cachedMaskVer = 0;
		}
		cachedSourceKey = srcKey;

		const size_t n = scene->size();
		if (n == 0)
			return cache[0].store(sourceVersion, std::move(values), result(*scene));

		const scv::Column* srcCol = scene->find(srcKey);
		const scv::Column* prevSel = scene->find("selection");
		const scv::Column* randCol = scene->find("random");
		std::vector<scv::Affine> world;
		if (mode == 4 || mode == 5) world = scene->world();

		scv::Column outCol{scv::Domain::Object, std::vector<float>(n, 1.f)};
		const int stride = 2 + int(std::round(rateY * 14.f)); // 2..16
		const float cycles = .5f + rateY * 7.5f;
		const scv::Id seedOff = scv::Id(std::round(rateY * 64.f));

		for (size_t i = 0; i < n; ++i) {
			const float u = srcCol ? srcCol->at(i) : (n == 1 ? .5f : float(i) / float(n - 1));
			float s = 1.f;
			switch (mode) {
				case 0: { // Range
					const float lo = start;
					const float hi = start + span;
					const float f = std::max(0.f, soft * .5f);
					if (hi <= 1.f) {
						s = smoothEdge(lo - f, lo + f, u) * (1.f - smoothEdge(hi - f, hi + f, u));
					} else {
						// Wrap around [0, 1]
						const float a = smoothEdge(lo - f, lo + f, u);
						const float b = 1.f - smoothEdge((hi - 1.f) - f, (hi - 1.f) + f, u);
						s = std::max(a, b);
					}
					break;
				}
				case 1: { // Step (every N-th object)
					const float phase = float((i + size_t(std::round(start * float(stride)))) % size_t(stride)) / float(stride);
					const float duty = std::max(1.f / float(stride) - 1e-4f, span);
					const float f = soft * .25f;
					s = 1.f - smoothEdge(duty - f, duty + f, phase);
					break;
				}
				case 2: { // Random threshold
					const float r = seedOff == 0 && randCol
						? randCol->at(i)
						: scv::randomUnit(scene->topology().rows[i].id, seedOff);
					const float thr = clamp(span, 0.f, 1.f);
					const float f = soft * .5f;
					// Shift random distribution cyclically by start
					const float shifted = r + start - std::floor(r + start);
					s = 1.f - smoothEdge(thr - f, thr + f, shifted);
					break;
				}
				case 3: { // Wave
					const float ph = (u * cycles + start) * float(sc::kFullRotation);
					const float w = .5f + .5f * std::sin(ph);
					const float thr = 1.f - span;
					const float f = std::max(1e-4f, soft * .5f);
					s = soft < .01f ? (w >= thr ? 1.f : 0.f) : smoothEdge(thr - f, thr + f, w);
					break;
				}
				case 4: { // Radial distance from (cx, cy)
					const double cx = (start * 2. - 1.) * aspect;
					const double cy = rateY * 2. - 1.;
					const double dist = std::hypot(world[i].x - cx, world[i].y - cy);
					const float radius = span * 2.f;
					const float f = soft * 1.f;
					s = 1.f - smoothEdge(radius - f, radius + f, float(dist));
					break;
				}
				case 5: { // Video Mask sampling
					if (!hasMask) {
						s = 0.f;
					} else {
						const float luma = sampleMask(world[i].x, world[i].y, aspect);
						const float thr = rateY;
						const float f = soft * .5f;
						s = smoothEdge(thr - f, thr + f, luma) * clamp(span * 2.f, 0.f, 1.f);
					}
					break;
				}
				default: // Uniform
					s = span;
					break;
			}
			if (invert) s = 1.f - s;
			s = clamp(s * amount, 0.f, 1.f);
			const float prev = prevSel ? prevSel->at(i) : 1.f;
			switch (combine) {
				case 1: s = prev * s; break;
				case 2: s = clamp(prev + s, 0.f, 1.f); break;
				case 3: s = std::max(prev, s); break;
				case 4: s = clamp(prev - s, 0.f, 1.f); break;
				default: break; // Replace
			}
			outCol.values[i] = clamp(s, 0.f, 1.f);
		}
		return cache[0].store(sourceVersion, std::move(values), result(scene->with("selection", std::move(outCol))));
	}
};

struct VectorSelectPanel : EvaluationPanel<VectorPanel, VectorSelectState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorSelectState>;
	explicit VectorSelectPanel(VectorSelect* m) : Adapter(m, "Vector Select") {
		vecui::addButton(this, {{inset, 47.f}, {66.f, 19.f}},
			[m] {
				if (!m) return std::string("Index");
				const std::string k = m->getSource();
				for (const auto& d : vectorSources(true))
					if (d.id == k) return d.label;
				return k;
			},
			[m] {
				if (!m) return;
				auto* menu = createMenu();
				menu->addChild(createMenuLabel("Source attribute"));
				const std::string cur = m->getSource();
				for (const auto& d : vectorSources(m->textSources.load(std::memory_order_relaxed)))
					menu->addChild(createMenuItem(d.label, CHECKMARK(cur == d.id),
						[id = m->id, key = d.id] {
							if (auto* t = sc::findModule<VectorSelect>(id)) {
								const std::string before = t->getSource();
								if (before == key) return;
								t->setSource(key);
								sc::pushPropertyAction<VectorSelect, std::string>(t, "Change select source", before, key,
									[](VectorSelect* mod, const std::string& v) { mod->setSource(v); });
							}
						}));
			});
		vecui::addButton(this, {{81.f, 47.f}, {50.f, 19.f}},
			[m] {
				static const char* abbr[] = {"Repl", "Mult", "Add", "Max", "Sub"};
				const int c = m ? clamp(int(std::round(m->params[VectorSelect::COMBINE_PARAM].getValue())), 0, 4) : 0;
				return std::string(abbr[c]);
			},
			[m] {
				if (!m) return;
				auto* menu = createMenu();
				menu->addChild(createMenuLabel("Combine with incoming"));
				const int cur = clamp(int(std::round(m->params[VectorSelect::COMBINE_PARAM].getValue())), 0, 4);
				for (int i = 0; i < 5; ++i)
					menu->addChild(createMenuItem(VectorSelect::combines[i], CHECKMARK(cur == i),
						[id = m->id, i] {
							if (auto* t = sc::findModule<VectorSelect>(id))
								t->getParamQuantity(VectorSelect::COMBINE_PARAM)->setValue(float(i));
						}));
			});
		vecui::addButton(this, {{134.f, 47.f}, {34.f, 19.f}},
			[] { return "INV"; },
			[m] {
				if (!m) return;
				auto* q = m->getParamQuantity(VectorSelect::INVERT_PARAM);
				q->setValue(q->getValue() >= .5f ? 0.f : 1.f);
			},
			[m] { return m && m->params[VectorSelect::INVERT_PARAM].getValue() >= .5f; });

		addChild(new Section({{inset, 71.5f}, {156.f, 198.f}}, Section::Controls, 6));
		const char* names[] = {"MODE", "START", "SPAN", "SOFT", "RATE / Y", "AMOUNT"};
		for (int i = 0; i < 6; ++i) {
			const float y = 88.f + 33.f * i;
			addInput(createInputCentered<CvPort>({31, y}, m, i));
			auto knobs = sc::ui::addCvKnobPair(*this, {149.f, y}, m, i, 6 + i,
				[m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent);
			registerCvRow(getInput(i), 149.f, knobs);
			addChild(new Caption({49, y - 5}, names[i], NVG_ALIGN_LEFT));
			auto* readout = new sc::ui::Caption({49, y}, {78, 13}, "");
			readout->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
			addChild(readout);
			readouts.push_back([m, i, readout] {
				if (!m) return;
				const int mode = clamp(int(std::round(m->value(0))), 0, 6);
				if (i == 0) {
					readout->text = VectorSelect::modes[mode];
				} else if (i == 4) {
					const float v = m->value(4);
					if (mode == 1) readout->text = string::f("Step %d", 2 + int(std::round(v * 14.f)));
					else if (mode == 2) readout->text = string::f("Seed %d", int(std::round(v * 64.f)));
					else if (mode == 3) readout->text = string::f("%.1f cyc", .5f + v * 7.5f);
					else if (mode == 4) readout->text = string::f("Y %+.2f", v * 2.f - 1.f);
					else if (mode == 5) readout->text = string::f("Thr %.0f%%", v * 100.f);
					else readout->text = string::f("%.0f%%", v * 100.f);
				} else {
					readout->text = string::f("%.0f%%", m->value(i) * 100.f);
				}
			});
		}
		inputSection(2);
		videoIn(VectorSelect::vecIn, 0, "VEC")->kind = VideoKind::Vector;
		videoIn(VectorSelect::maskIn, 1, "MASK")->kind = VideoKind::Mask;
		outputSection(1);
		videoOutput(0, 0, 1, "VEC", VideoKind::Vector);
	}
};

// ============================================================================
// 4. Vector SVG (16 HP) — native SVG path loader emitting VEC scenes
// ============================================================================

struct VectorSvg : VectorControls<6, 5, true> {
	static constexpr size_t kMaxSvgBytes = SvgDocumentParser::maxSvgBytes;
	static constexpr size_t kMaxMorphBytes = SvgDocumentParser::maxMorphBytes;
	static constexpr size_t kMaxFrames = SvgDocumentParser::maxFrames;
	SvgDoc doc;
	std::mutex docMutex;
	std::atomic<uint64_t> revision{1};
	std::atomic<int> shapeCount{0};
	std::string parseError, fileError;

	VectorSvg() : VectorControls({{
		{"Scale", .05f, 4.f, 1.f},
		{"Shift X", -2.f, 2.f, 0.f},
		{"Shift Y", -2.f, 2.f, 0.f},
		{"Rotate", -180.f, 180.f, 0.f},
		{"Stroke", 0.f, 4.f, 1.f},
		{"Morph", 0.f, 1.f, 0.f}
	}}, false, false, false) {}

	SvgDoc getDoc() {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc;
	}
	SvgDoc getDoc(uint64_t& rev) {
		std::lock_guard<std::mutex> lock(docMutex);
		rev = revision.load(std::memory_order_relaxed);
		return doc;
	}
	size_t morphFrameCount() {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc.morphFrames.size();
	}
	std::string getName() {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc.name;
	}
	int getGrouping() {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc.grouping;
	}
	bool getKeepColors() {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc.keepColors;
	}
	bool hasDiskLinks() {
		std::lock_guard<std::mutex> lock(docMutex);
		return !doc.basePath.empty() || !doc.targetPath.empty() || !doc.folderPath.empty();
	}
	void setDoc(const SvgDoc& next) {
		{
			std::lock_guard<std::mutex> lock(docMutex);
			doc = next;
			parseError.clear();
			fileError.clear();
			shapeCount.store(0, std::memory_order_relaxed);
			revision.fetch_add(1, std::memory_order_relaxed);
		}
		++*takeRevision;
	}
	void editDoc(const SvgDoc& next) {
		const SvgDoc before = getDoc();
		if (before == next) return;
		setDoc(next);
		sc::pushPropertyAction<VectorSvg, SvgDoc>(this, "Edit SVG", before, next,
			[](VectorSvg* m, const SvgDoc& d) { m->setDoc(d); });
	}
	std::string getError() {
		std::lock_guard<std::mutex> lock(docMutex);
		return fileError.empty() ? parseError : fileError;
	}
	void setFileError(const std::string& e) {
		std::lock_guard<std::mutex> lock(docMutex);
		fileError = e;
	}
	void publishParsed(uint64_t rev, int count, const std::string& error) {
		std::lock_guard<std::mutex> lock(docMutex);
		if (revision.load(std::memory_order_relaxed) != rev) return;
		shapeCount.store(count, std::memory_order_relaxed);
		parseError = error;
	}

	json_t* dataToJson() override {
		auto* data = sc::ModuleBase::dataToJson();
		const SvgDoc d = getDoc();
		json_object_set_new(data, "name", json_string(d.name.c_str()));
		json_object_set_new(data, "svg", json_string(d.svg.c_str()));
		if (!d.morphFrames.empty()) {
			auto* frames = json_array();
			for (const auto& frame : d.morphFrames) {
				auto* item = json_object();
				json_object_set_new(item, "name", json_string(frame.name.c_str()));
				json_object_set_new(item, "svg", json_string(frame.svg.c_str()));
				json_array_append_new(frames, item);
			}
			json_object_set_new(data, "morphFrames", frames);
		}
		json_object_set_new(data, "grouping", json_integer(d.grouping));
		json_object_set_new(data, "keepColors", json_boolean(d.keepColors));
		return data;
	}
	void dataFromJson(json_t* data) override {
		sc::ModuleBase::dataFromJson(data);
		SvgDoc d;
		std::string error;
		if (auto* v = json_object_get(data, "name"); v && json_is_string(v)) d.name = json_string_value(v);
		if (auto* v = json_object_get(data, "svg"); v && json_is_string(v)) {
			bool san = false;
			if (json_string_length(v) <= kMaxSvgBytes) {
				d.svg = sanitizeSvgUtf8(std::string(json_string_value(v), json_string_length(v)), san);
			} else {
				d.svg.clear();
				error = "SVG > 512 KiB";
			}
		}
		if (auto* v = json_object_get(data, "grouping"); v && json_is_integer(v))
			d.grouping = json_integer_value(v) > 0 ? 1 : 0;
		if (auto* v = json_object_get(data, "keepColors"); v && json_is_boolean(v))
			d.keepColors = json_boolean_value(v);
		if (auto* frames = json_object_get(data, "morphFrames"); json_is_array(frames)) {
			size_t total = d.svg.size();
			if (json_array_size(frames) < kMaxFrames) {
				size_t i;
				json_t* item;
				json_array_foreach(frames, i, item) {
					const char* name = json_string_value(json_object_get(item, "name"));
					auto* svg = json_object_get(item, "svg");
					const size_t size = json_string_length(svg);
					if (!json_is_string(svg) || !size || size > kMaxSvgBytes ||
						(total += size) > kMaxMorphBytes) {
						d.morphFrames.clear();
						error = "Invalid embedded morph";
						break;
					}
					bool sanitized = false;
					d.morphFrames.push_back({name ? name : "", sanitizeSvgUtf8(std::string(json_string_value(svg), size), sanitized)});
				}
			} else error = "Need 2-32 SVG files";
		}
		setDoc(d);
		setFileError(error);
	}
};

struct VectorSvgState : VectorState {
	static constexpr int outputCount = 1;

	using SvgFrame = SvgDocumentParser::SvgFrame;
	uint64_t parsedRev = 0;
	bool parsedOk = false;
	std::vector<SvgFrame> parsedFrames;

	void releaseState() override {
		parsedRev = 0;
		parsedOk = false;
		parsedFrames.clear();
		VectorState::releaseState();
	}

	bool ensureParsed(VectorSvg& m, uint64_t& rev) {
		if (parsedRev == rev) return parsedOk;
		auto result = SvgDocumentParser::parse(m.getDoc(rev));
		parsedFrames = std::move(result.frames);
		parsedRev = rev;
		parsedOk = !parsedFrames.empty();
		m.publishParsed(rev, parsedOk ? int(parsedFrames.front().scene.size()) : 0, result.error);
		return parsedOk;
	}

	Frame evaluateVector(const RenderContext&, int, const scv::Scene*) override {
		auto& m = *static_cast<VectorSvg*>(module);
		uint64_t rev = m.revision.load(std::memory_order_relaxed);
		const double scale = m.value(0);
		const double tx = m.value(1);
		const double ty = m.value(2);
		const double rot = m.value(3);
		const double strokeMul = m.value(4);
		const float rawMorph = m.value(5);
		const double morph = std::isfinite(rawMorph) ? clamp(rawMorph, 0.f, 1.f) : 0.;
		if (!ensureParsed(m, rev)) return {{}, "Invalid SVG file"};
		keyScratch.assign({scale, tx, ty, rot, strokeMul, parsedFrames.size() > 1 ? morph : 0.});
		if (cache[0].matches(rev, keyScratch)) return cache[0].frame;
		std::vector<double> values = keyScratch;

		const double position = morph * double(parsedFrames.size() - 1);
		const size_t index = size_t(position);
		const double fraction = position - double(index);
		const auto& from = parsedFrames[index];
		const auto& to = parsedFrames[std::min(index + 1, parsedFrames.size() - 1)];
		scv::Scene scene = fraction > 0. ? scv::interpolateCompatibleSvgMorph(from.scene, to.scene, fraction) : from.scene;
		if (scene.size() == 0)
			return cache[0].store(rev, std::move(values), result(scv::Scene{}));
		const float sm = float(std::max(0., strokeMul));
		if (std::abs(sm - 1.f) > 1e-5f) {
			scene = scene.style([&](size_t, const scv::Style& cur) {
				scv::Style next = cur;
				next.strokeWidth = cur.strokeWidth * sm;
				return next;
			});
		}

		const double rad = rot * sc::kFullRotation / 360.;
		scv::Transform globalXform;
		globalXform.position = {tx, ty};
		globalXform.scale = {scale, scale};
		globalXform.radians = rad;
		const scv::Affine globalMat = globalXform.matrix(1.);

		// Place each shape at its own pivot transformed by global scale/rotation/shift
		// without re-running Scene constructor validation.
		scene = scene.transform([&](size_t i) {
			const scv::Vec pos = globalMat(from.pivots[i]*(1.-fraction) + to.pivots[i]*fraction);
			scv::Transform t;
			t.position = pos;
			t.scale = {scale, scale};
			t.radians = rad;
			return t;
		});
		return cache[0].store(rev, std::move(values), result(std::move(scene)));
	}
};

struct VectorSvgPanel : EvaluationPanel<VectorPanel, VectorSvgState> {
	using Adapter = EvaluationPanel<VectorPanel, VectorSvgState>;

	using LoadAction = bool (*)(SvgDoc&, const std::string&, std::string&);
	static bool load(VectorSvg* m, const std::string& path, LoadAction action) {
		if (!m || path.empty()) return false;
		try {
			auto next = m->getDoc();
			std::string error;
			if (!action(next, path, error)) { m->setFileError(error); return false; }
			m->editDoc(next);
			m->setFileError("");
			return true;
		} catch (const std::exception&) {
			m->setFileError("Cannot load SVG");
			return false;
		}
	}
	static void reload(VectorSvg* m) {
		if (!m) return;
		try {
			auto next = m->getDoc();
			std::string error;
			if (!SvgFileLoader::reload(next, error)) { m->setFileError(error); return; }
			m->editDoc(next);
			m->setFileError("");
		} catch (const std::exception&) {
			m->setFileError("Cannot reload SVG");
		}
	}

	static void browse(int64_t id, LoadAction action, bool folder = false) {
		auto* filters = folder ? nullptr : osdialog_filters_parse("SVG artwork:svg");
		std::unique_ptr<char, decltype(&std::free)> choice(
			osdialog_file(folder ? OSDIALOG_OPEN_DIR : OSDIALOG_OPEN, nullptr, nullptr, filters), std::free);
		if (filters) osdialog_filters_free(filters);
		if (choice)
			load(sc::findModule<VectorSvg>(id), choice.get(), action);
	}

	static void showMorphMenu(VectorSvg* m) {
		const int64_t id = m->id;
		auto* menu = createMenu();
		menu->addChild(createMenuLabel("SVG morph"));
		menu->addChild(createMenuItem("Load target SVG…", "", [id] { browse(id, SvgFileLoader::target); }));
		menu->addChild(createMenuItem("Load keyframe folder…", "", [id] { browse(id, SvgFileLoader::folder, true); }));
		menu->addChild(createMenuItem("Clear morph", "", [id] {
			if (auto* t = sc::findModule<VectorSvg>(id)) {
				auto doc = t->getDoc();
				SvgFileLoader::clearMorph(doc);
				t->editDoc(doc);
			}
		}, m->morphFrameCount() == 0));
	}

	static void showPresets(VectorSvg* m) {
		auto* menu = createMenu();
		menu->addChild(createMenuLabel("Built-in presets"));
		const auto doc = m->getDoc();
		for (const auto& p : svgPresets()) {
			const bool selected = doc.name == p.name && doc.svg == p.svg && doc.morphFrames.empty();
			menu->addChild(createMenuItem(p.name, CHECKMARK(selected), [id = m->id, p] {
				if (auto* t = sc::findModule<VectorSvg>(id)) {
					auto next = t->getDoc();
					next.name = p.name;
					next.svg = p.svg;
					SvgFileLoader::clearMorph(next);
					next.basePath.clear();
					t->editDoc(next);
				}
			}));
		}
	}

	static void showResources(VectorSvg* m) {
		const auto doc = m->getDoc();
		const auto path = !doc.folderPath.empty() ? std::filesystem::u8path(doc.folderPath)
			: std::filesystem::u8path(!doc.basePath.empty() ? doc.basePath : doc.targetPath).parent_path();
		auto* menu = createMenu();
		menu->addChild(createMenuLabel(doc.name));
		const std::string error = m->getError();
		if (!error.empty()) menu->addChild(createMenuLabel(error));
		menu->addChild(createMenuItem("Open source folder", "", [path] { system::openDirectory(path.u8string()); },
			path.empty()));
		menu->addChild(createMenuItem("Keep embedded artwork only", "", [id = m->id] {
			if (auto* t = sc::findModule<VectorSvg>(id)) {
				auto next = t->getDoc();
				next.basePath.clear();
				next.targetPath.clear();
				next.folderPath.clear();
				t->editDoc(next);
			}
		}, !m->hasDiskLinks()));
	}

	template <typename Value, typename Choices>
	static void showOptions(VectorSvg* m, const Choices& choices, Value SvgDoc::*field) {
		const auto doc = m->getDoc();
		auto* menu = createMenu();
		for (const auto& choice : choices) {
			menu->addChild(createMenuItem(choice.second, CHECKMARK(doc.*field == choice.first),
				[id = m->id, field, value = choice.first] {
					if (auto* t = sc::findModule<VectorSvg>(id)) {
						auto next = t->getDoc();
						next.*field = value;
						t->editDoc(next);
					}
				}));
		}
	}

	sc::ui::PanelActionButton* panelButton(Vec pos, float width, const char* icon, const char* hint,
		std::function<void()> action, std::function<std::string()> label = {}) {
		auto* button = createWidget<sc::ui::PanelActionButton>(pos);
		button->box.size.x = width;
		button->text = hint;
		button->activate = std::move(action);
		if (icon) button->icon = sc::ui::PanelIcon(pluginInstance, icon);
		if (label) {
			button->chevron = sc::ui::PanelIcon(pluginInstance, "expand_more");
			button->value = std::move(label);
			button->hint = [button] { return button->text + "\n" + button->value(); };
		}
		addChild(button);
		return button;
	}

	struct Status : widget::TransparentWidget {
		sc::ui::PanelIcon info{pluginInstance, "info"};
		std::string summary;
		std::string detail;
		void draw(const DrawArgs& args) override {
			const auto p = sc::surfacePalette();
			nvgSave(args.vg);
			nvgIntersectScissor(args.vg, 0.f, 0.f, box.size.x, box.size.y);
			drawText(args.vg, {0.f, 7.f}, summary, 8.5f, NVG_ALIGN_LEFT, p.panelInk);
			info.draw(args.vg, {5.5f, 21.f}, 11.f, p.mutedInk);
			drawText(args.vg, {15.f, 21.f}, detail, 8.f, NVG_ALIGN_LEFT, p.mutedInk);
			nvgRestore(args.vg);
		}
	};

	explicit VectorSvgPanel(VectorSvg* m) : Adapter(m, "SVG", 16) {
		using sc::ui::PanelGrid;
		constexpr auto grid = PanelGrid::Compact;
		constexpr float buttonSize = sc::ui::kPanelActionSize;
		constexpr float buttonStep = buttonSize + sc::ui::kPanelActionGap;
		constexpr float previewX = 130.f;
		constexpr float rowHeight = sc::ui::kCompactRowPitch;
		const float right = box.size.x - inset;
		const float bodyTop = sc::ui::rowY(2, grid) - rowHeight / 2.f;
		const float previewWidth = right - previewX;
		constexpr float previewHeight = 3.f * rowHeight;
		const auto buttonTop = [](int row) { return sc::ui::rowY(row, grid) - buttonSize / 2.f; };

		panelButton({inset, buttonTop(0)}, right - inset, nullptr, "Built-in SVG presets",
			[m] { if (m) showPresets(m); }, [m] { return m ? m->getName() : std::string("Signal Emblem"); });
		panelButton({inset, buttonTop(1)}, buttonSize, "folder_open", "Open SVG…",
			[m] { if (m) browse(m->id, SvgFileLoader::source); });
		auto* reloadButton = panelButton({inset + buttonStep, buttonTop(1)}, buttonSize, "refresh",
			"Reload SVG and keyframes from disk", [m] { reload(m); });
		reloadButton->enabled = [m] { return m && m->hasDiskLinks(); };
		reloadButton->hint = [m] {
			return m && m->hasDiskLinks() ? "Reload SVG and keyframes from disk" : "Reload requires a file opened in this session";
		};
		panelButton({right - buttonStep - buttonSize, buttonTop(1)}, buttonSize, "animation", "Morph keyframes",
			[m] { if (m) showMorphMenu(m); });
		panelButton({right - buttonSize, buttonTop(1)}, buttonSize, "more_horiz", "SVG resource actions",
			[m] { if (m) showResources(m); });

		addChild(new sc::ui::SectionCard({inset, bodyTop}, {114.f, 6.f * rowHeight}, sc::ui::SectionCard::Kind::Cv));
		const char* names[] = {"SCALE", "SHIFT X", "SHIFT Y", "ROTATE", "STROKE", "MORPH"};
		for (int i = 0; i < 6; ++i) {
			const float y = sc::ui::rowY(i + 2, grid);
			auto* input = createInputCentered<CvPort>({sc::ui::kCvInputX, y}, m, m ? m->cvId(i) : i);
			addInput(input);
			auto knob = sc::ui::addCvKnobPair(*this, {sc::ui::kCvKnobX, y}, m, m ? m->baseId(i) : (i == 5 ? 10 : i),
				m ? m->influenceId(i) : (i == 5 ? 11 : 5 + i),
				[m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent);
			registerCvRow(input, sc::ui::kCvKnobX, knob);
			addChild(new Caption({sc::ui::kCvCaptionX, y - 5.f}, names[i], NVG_ALIGN_LEFT));
			auto* readout = new sc::ui::Caption({sc::ui::kCvCaptionX, y}, {45.f, 13.f}, "");
			readout->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
			addChild(readout);
			readouts.push_back([m, i, readout] {
				if (!m) return;
				if (i == 3) readout->text = string::f("%.1f°", m->value(i));
				else if (i == 5) readout->text = string::f("%.0f%%", m->value(i)*100.f);
				else if (i == 0 || i == 4) readout->text = string::f("%.2f×", m->value(i));
				else readout->text = string::f("%+.2f", m->value(i));
			});
		}

		addChild(new Section({{previewX, bodyTop}, {previewWidth, previewHeight}}, Section::Glass));
		auto* preview = new Preview;
		preview->box = {{previewX + 2.f, bodyTop + 2.f}, {previewWidth - 4.f, previewHeight - 4.f}};
		preview->fullscreen = true;
		preview->vectorScenePreview = true;
		preview->vectorCanvas = {96, 96};
		preview->source = [this](const RenderContext& context) { return render(context, 0); };
		addChild(preview);

		static const std::array<std::pair<int, const char*>, 2> groups{{{0, "Per Shape"}, {1, "Combined"}}};
		static const std::array<std::pair<bool, const char*>, 2> colors{{{true, "SVG Colors"}, {false, "White"}}};
		panelButton({previewX, buttonTop(5)}, previewWidth, "category", "Grouping",
			[m] { if (m) showOptions(m, groups, &SvgDoc::grouping); },
			[m] { return groups[m ? m->getGrouping() : 0].second; });
		panelButton({previewX, buttonTop(6)}, previewWidth, "palette", "Paint",
			[m] { if (m) showOptions(m, colors, &SvgDoc::keepColors); },
			[m] { return colors[m && !m->getKeepColors() ? 1 : 0].second; });

		auto* status = new Status;
		status->box = {{inset + 2.f, 312.f}, {170.f, 28.f}};
		addChild(status);
		readouts.push_back([m, status] {
			const auto error = m ? m->getError() : std::string();
			const int shapes = m ? m->shapeCount.load(std::memory_order_relaxed) : 5;
			const size_t keys = m ? m->morphFrameCount() : 0;
			const auto count = string::f("%d %s", shapes, shapes == 1 ? "shape" : "shapes");
			status->summary = !error.empty() ? error : keys ? count + string::f(" · %zu keyframes", keys + 1) : count;
			status->detail = m && m->hasDiskLinks() ? "Linked · embedded" : "Embedded artwork";
		});
		ports(-1);
	}
};

} // namespace video
