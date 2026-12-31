#pragma once

namespace video {

inline std::unique_ptr<history::ModuleChange> beginToneEdit(ModuleWidget& panel, const char* name) {
	auto change = std::make_unique<history::ModuleChange>();
	change->name = name;
	change->moduleId = panel.module->id;
	change->oldModuleJ = panel.toJson();
	return change;
}

inline void finishToneEdit(ModuleWidget& panel, std::unique_ptr<history::ModuleChange> change) {
	if (!change)
		return;
	change->newModuleJ = panel.toJson();
	if (!json_equal(change->oldModuleJ, change->newModuleJ))
		APP->history->push(change.release());
}

template <size_t channels>
struct ToneEditor : widget::OpaqueWidget {
	static constexpr bool curve = channels == 1;
	ModuleWidget& panel;
	TonePoints<channels> fallback;
	std::function<TonePoints<channels>&()> resolve;
	std::function<RampInterpolation()> interpolation;
	unsigned* revision = nullptr;
	size_t selected = 0;
	Vec dragPosition;
	std::unique_ptr<history::ModuleChange> change;

	ToneEditor(ModuleWidget& panel, const TonePoints<channels>& defaults) : panel(panel), fallback(defaults) {}

	TonePoints<channels>& points() { return resolve ? resolve() : fallback; }
	RampInterpolation rampMode() const { return interpolation ? interpolation() : RampInterpolation::Linear; }
	Vec extent() const { return box.size.minus(Vec(18.f, 18.f)); }
	float toX(float x) const { return 9.f + extent().x * x; }
	float toY(float y) const { return 9.f + extent().y * (1.f - y); }
	float level(float x) const { return clamp((x - 9.f) / extent().x, 0.f, 1.f); }
	float output(float y) const { return clamp(1.f - (y - 9.f) / extent().y, 0.f, 1.f); }

	size_t hit(Vec pos) {
		const auto& map = points();
		float margin = 9.f;
		size_t nearest = map.size();
		for (size_t i = 0; i < map.size(); ++i) {
			float distance = std::abs(pos.x - toX(map[i].x));
			if constexpr (curve)
				distance = Vec(distance, pos.y - toY(map[i].value[0])).norm();
			if (distance < margin) {
				nearest = i;
				margin = distance;
			}
		}
		return nearest;
	}

	void onButton(const ButtonEvent& event) override {
		if (!revision || event.action != GLFW_PRESS) {
			OpaqueWidget::onButton(event);
			return;
		}
		auto& map = points();
		const size_t index = hit(event.pos);
		if (event.button == GLFW_MOUSE_BUTTON_RIGHT && index < map.size()) {
			const bool endpoint = index == 0 || index == map.size() - 1;
			if (map.size() > 2 && (!curve || !endpoint)) {
				auto edit = beginToneEdit(panel, curve ? "remove curve point" : "remove color stop");
				map.erase(map.begin() + index);
				selected = std::min(index, map.size() - 1);
				++*revision;
				finishToneEdit(panel, std::move(edit));
			}
			event.consume(nullptr);
			return;
		}
		if (event.button != GLFW_MOUSE_BUTTON_LEFT) {
			OpaqueWidget::onButton(event);
			return;
		}
		if (index >= map.size() && map.size() >= tonePointLimit) {
			event.consume(nullptr);
			return;
		}
		change = beginToneEdit(panel, curve ? "edit curve point" : "edit color stop");
		selected = index;
		if (index >= map.size()) {
			const float x = level(event.pos.x);
			const auto at = std::lower_bound(map.begin(), map.end(), x, [](const auto& point, float value) { return point.x < value; });
			selected = at - map.begin();
			const float low = selected ? map[selected - 1].x + tonePointSpacing : 0.f;
			const float high = selected < map.size() ? map[selected].x - tonePointSpacing : 1.f;
			if (low > high) {
				change.reset();
				if (selected == map.size())
					--selected;
				event.consume(nullptr);
				return;
			}
			TonePoint<channels> point{clamp(x, low, high), {}};
			if constexpr (curve)
				point.value[0] = output(event.pos.y);
			else
				point.value = rampValue(map, point.x, rampMode());
			map.insert(at, point);
			++*revision;
		}
		dragPosition.x = toX(map[selected].x);
		if constexpr (curve)
			dragPosition.y = toY(map[selected].value[0]);
		event.consume(this);
	}

