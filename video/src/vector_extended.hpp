#pragma once

#include "vector_modules.hpp"
#include "../vector/include/scv/svg_morph.hpp"
#include <nanosvg.h>
#include <osdialog.h>
#include <cstring>
#include <filesystem>
#include <fstream>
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

inline std::string sanitizeUtf8(const std::string& raw, bool& sanitized) {
	sanitized = false;
	std::string out;
	out.reserve(raw.size());
	const size_t n = raw.size();
	size_t i = 0;
	while (i < n) {
		const unsigned char c = static_cast<unsigned char>(raw[i]);
		if (c == 0) {
			sanitized = true;
			++i;
			continue;
		}
		if (c < 0x80) {
			out.push_back(char(c));
			++i;
		} else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
			const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
			const uint32_t cp = ((c & 0x1Fu) << 6) | (c1 & 0x3Fu);
			if ((c1 & 0xC0) == 0x80 && cp >= 0x80) {
				out.append(raw, i, 2);
				i += 2;
			} else {
				sanitized = true;
				out.push_back('?');
				++i;
			}
		} else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
			const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
			const unsigned char c2 = static_cast<unsigned char>(raw[i + 2]);
			const uint32_t cp = ((c & 0x0Fu) << 12) | ((c1 & 0x3Fu) << 6) | (c2 & 0x3Fu);
			if ((c1 & 0xC0) == 0x80 && (c2 & 0xC0) == 0x80 && cp >= 0x800 && (cp < 0xD800 || cp > 0xDFFF)) {
				out.append(raw, i, 3);
				i += 3;
			} else {
				sanitized = true;
				out.push_back('?');
				++i;
			}
		} else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
			const unsigned char c1 = static_cast<unsigned char>(raw[i + 1]);
			const unsigned char c2 = static_cast<unsigned char>(raw[i + 2]);
			const unsigned char c3 = static_cast<unsigned char>(raw[i + 3]);
			const uint32_t cp = ((c & 0x07u) << 18) | ((c1 & 0x3Fu) << 12) | ((c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
			if ((c1 & 0xC0) == 0x80 && (c2 & 0xC0) == 0x80 && (c3 & 0xC0) == 0x80 && cp >= 0x10000 && cp <= 0x10FFFF) {
				out.append(raw, i, 4);
				i += 4;
			} else {
				sanitized = true;
				out.push_back('?');
				++i;
			}
		} else {
			sanitized = true;
			out.push_back('?');
			++i;
		}
	}
	return out;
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
					break;
				case 1: // Outline (no fill, stroke only)
					target.hasFill = false;
					target.stroke = col;
					target.strokeWidth = width;
					break;
				case 2: // Stroke (keep existing fill)
					target.stroke = col;
					target.strokeWidth = width;
					break;
				default: // Both (fill + stroke)
					target.hasFill = true;
					target.fill = col;
					target.stroke = col;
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
			sc::ui::addAttributeKnobPair(*this, {62, y}, m, i, 6 + i, 12 + i, binding,
				[m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent,
				[m, i] { return m ? m->offset(i) : 0.f; });
			addChild(new Caption({81, y - 5}, names[i], NVG_ALIGN_LEFT));
			auto* caption = new sc::ui::AttributeCaption(binding, [m, i] {
				if (!m) return std::string();
				const float v = m->params[i].getValue();
				if (i == 0) return string::f("%.0f°  %+.0f%%", v, m->params[i + 6].getValue() * 100.f);
				if (i == 4) return string::f("%.3f  %+.0f%%", v, m->params[i + 6].getValue() * 100.f);
				return string::f("%.0f%%  %+.0f%%", v * 100.f, m->params[i + 6].getValue() * 100.f);
			}, [m, i] { return m ? m->params[i + 12].getValue() : 0.f; });
			caption->box.pos = {81, y};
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
			sc::ui::addCvKnobPair(*this, {62, y}, m, i, 6 + i,
				[m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent);
			addChild(new Caption({81, y - 5}, names[i], NVG_ALIGN_LEFT));
			auto* readout = new sc::ui::Caption({81, y}, {78, 13}, "");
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

struct SvgPreset {
	const char* name;
	const char* svg;
};

inline const std::vector<SvgPreset>& svgPresets() {
	static const std::vector<SvgPreset> presets{
		{"Signal Emblem",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<circle cx='100' cy='100' r='82' fill='none' stroke='#e5334b' stroke-width='8'/>"
			"<polygon points='100,28 164,142 36,142' fill='none' stroke='#f4f3ef' stroke-width='7' stroke-linejoin='round'/>"
			"<circle cx='100' cy='104' r='22' fill='#e5334b'/>"
			"<line x1='100' y1='8' x2='100' y2='36' stroke='#f4f3ef' stroke-width='5' stroke-linecap='round'/>"
			"<line x1='100' y1='164' x2='100' y2='192' stroke='#f4f3ef' stroke-width='5' stroke-linecap='round'/>"
			"</svg>"},
		{"Starburst",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<polygon points='100,10 118,72 182,58 134,100 182,142 118,128 100,190 82,128 18,142 66,100 18,58 82,72' fill='#f4f3ef'/>"
			"<circle cx='100' cy='100' r='26' fill='#e5334b'/>"
			"<circle cx='100' cy='100' r='10' fill='#141416'/>"
			"</svg>"},
		{"Reticle",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<circle cx='100' cy='100' r='74' fill='none' stroke='#f4f3ef' stroke-width='4'/>"
			"<circle cx='100' cy='100' r='44' fill='none' stroke='#20e6c1' stroke-width='3'/>"
			"<line x1='10' y1='100' x2='68' y2='100' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<line x1='132' y1='100' x2='190' y2='100' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<line x1='100' y1='10' x2='100' y2='68' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<line x1='100' y1='132' x2='100' y2='190' stroke='#f4f3ef' stroke-width='4' stroke-linecap='round'/>"
			"<rect x='94' y='94' width='12' height='12' fill='#e5334b'/>"
			"</svg>"},
		{"Circuit",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<rect x='24' y='24' width='152' height='152' rx='18' fill='none' stroke='#6491ff' stroke-width='6'/>"
			"<polyline points='44,100 76,100 92,62 108,138 124,100 156,100' fill='none' stroke='#20e6c1' stroke-width='7' stroke-linecap='round' stroke-linejoin='round'/>"
			"<circle cx='44' cy='100' r='8' fill='#f4f3ef'/>"
			"<circle cx='156' cy='100' r='8' fill='#f4f3ef'/>"
			"</svg>"},
		{"Rings",
			"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 200'>"
			"<circle cx='76' cy='100' r='54' fill='none' stroke='#e5334b' stroke-width='10'/>"
			"<circle cx='124' cy='100' r='54' fill='none' stroke='#20e6c1' stroke-width='10'/>"
			"<circle cx='100' cy='62' r='36' fill='none' stroke='#6491ff' stroke-width='8'/>"
			"</svg>"}
	};
	return presets;
}

struct SvgKeyframe {
	std::string name, svg;
	bool operator==(const SvgKeyframe& o) const { return name == o.name && svg == o.svg; }
};

struct SvgDoc {
	std::string name = "Signal Emblem";
	std::string svg = svgPresets()[0].svg;
	std::vector<SvgKeyframe> morphFrames;
	int grouping = 0; // 0 = Per Shape, 1 = Combined
	bool keepColors = true;

	bool operator==(const SvgDoc& o) const {
		return name == o.name && svg == o.svg &&
		       grouping == o.grouping && keepColors == o.keepColors && morphFrames == o.morphFrames;
	}
};

struct VectorSvg : VectorControls<6, 5, true> {
	static constexpr size_t kMaxSvgBytes = 512 * 1024;
	static constexpr size_t kMaxMorphBytes = 4 * 1024 * 1024;
	static constexpr size_t kMaxFrames = 32;
	SvgDoc doc;
	std::string runtimePath; // Session-only; never serialized to .vcv patches.
	std::mutex docMutex;
	std::atomic<uint64_t> revision{1};
	std::atomic<int> shapeCount{0};
	std::string parseError;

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
	void setDoc(const SvgDoc& next) {
		{
			std::lock_guard<std::mutex> lock(docMutex);
			doc = next;
		}
		revision.fetch_add(1, std::memory_order_relaxed);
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
		return parseError;
	}
	void setError(const std::string& e) {
		std::lock_guard<std::mutex> lock(docMutex);
		parseError = e;
	}

	void setRuntimePath(const std::string& p) {
		std::lock_guard<std::mutex> lock(docMutex);
		runtimePath = p;
	}
	std::string getRuntimePath() {
		std::lock_guard<std::mutex> lock(docMutex);
		return runtimePath;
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
		if (auto* v = json_object_get(data, "name"); v && json_is_string(v)) d.name = json_string_value(v);
		if (auto* v = json_object_get(data, "svg"); v && json_is_string(v)) {
			bool san = false;
			std::string raw = json_string_value(v);
			if (raw.size() <= kMaxSvgBytes) {
				d.svg = vecui::sanitizeUtf8(raw, san);
			} else {
				d.svg.clear();
				setError("SVG > 512 KiB");
			}
		}
		if (auto* v = json_object_get(data, "grouping"); v && json_is_integer(v))
			d.grouping = clamp(int(json_integer_value(v)), 0, 1);
		if (auto* v = json_object_get(data, "keepColors"); v && json_is_boolean(v))
			d.keepColors = json_boolean_value(v);
		if (auto* frames = json_object_get(data, "morphFrames"); json_is_array(frames)) {
			size_t total = d.svg.size();
			if (json_array_size(frames) < kMaxFrames) {
				size_t i;
				json_t* item;
				json_array_foreach(frames, i, item) {
					const char* name = json_string_value(json_object_get(item, "name"));
					const char* svg = json_string_value(json_object_get(item, "svg"));
					if (!svg || !*svg || std::strlen(svg) > kMaxSvgBytes ||
						(total += std::strlen(svg)) > kMaxMorphBytes) {
						d.morphFrames.clear();
						break;
					}
					bool sanitized = false;
					d.morphFrames.push_back({name ? name : "", vecui::sanitizeUtf8(svg, sanitized)});
				}
			}
		}
		setDoc(d);
	}
};

struct VectorSvgState : VectorState {
	static constexpr int outputCount = 1;

	static scv::Color unpackNsvgColor(unsigned int c) {
		return {
			float(c & 0xFFu) / 255.f,
			float((c >> 8) & 0xFFu) / 255.f,
			float((c >> 16) & 0xFFu) / 255.f,
			float((c >> 24) & 0xFFu) / 255.f
		};
	}

	static scv::Color paintColor(const NSVGpaint& paint, bool& active) {
		if (paint.type == NSVG_PAINT_COLOR) {
			active = true;
			return unpackNsvgColor(paint.color);
		}
		if ((paint.type == NSVG_PAINT_LINEAR_GRADIENT || paint.type == NSVG_PAINT_RADIAL_GRADIENT) &&
		    paint.gradient && paint.gradient->nstops > 0) {
			active = true;
			return unpackNsvgColor(paint.gradient->stops[0].color);
		}
		active = false;
		return {1.f, 1.f, 1.f, 1.f};
	}

	struct SvgFrame {
		scv::Scene scene;
		std::vector<scv::Vec> pivots;
	};
	uint64_t parsedRev = 0;
	bool parsedOk = false;
	std::vector<SvgFrame> parsedFrames;

	void releaseState() override {
		parsedRev = 0;
		parsedOk = false;
		parsedFrames.clear();
		VectorState::releaseState();
	}

	using ImagePtr = std::unique_ptr<NSVGimage, decltype(&nsvgDelete)>;
	static ImagePtr parseImage(std::string svg) {
		return ImagePtr(svg.empty() ? nullptr : nsvgParse(&svg[0], "px", 96.f), nsvgDelete);
	}

	struct Bounds {
		double minX = 1e30, minY = 1e30, maxX = -1e30, maxY = -1e30;
		void include(const NSVGimage& img) {
			for (NSVGshape* sh = img.shapes; sh; sh = sh->next) {
				if (!(sh->flags & NSVG_FLAGS_VISIBLE) || !sh->paths) continue;
				minX = std::min(minX, double(sh->bounds[0]));
				minY = std::min(minY, double(sh->bounds[1]));
				maxX = std::max(maxX, double(sh->bounds[2]));
				maxY = std::max(maxY, double(sh->bounds[3]));
			}
		}
	};

	static SvgFrame parseFrame(const NSVGimage* img, const SvgDoc& d, Bounds bounds) {
		SvgFrame frame;
		if (!(bounds.minX < bounds.maxX) && !(bounds.minY < bounds.maxY)) {
			bounds = {0., 0., std::max(1., double(img->width)), std::max(1., double(img->height))};
		}
		const double cx = .5 * (bounds.minX + bounds.maxX);
		const double cy = .5 * (bounds.minY + bounds.maxY);
		const double extent = std::max({bounds.maxX - bounds.minX, bounds.maxY - bounds.minY, 1e-4});
		const double normScale = 1.6 / extent;

		scv::Topology topo;
		std::vector<scv::Style> styles;
		const bool combined = d.grouping == 1;
		scv::Geometry combinedGeom;
		bool hasCombinedStyle = false;
		bool combinedHasFillColor = false;
		scv::Style combinedStyle;
		float combinedBaseStroke = 0.f;
		bool combinedAnyOpen = false;
		bool combinedAnyFill = false;

		auto makeStyle = [&](NSVGshape* sh, bool hasFill, const scv::Color& fillCol,
		                     bool hasStroke, const scv::Color& strokeCol, float baseSw) {
			scv::Style st;
			if (d.keepColors) {
				st.hasFill = hasFill;
				st.fill = fillCol;
				st.stroke = strokeCol;
				st.strokeWidth = baseSw;
				st.opacity = clamp(sh->opacity, 0.f, 1.f);
				st.miterLimit = std::max(1.f, sh->miterLimit > 0.f ? sh->miterLimit : 4.f);
				st.cap = sh->strokeLineCap == NSVG_CAP_BUTT ? scv::LineCap::Butt
					: sh->strokeLineCap == NSVG_CAP_SQUARE ? scv::LineCap::Square : scv::LineCap::Round;
				st.join = sh->strokeLineJoin == NSVG_JOIN_MITER ? scv::LineJoin::Miter
					: sh->strokeLineJoin == NSVG_JOIN_BEVEL ? scv::LineJoin::Bevel : scv::LineJoin::Round;
			} else {
				st.hasFill = hasFill;
				st.fill = {1.f, 1.f, 1.f, 1.f};
				st.stroke = {1.f, 1.f, 1.f, 1.f};
				st.strokeWidth = baseSw;
			}
			return st;
		};

		uint64_t nextId = 1;
		for (NSVGshape* sh = img->shapes; sh; sh = sh->next) {
			if (!(sh->flags & NSVG_FLAGS_VISIBLE) || !sh->paths) continue;
			bool hasFill = false, hasStroke = false;
			const scv::Color fillCol = paintColor(sh->fill, hasFill);
			const scv::Color strokeCol = paintColor(sh->stroke, hasStroke);
			const float baseSw = hasStroke ? float(sh->strokeWidth * normScale) : 0.f;
			if (!hasFill && baseSw <= 1e-6f) continue;

			// Compute per-shape pivot in normalized scene coordinates
			const double sCx = ((.5 * (sh->bounds[0] + sh->bounds[2])) - cx) * normScale;
			const double sCy = -((.5 * (sh->bounds[1] + sh->bounds[3])) - cy) * normScale;
			const double pivX = combined ? 0. : sCx;
			const double pivY = combined ? 0. : sCy;

			scv::Geometry geom;
			geom.fill = sh->fillRule == NSVG_FILLRULE_EVENODD
				? scv::Geometry::Fill::EvenOdd : scv::Geometry::Fill::NonZero;
			bool shapeHasOpen = false;
			for (NSVGpath* p = sh->paths; p; p = p->next) {
				if (!p->pts || p->npts < 4) continue;
				auto pt = [&](int idx) -> scv::Vec {
					return {(double(p->pts[idx * 2]) - cx) * normScale - pivX,
					        -(double(p->pts[idx * 2 + 1]) - cy) * normScale - pivY};
				};
				scv::Path sp;
				sp.start = pt(0);
				sp.closed = p->closed != 0;
				if (!sp.closed) shapeHasOpen = true;
				for (int i = 0; i + 3 < p->npts; i += 3) {
					sp.segments.push_back({scv::Segment::Type::Cubic, pt(i + 3), pt(i + 1), pt(i + 2)});
				}
				if (!sp.segments.empty()) {
					if (combined) combinedGeom.paths.push_back(std::move(sp));
					else geom.paths.push_back(std::move(sp));
				}
			}
			if (combined) {
				if (!hasCombinedStyle) {
					combinedGeom.fill = geom.fill;
					combinedStyle = makeStyle(sh, hasFill, fillCol, hasStroke, strokeCol, baseSw);
					combinedBaseStroke = baseSw;
					hasCombinedStyle = true;
					if (hasFill) combinedHasFillColor = true;
				} else {
					if (hasFill && !combinedHasFillColor) {
						combinedStyle.fill = d.keepColors ? fillCol : scv::Color{1.f, 1.f, 1.f, 1.f};
						combinedHasFillColor = true;
					}
					if (baseSw > combinedBaseStroke && combinedBaseStroke <= 1e-6f) {
						combinedStyle.stroke = d.keepColors ? strokeCol : scv::Color{1.f, 1.f, 1.f, 1.f};
						combinedBaseStroke = baseSw;
						combinedStyle.strokeWidth = baseSw;
					}
				}
				if (shapeHasOpen) combinedAnyOpen = true;
				if (hasFill) combinedAnyFill = true;
				continue;
			}
			if (geom.paths.empty()) continue;

			const scv::Style st = makeStyle(sh, hasFill, fillCol, hasStroke, strokeCol, baseSw);
			const size_t geomIdx = topo.library.size();
			topo.library.push_back(std::move(geom));
			topo.rows.push_back({nextId++, geomIdx});
			styles.push_back(st);
			frame.pivots.push_back({pivX, pivY});
		}

		if (combined && !combinedGeom.paths.empty()) {
			if (combinedAnyFill) combinedStyle.hasFill = true;
			if (combinedAnyOpen && combinedBaseStroke <= 1e-6f) {
				combinedBaseStroke = 0.015f;
				combinedStyle.strokeWidth = combinedBaseStroke;
			}
			topo.library.push_back(std::move(combinedGeom));
			topo.rows.push_back({1, 0});
			styles.push_back(combinedStyle);
			frame.pivots.push_back({0., 0.});
		}

		if (!topo.rows.empty())
			frame.scene = scv::Scene(std::move(topo), 0, std::move(styles));
		return frame;
	}

	bool ensureParsed(VectorSvg& m, uint64_t rev) {
		if (parsedRev == rev) return parsedOk;
		parsedRev = rev;
		parsedOk = false;
		parsedFrames.clear();
		m.shapeCount.store(0, std::memory_order_relaxed);
		const SvgDoc d = m.getDoc();
		if (d.svg.empty()) {
			m.setError("Empty SVG");
			parsedFrames.emplace_back();
			return parsedOk = true;
		}
		auto base = parseImage(d.svg);
		if (!base || !base->shapes) {
			m.setError("Invalid or empty SVG");
			return false;
		}
		Bounds original;
		original.include(*base);
		Bounds shared = original;
		std::vector<ImagePtr> targets;
		std::string error;
		for (const auto& frame : d.morphFrames) {
			auto img = parseImage(frame.svg);
			if (!img || !img->shapes || std::abs(img->width - base->width) > 1e-4 ||
				std::abs(img->height - base->height) > 1e-4) {
				error = "Invalid morph canvas";
				break;
			}
			shared.include(*img);
			targets.push_back(std::move(img));
		}
		if (error.empty()) {
			parsedFrames.push_back(parseFrame(base.get(), d, shared));
			for (const auto& target : targets) {
				auto next = parseFrame(target.get(), d, shared);
				if (!scv::compatibleSvgMorph(parsedFrames.back().scene, next.scene)) {
					error = "Morph path mismatch";
					break;
				}
				parsedFrames.push_back(std::move(next));
			}
		}
		if (!error.empty()) {
			parsedFrames.clear();
			parsedFrames.push_back(parseFrame(base.get(), d, original));
		}
		m.shapeCount.store(int(parsedFrames.front().scene.size()), std::memory_order_relaxed);
		m.setError(error);
		return parsedOk = true;
	}

	Frame evaluateVector(const RenderContext&, int, const scv::Scene*) override {
		auto& m = *static_cast<VectorSvg*>(module);
		const uint64_t rev = m.revision.load(std::memory_order_relaxed);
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
		scv::Scene scene = fraction > 0. ? scv::interpolateSvgMorph(from.scene, to.scene, fraction) : from.scene;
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

	static bool readSvgFile(VectorSvg* m, const std::filesystem::path& fsPath, SvgKeyframe& frame) {
		std::error_code ec;
		if (!std::filesystem::is_regular_file(fsPath, ec)) {
			m->setError("File not found");
			return false;
		}
		const auto sz = std::filesystem::file_size(fsPath, ec);
		if (ec || sz == 0 || sz > VectorSvg::kMaxSvgBytes) {
			m->setError(sz > VectorSvg::kMaxSvgBytes ? "SVG > 512 KiB" : "Empty file");
			return false;
		}
		std::ifstream f(fsPath, std::ios::binary);
		if (!f) {
			m->setError("Cannot open file");
			return false;
		}
		std::string raw(size_t(sz), '\0');
		f.read(&raw[0], std::streamsize(sz));
		if (!f) {
			m->setError("Read failed");
			return false;
		}
		bool san = false;
		frame = {fsPath.filename().u8string(), vecui::sanitizeUtf8(raw, san)};
		if (san) m->setError("UTF-8 sanitized");
		return true;
	}

	static bool loadSvgFile(VectorSvg* m, const std::string& path, bool reload = false) {
		if (!m || path.empty()) return false;
		SvgKeyframe frame;
		if (!readSvgFile(m, std::filesystem::u8path(path), frame)) return false;
		SvgDoc next = m->getDoc();
		next.name = frame.name;
		next.svg = std::move(frame.svg);
		if (!reload) next.morphFrames.clear();
		m->setRuntimePath(path);
		m->editDoc(next);
		return true;
	}

	static bool loadMorphTarget(VectorSvg* m, const std::string& path) {
		SvgKeyframe frame;
		if (!readSvgFile(m, std::filesystem::u8path(path), frame)) return false;
		SvgDoc next = m->getDoc();
		next.morphFrames = {std::move(frame)};
		m->editDoc(next);
		return true;
	}

	static bool loadMorphFolder(VectorSvg* m, const std::string& path) {
		std::vector<std::filesystem::path> paths;
		std::error_code ec;
		for (std::filesystem::directory_iterator it(std::filesystem::u8path(path), ec), end;
			!ec && it != end; it.increment(ec)) {
			if (it->is_regular_file(ec) && it->path().extension() == ".svg")
				paths.push_back(it->path());
			if (paths.size() > VectorSvg::kMaxFrames) break;
		}
		if (ec || paths.size() < 2 || paths.size() > VectorSvg::kMaxFrames) {
			m->setError("Need 2-32 SVG files");
			return false;
		}
		std::sort(paths.begin(), paths.end());
		std::vector<SvgKeyframe> frames;
		size_t total = 0;
		for (const auto& file : paths) {
			SvgKeyframe frame;
			if (!readSvgFile(m, file, frame)) return false;
			total += frame.svg.size();
			if (total > VectorSvg::kMaxMorphBytes) {
				m->setError("Morph > 4 MiB");
				return false;
			}
			frames.push_back(std::move(frame));
		}
		SvgDoc next = m->getDoc();
		next.name = std::move(frames.front().name);
		next.svg = std::move(frames.front().svg);
		frames.erase(frames.begin());
		next.morphFrames = std::move(frames);
		m->setRuntimePath(path);
		m->editDoc(next);
		return true;
	}

	static void showMorphMenu(VectorSvg* m) {
		if (!m) return;
		const int64_t id = m->id;
		auto* menu = createMenu();
		menu->addChild(createMenuLabel("SVG morph"));
		menu->addChild(createMenuItem("Load target SVG...", "", [id] {
			auto* filters = osdialog_filters_parse("SVG Vector:svg");
			char* p = osdialog_file(OSDIALOG_OPEN, nullptr, nullptr, filters);
			osdialog_filters_free(filters);
			if (!p) return;
			const std::string path(p);
			std::free(p);
			if (auto* t = sc::findModule<VectorSvg>(id)) loadMorphTarget(t, path);
		}));
		menu->addChild(createMenuItem("Load keyframe folder...", "", [id] {
			char* p = osdialog_file(OSDIALOG_OPEN_DIR, nullptr, nullptr, nullptr);
			if (!p) return;
			const std::string path(p);
			std::free(p);
			if (auto* t = sc::findModule<VectorSvg>(id)) loadMorphFolder(t, path);
		}));
		menu->addChild(createMenuItem("Clear morph", "", [id] {
			if (auto* t = sc::findModule<VectorSvg>(id)) {
				auto doc = t->getDoc();
				doc.morphFrames.clear();
				t->editDoc(doc);
			}
		}));
	}

	explicit VectorSvgPanel(VectorSvg* m) : Adapter(m, "SVG", 16) {
		// Row 1 (y = 46): Load SVG + Preset selector
		vecui::addButton(this, {{inset, 46.f}, {104.f, 22.f}},
			[] { return "Load SVG..."; },
			[m] {
				if (!m) return;
				auto* filters = osdialog_filters_parse("SVG Vector:svg");
				char* p = osdialog_file(OSDIALOG_OPEN, nullptr, nullptr, filters);
				osdialog_filters_free(filters);
				if (!p) return;
				std::string path(p);
				std::free(p);
				loadSvgFile(m, path);
			});
		vecui::addButton(this, {{120.f, 46.f}, {108.f, 22.f}},
			[m] { return m ? m->getName() : std::string("Signal Emblem"); },
			[m] {
				if (!m) return;
				auto* menu = createMenu();
				menu->addChild(createMenuLabel("Built-in presets"));
				const std::string cur = m->getName();
				for (const auto& p : svgPresets()) {
					menu->addChild(createMenuItem(p.name, CHECKMARK(cur == p.name), [id = m->id, p] {
						if (auto* t = sc::findModule<VectorSvg>(id)) {
							SvgDoc next = t->getDoc();
							next.name = p.name;
							next.svg = p.svg;
							next.morphFrames.clear();
							t->setRuntimePath("");
							t->editDoc(next);
						}
					}));
				}
			}, {}, true);

		// Row 2 (y = 73): Grouping + Keep Colors toggles
		vecui::addButton(this, {{inset, 73.f}, {104.f, 20.f}},
			[m] {
				const int g = m ? m->getGrouping() : 0;
				return g == 0 ? "Group: Per Shape" : "Group: Combined";
			},
			[m] {
				if (!m) return;
				SvgDoc next = m->getDoc();
				next.grouping = next.grouping == 0 ? 1 : 0;
				m->editDoc(next);
			});
		vecui::addButton(this, {{120.f, 73.f}, {108.f, 20.f}},
			[m] {
				const bool kc = !m || m->getKeepColors();
				return kc ? "Colors: SVG" : "Colors: White";
			},
			[m] {
				if (!m) return;
				SvgDoc next = m->getDoc();
				next.keepColors = !next.keepColors;
				m->editDoc(next);
			},
			[m] { return !m || m->getKeepColors(); });

		// Six CV controls, including morph position.
		const float bankW = box.size.x - 2.f * inset;
		addChild(new Section({{inset, 99.f}, {bankW, 198.f}}, Section::Controls, 6));
		const char* names[] = {"SCALE", "SHIFT X", "SHIFT Y", "ROTATE", "STROKE", "MORPH"};
		for (int i = 0; i < 6; ++i) {
			const float y = 115.5f + 33.f * i;
			addInput(createInputCentered<CvPort>({31.f, y}, m, m ? m->cvId(i) : i));
			sc::ui::addCvKnobPair(*this, {62.f, y}, m, m ? m->baseId(i) : i,
				m ? m->influenceId(i) : 5 + i,
				[m, i] { return m ? m->visual(i) : sc::ui::CvKnobVisualState{}; }, accent);
			addChild(new Caption({81.f, y - 5.f}, names[i], NVG_ALIGN_LEFT));
			auto* readout = new sc::ui::Caption({81.f, y}, {138.f, 13.f}, "");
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

		// Bottom status + Reload button on left, VEC output on right
		auto* status = new sc::ui::Caption({inset + 2.f, 304.f}, {168.f, 14.f}, "");
		status->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
		addChild(status);
		readouts.push_back([m, status] {
			if (!m) { status->text = "5 shapes"; return; }
			const std::string err = m->getError();
			if (!err.empty()) status->text = err;
			else {
				const size_t count = m->morphFrameCount();
				status->text = count ? string::f("%d shapes / %d keys", m->shapeCount.load(), int(count + 1))
					: string::f("%d shapes", m->shapeCount.load());
			}
		});
		vecui::addButton(this, {{inset, 324.f}, {72.f, 20.f}},
			[] { return "Reload"; },
			[m] {
				if (!m) return;
				const std::string p = m->getRuntimePath();
				if (p.empty()) return;
				std::error_code ec;
				if (std::filesystem::is_directory(std::filesystem::u8path(p), ec))
					loadMorphFolder(m, p);
				else loadSvgFile(m, p, true);
			});
		vecui::addButton(this, {{89.f, 324.f}, {90.f, 20.f}},
			[] { return "Morph..."; }, [m] { showMorphMenu(m); }, {}, true);
		ports(-1);
	}
};

} // namespace video