	void onDragMove(const DragMoveEvent& event) override {
		if (!change)
			return;
		auto& map = points();
		if (selected >= map.size())
			return;
		dragPosition = dragPosition.plus(event.mouseDelta.div(getAbsoluteZoom()));
		dragPosition.x = clamp(dragPosition.x, toX(0.f), toX(1.f));
		dragPosition.y = clamp(dragPosition.y, toY(1.f), toY(0.f));
		auto& point = map[selected];
		const bool endpoint = selected == 0 || selected + 1 == map.size();
		if (!curve || !endpoint) {
			const float low = selected ? map[selected - 1].x + tonePointSpacing : 0.f;
			const float high = selected + 1 < map.size() ? map[selected + 1].x - tonePointSpacing : 1.f;
			if (low <= high)
				point.x = clamp(level(dragPosition.x), low, high);
		}
		if constexpr (curve)
			point.value[0] = output(dragPosition.y);
		++*revision;
	}

	void onDragEnd(const DragEndEvent&) override {
		finishToneEdit(panel, std::move(change));
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.f, 0.f, box.size.x, box.size.y, 5.f);
		nvgFillColor(vg, themed(0xe4e4e3, 0x141415));
		nvgFill(vg);
		if constexpr (curve)
			drawCurve(vg);
		else
			drawRamp(vg);
	}

	void drawCurve(NVGcontext* vg) {
		nvgBeginPath(vg);
		for (int line = 0; line <= 4; ++line) {
			const float unit = line / 4.f;
			nvgMoveTo(vg, toX(unit), toY(0.f));
			nvgLineTo(vg, toX(unit), toY(1.f));
			nvgMoveTo(vg, toX(0.f), toY(unit));
			nvgLineTo(vg, toX(1.f), toY(unit));
		}
		nvgStrokeColor(vg, themed(0xbcbcbc, 0x383839));
		nvgStrokeWidth(vg, .6f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgMoveTo(vg, toX(0.f), toY(0.f));
		nvgLineTo(vg, toX(1.f), toY(1.f));
		nvgStroke(vg);

		const auto& map = points();
		const auto ink = brandRed();
		nvgBeginPath(vg);
		nvgMoveTo(vg, toX(0.f), toY(curveValue(map, 0.f)));
		for (int step = 1; step <= 128; ++step) {
			const float x = step / 128.f;
			nvgLineTo(vg, toX(x), toY(curveValue(map, x)));
		}
		nvgStrokeColor(vg, ink);
		nvgStrokeWidth(vg, 1.7f);
		nvgStroke(vg);
		for (size_t i = 0; i < map.size(); ++i)
			marker(vg, Vec(toX(map[i].x), toY(map[i].value[0])), i == selected, ink);
	}

	void drawRamp(NVGcontext* vg) {
		const float height = extent().y - 14.f;
		constexpr int slices = 192;
		nvgSave(vg);
		nvgShapeAntiAlias(vg, 0);
		for (int i = 0; i < slices; ++i) {
			const float position = (i + .5f) / slices;
			const float x = toX(static_cast<float>(i) / slices);
			const float width = toX(static_cast<float>(i + 1) / slices) - x;
			for (int row = 0; row < 2; ++row) {
				nvgBeginPath(vg);
				nvgRect(vg, x, 9.f + row * height / 2.f, width, height / 2.f);
				nvgFillColor(vg, (i / 12 + row) % 2 ? rgb(0xb0b0b0) : rgb(0x646466));
				nvgFill(vg);
			}
			const auto color = rampValue(points(), position, rampMode());
			nvgBeginPath(vg);
			nvgRect(vg, x, 9.f, width, height);
			nvgFillColor(vg, nvgRGBAf(color[0], color[1], color[2], color[3]));
			nvgFill(vg);
		}
		nvgRestore(vg);
		const auto& map = points();
		for (size_t i = 0; i < map.size(); ++i) {
			const auto& color = map[i].value;
			marker(vg, Vec(toX(map[i].x), height + 18.f), i == selected, nvgRGBf(color[0], color[1], color[2]));
		}
	}

	void marker(NVGcontext* vg, Vec pos, bool active, NVGcolor fill) {
		nvgBeginPath(vg);
		nvgCircle(vg, pos.x, pos.y, active ? 5.f : 3.8f);
		nvgFillColor(vg, fill);
		nvgFill(vg);
		nvgStrokeColor(vg, active ? brandRed() : panelInk());
		nvgStrokeWidth(vg, active ? 2.f : 1.f);
		nvgStroke(vg);
	}
};

template <typename Evaluator, typename ModuleType>
struct TonePanel : VideoNode {
	std::unique_ptr<Evaluator> evaluator;
	bool samplesOnly(int port,const GraphSnapshot&) const override {
		return Evaluator::sampled(static_cast<ModuleType*>(module),port);
	}

	TonePanel(ModuleType* module, int hp, const char* name, int footerInputs = 1) : VideoNode(module, hp, name, nullptr, 1) {
		inputSection(footerInputs);
		videoIn(0);
		videoOut();
	}

	Frame renderNode(const RenderContext& context, int output) override {
		if (!evaluator)
			evaluator = std::make_unique<Evaluator>(*static_cast<ModuleType*>(module));
		return evaluator->render(context, output);
	}

	void onContextDestroy(const ContextDestroyEvent& event) override {
		evaluator.reset();
		VideoNode::onContextDestroy(event);
	}
};

struct CurvesPanel : TonePanel<CurvesEvaluator, Curves> {
	ToneEditor<1>* editor;

	explicit CurvesPanel(Curves* curves) : TonePanel(curves, 18, "Curves") {
		const float width = box.size.x - 2.f * inset;
		editor = new ToneEditor<1>(*this, identityCurve);
		editor->box = {Vec(inset, 83.f), Vec(width, 150.f)};
		if (curves) {
			editor->resolve = [curves]() -> TonePoints<1>& { return curves->curves[curves->channel()]; };
			editor->revision = &curves->revision;
		}
		selectionButton(*this, Vec(inset, 52.f), Vec(width * .65f, choiceHeight), [curves] {
			return Curves::labels[curves ? curves->channel() : 0];
		}, [curves] { if (curves) parameterMenu(curves, Curves::CHANNEL, Curves::labels); });
		selectionButton(*this, Vec(inset + width * .65f + 6.f, 52.f), Vec(width * .35f - 6.f, choiceHeight), [] {
			return "Reset curve";
		}, [this, curves] {
			if (!curves)
				return;
			auto change = beginToneEdit(*this, "reset curve");
			editor->points() = identityCurve;
			editor->selected = 0;
			++curves->revision;
			finishToneEdit(*this, std::move(change));
		})->menuIndicator = false;
		addChild(editor);
		controlBank(inset, width, 1, nullptr, 242.f);
		cvRow(curves, Curves::MIX, Curves::MIX_CV, curves ? &curves->cv[0] : nullptr, 0, "MIX", 1.f, 0.f, 242.f);
	}
};

struct RampColorSlider : ui::Slider {
	struct Component : Quantity {
		int64_t moduleId;
		size_t stop;
		size_t channel;

		Component(int64_t moduleId, size_t stop, size_t channel) : moduleId(moduleId), stop(stop), channel(channel) {}
		float getValue() override {
			auto* ramp = sc::findModule<ColorRamp>(moduleId);
			return ramp && stop < ramp->stops.size() ? ramp->stops[stop].value[channel] : getDefaultValue();
		}
		void setValue(float value) override {
			auto* ramp = sc::findModule<ColorRamp>(moduleId);
			if (!ramp || stop >= ramp->stops.size())
				return;
			ramp->stops[stop].value[channel] = clamp(value, 0.f, 1.f);
			++ramp->revision;
		}
		float getDefaultValue() override { return channel == 3 ? 1.f : 0.f; }
		std::string getDisplayValueString() override { return string::f("%.2f", getValue() * 100.f); }
		std::string getUnit() override { return "%"; }
		std::string getLabel() override { return Curves::labels[channel + 1]; }
	} component;
	int64_t moduleId;
	std::unique_ptr<history::ModuleChange> change;

	RampColorSlider(ModuleWidget& panel, ColorRamp& ramp, size_t stop, size_t channel)
		: component(ramp.id, stop, channel), moduleId(ramp.id) {
		(void)panel;
		box.size = Vec(188.f, 24.f);
		quantity = &component;
	}

	void onDragStart(const DragStartEvent& event) override {
		if (auto* panel = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(moduleId) : nullptr)
			change = beginToneEdit(*panel, "edit color stop");
		ui::Slider::onDragStart(event);
	}

	void onDragEnd(const DragEndEvent& event) override {
		ui::Slider::onDragEnd(event);
		if (auto* panel = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(moduleId) : nullptr)
			finishToneEdit(*panel, std::move(change));
		else
			change.reset();
	}
};

struct ColorRampPanel : TonePanel<ColorRampEvaluator, ColorRamp> {
	ToneEditor<4>* editor;
	std::vector<widget::Widget*> rampControls;
	std::vector<widget::Widget*> paletteControls;
	bool paletteVisible = false;

	explicit ColorRampPanel(ColorRamp* ramp) : TonePanel(ramp, 24, "Color Ramp", 4) {
		signalIn(ColorRamp::STOP_POSITION, 1, "POS CV");
		videoIn(ColorRamp::STOP_COLOR, 2, "COLOR");
		resetIn(ramp, ColorRamp::RESET, 3);
		const float width = 270.f - 2.f * inset;
		const float third = (width - 12.f) / 3.f;
		selectionButton(*this, Vec(inset, 52.f), Vec(third, choiceHeight), [ramp] {
			return ColorRamp::transfers[ramp && ramp->paletteMode() ? 1 : 0];
		}, [ramp] { if (ramp) parameterMenu(ramp, ColorRamp::TRANSFER, ColorRamp::transfers); });
		selectionButton(*this, Vec(inset + third + 6.f, 52.f), Vec(third, choiceHeight), [ramp] {
			return "Map: " + ColorRamp::sources[ramp ? ramp->source() : 0];
		}, [ramp] { if (ramp) parameterMenu(ramp, ColorRamp::SOURCE, ColorRamp::sources); });
		const auto rampStart = children.size();
		selectionButton(*this, Vec(inset + 2.f * (third + 6.f), 52.f), Vec(third, choiceHeight), [ramp] {
			return ColorRamp::interpolations[ramp ? static_cast<int>(ramp->interpolation()) : 0];
		}, [ramp] { if (ramp) parameterMenu(ramp, ColorRamp::INTERPOLATION, ColorRamp::interpolations); });
		editor = new ToneEditor<4>(*this, grayscaleRamp);
		editor->box = {Vec(inset, 86.f), Vec(width, 100.f)};
		if (ramp) {
			editor->resolve = [ramp]() -> TonePoints<4>& { return ramp->stops; };
			editor->interpolation = [ramp] { return ramp->interpolation(); };
			editor->revision = &ramp->revision;
		}
		addChild(editor);
		selectionButton(*this, Vec(inset, 193.f), Vec(third, choiceHeight), [this] {
			const size_t stop = std::min(editor->selected, editor->points().size() - 1);
			return string::f("Color %d", static_cast<int>(stop + 1));
		}, [this, ramp] { if (ramp) editStop(*ramp); });
		selectionButton(*this, Vec(inset + third + 6.f, 193.f), Vec(third, choiceHeight), [ramp] {
			return string::f("Mod %d", ramp ? ramp->modStop() + 1 : 1);
		}, [ramp] {
			if (!ramp)
				return;
			std::vector<std::string> labels;
			for (size_t i = 0; i < ramp->stops.size(); ++i)
				labels.push_back(string::f("Stop %d", static_cast<int>(i + 1)));
			parameterMenu(ramp, ColorRamp::MOD_STOP, labels);
		});
		selectionButton(*this, Vec(inset + 2.f * (third + 6.f), 193.f), Vec(third, choiceHeight), [] { return "Reset ramp"; },
			[this, ramp] {
				if (!ramp)
					return;
				auto change = beginToneEdit(*this, "reset color ramp");
				ramp->stops = grayscaleRamp;
				editor->selected = 0;
				++ramp->revision;
				finishToneEdit(*this, std::move(change));
			})->menuIndicator = false;
		rampControls.assign(std::next(children.begin(), rampStart), children.end());

		const auto paletteStart = children.size();
		controlBank(inset, width, 2, nullptr, 117.f);
		cvRow(ramp, ColorRamp::HUE, ColorRamp::HUE_CV, ramp ? &ramp->cv[ColorRamp::PALETTE_HUE_CV_INDEX] : nullptr,
			0, "HUE", 1.f, 0.f, 117.f);
		cvRow(ramp, ColorRamp::CONTRAST, ColorRamp::CONTRAST_CV,
			ramp ? &ramp->cv[ColorRamp::PALETTE_CONTRAST_CV_INDEX] : nullptr, 1, "CONTRAST", 1.f, 0.f, 117.f);
		paletteControls.assign(std::next(children.begin(), paletteStart), children.end());
		for (auto* control : paletteControls)
			control->hide();

		controlBank(inset, width, 2, nullptr, 223.f);
		cvRow(ramp, ColorRamp::OFFSET, ColorRamp::OFFSET_CV, ramp ? &ramp->cv[ColorRamp::OFFSET] : nullptr, 0,
			"OFFSET", 1.f, 0.f, 223.f);
		cvRow(ramp, ColorRamp::MIX, ColorRamp::MIX_CV, ramp ? &ramp->cv[ColorRamp::MIX] : nullptr, 1,
			"MIX", 1.f, 0.f, 223.f);
		auto* reverse = createWidget<BlendStripButton>(Vec(186.f, 228.f));
		reverse->box.size = Vec(64.f, 17.f);
		reverse->text = "REVERSE";
		reverse->glow = true;
		reverse->lit = [ramp] { return ramp && ramp->getParam(ColorRamp::REVERSE).getValue() >= .5f; };
		reverse->fire = [ramp] {
			if (ramp)
				setVideoParamWithHistory(*ramp, ColorRamp::REVERSE,
					ramp->getParam(ColorRamp::REVERSE).getValue() >= .5f ? 0.f : 1.f);
		};
		addChild(reverse);
		addChild(new Caption(Vec(308.f, 51.f), "STOP COLORS"));
		addChild(new Section({Vec(270.f, 58.f), Vec(76.f, 232.f)}, Section::InputArea));
		for (int i = 0; i < tonePointLimit; ++i) {
			const float x = 290.f + 36.f * (i % 2);
			const float y = 70.f + 28.f * (i / 2);
			addInput(createInputCentered<VideoPort>(Vec(x, y), ramp, ColorRamp::FIRST_STOP_COLOR + i));
			addChild(new Caption(Vec(x, y + 13.5f), std::to_string(i + 1)));
		}
	}

	void step() override {
		const bool paletteMode = module && static_cast<ColorRamp*>(module)->paletteMode();
		if (paletteMode != paletteVisible) {
			paletteVisible = paletteMode;
			for (auto* control : paletteControls)
				control->setVisible(paletteMode);
			for (auto* control : rampControls)
				control->setVisible(!paletteMode);
		}
		TonePanel::step();
	}

	void editStop(ColorRamp& ramp) {
		const size_t stop = std::min(editor->selected, ramp.stops.size() - 1);
		auto* menu = createMenu();
		menu->addChild(createMenuLabel(string::f("Stop %d · RGBA", static_cast<int>(stop + 1))));
		for (size_t channel = 0; channel < 4; ++channel)
			menu->addChild(new RampColorSlider(*this, ramp, stop, channel));
	}
};

} // namespace video
