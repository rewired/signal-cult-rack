#pragma once

namespace video {

inline const std::vector<std::string> blendModes{
	"Normal", "Add", "Multiply", "Screen", "Overlay", "Soft Light", "Darken", "Lighten", "Difference", "Exclusion", "Hard Light"
};
inline constexpr std::array blendModeLabels{
	"Normal", "Add", "Mult", "Screen", "Overlay", "Soft L.", "Darken", "Lighten", "Diff", "Excl", "Hard L."
};

struct VideoFader : CvParamWidget {
	static constexpr float endInset = 7.f;
	static constexpr float railOffset = 12.5f;
	bool depthDrag = false;

	VideoFader() {
		box.size.x = 36.f;
		forceLinear = true;
	}

	float travel() const { return box.size.y - 2.f * endInset; }

	void onHover(const HoverEvent& event) override {
		app::ParamWidget::onHover(event);
	}

	void onButton(const ButtonEvent& event) override {
		if (event.button == GLFW_MOUSE_BUTTON_LEFT && event.action == GLFW_PRESS)
			depthDrag = modulation && event.pos.x >= box.size.x / 2.f + 9.5f;
		if (modulation && isCvSettingsClick(event))
			CvParamWidget::onButton(event);
		else
			app::ParamWidget::onButton(event);
	}

	float dragStartDepth = 0.f;

	void onDragStart(const DragStartEvent& event) override {
		if (depthDrag && modulation)
			dragStartDepth = modulation->depth.load(std::memory_order_relaxed);
		else
			CvParamWidget::onDragStart(event);
	}

	void onDragEnd(const DragEndEvent& event) override {
		if (depthDrag && modulation)
			pushDepthUndo(dragStartDepth, modulation->depth.load(std::memory_order_relaxed));
		else
			CvParamWidget::onDragEnd(event);
		depthDrag = false;
	}

	void onDragMove(const DragMoveEvent& event) override {
		if (event.button == GLFW_MOUSE_BUTTON_LEFT) {
			const float distance = event.mouseDelta.y / (getAbsoluteZoom() * travel());
			if (depthDrag) {
				const float depth = modulation->depth.load(std::memory_order_relaxed);
				modulation->depth.store(clamp(depth - 2.f * distance, -1.f, 1.f), std::memory_order_relaxed);
			}
			else if (auto* quantity = getParamQuantity()) {
				const int mods = APP->window->getMods() & RACK_MOD_MASK;
				float delta = distance;
				if (mods & RACK_MOD_CTRL)
					delta *= mods & RACK_MOD_SHIFT ? .01f : .1f;
				else if (mods == RACK_MOD_SHIFT)
					delta *= 4.f;
				quantity->setScaledValue(quantity->getScaledValue() - delta);
			}
		}
		app::ParamWidget::onDragMove(event);
	}

	void appendContextMenu(ui::Menu* menu) override {
		CvParamWidget::appendContextMenu(menu);
		if (modulation && module) {
			const int64_t mid = module->id;
			const int pid = paramId;
			menu->addChild(createMenuItem("Invert CV", "", [mid, pid] {
				auto* panel = APP && APP->scene && APP->scene->rack ? APP->scene->rack->getModule(mid) : nullptr;
				auto* knob = panel ? dynamic_cast<VideoFader*>(panel->getParam(pid)) : nullptr;
				if (knob && knob->modulation) {
					const float before = knob->modulation->depth.load(std::memory_order_relaxed);
					knob->modulation->depth.store(-before, std::memory_order_relaxed);
					knob->pushDepthUndo(before, -before);
				}
			}));
		}
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		auto* quantity = getParamQuantity();
		const float base = quantity ? quantity->getValue() : 1.f;
		const bool patched = modulation && modulation->connected.load();
		const bool additive = modulation && modulation->additive.load(std::memory_order_relaxed);
		const bool cvOwnsValue = patched && !additive;
		const float effective = modulation ? modulation->value(base) : base;
		const auto ink = brandRed();
		const auto position = [this](float opacity) { return box.size.y - endInset - travel() * opacity; };
		const float center = box.size.x / 2.f;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, center - 2.5f, 5.f, 5.f, box.size.y - 10.f, 2.5f);
		nvgFillColor(vg, themed(0xa6a6a6, 0x101010));
		nvgFill(vg);
		for (int tick = 0; tick <= 4; ++tick) {
			const float y = position(tick / 4.f);
			nvgBeginPath(vg);
			nvgMoveTo(vg, center - 12.5f, y);
			nvgLineTo(vg, center - (tick % 2 == 0 ? 6.5f : 8.5f), y);
			nvgStrokeColor(vg, themed(0x8c8c8c, 0x686868));
			nvgStrokeWidth(vg, .8f);
			nvgStroke(vg);
		}
		nvgBeginPath(vg);
		nvgRoundedRect(vg, center - 8.5f, position(base) - 5.f, 17.f, 10.f, 2.f);
		nvgFillColor(vg, cvOwnsValue ? themed(0x858585, 0x686869) : themed(0x353535, 0xd5d5d4));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgMoveTo(vg, center - 5.5f, position(base));
		nvgLineTo(vg, center + 5.5f, position(base));
		nvgStrokeColor(vg, cvOwnsValue ? themed(0xe4e4e3, 0x39393b) : themed(0xededed, 0x484848));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		if (modulation)
			drawRange(vg, center + railOffset, base, effective, patched, additive);
		drawText(vg, Vec(center, box.size.y + 8.f), string::f("%.0f%%", effective * 100.f), 10.f, NVG_ALIGN_CENTER,
			patched ? ink : panelInk(), "ShareTechMono-Regular.ttf");
		drawMapping(vg);
	}

	void drawRange(NVGcontext* vg, float x, float base, float effective, bool patched, bool additive) {
		const auto position = [this](float value) { return box.size.y - endInset - travel() * value; };
		const auto segment = [vg, x, &position](float from, float to, float width, NVGcolor color) {
			nvgBeginPath(vg);
			nvgMoveTo(vg, x, position(from));
			nvgLineTo(vg, x, position(to));
			nvgStrokeWidth(vg, width);
			nvgStrokeColor(vg, color);
			nvgStroke(vg);
		};
		const auto accent = brandRed();
		const auto track = themed(0xa6a6a6, 0x39393b);
		segment(0.f, 1.f, patched ? 4.f : 1.4f, patched ? nvgLerpRGBA(track, accent, .45f) : track);
		const float depth = modulation->depth.load(std::memory_order_relaxed);
		const float bias = modulation->offset.load(std::memory_order_relaxed);
		if (patched || depthDrag || depth != 1.f || bias != 0.f) {
			const float center = (additive ? base : .5f) + bias;
			const float reach = std::abs(depth) * (additive ? 1.f : .5f);
			auto ink = accent;
			ink.a = patched || depthDrag ? 1.f : .55f;
			segment(clamp(center - reach, 0.f, 1.f), clamp(center + reach, 0.f, 1.f), 2.6f, ink);
		}
		if (patched) {
			nvgBeginPath(vg);
			nvgCircle(vg, x, position(effective), 2.4f);
			nvgFillColor(vg, nvgLerpRGBA(accent, rgb(0xffffff), .72f));
			nvgFill(vg);
		}
	}
};

struct BlendStripButton : RoundAction {
	sc::ui::PanelIcon arrow{pluginInstance, "expand_more"};
	sc::ui::TooltipOwner tip;
	void onEnter(const EnterEvent& e) override {
		RoundAction::onEnter(e);
		if (label && settings::tooltips) tip.open(label());
	}
	void onLeave(const LeaveEvent& e) override {
		tip.close();
		RoundAction::onLeave(e);
	}
	std::function<std::string()> label;
	bool solo = false;
	bool glow = false;

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const bool active = lit && lit();
		if (label) {
			sc::ui::drawPanelControl(vg, box.size, label(), {}, arrow, sc::panelAccent(sc::kSignalCultRed),
			                         true, APP->event->getHoveredWidget() == this, APP->event->getDraggedWidget() == this);
			return;
		}
		const auto accent = solo ? rgb(0xf4cb53) : brandRed();
		if (active && glow) {
			auto inner = accent;
			inner.a = settings::preferDarkPanels ? .6f : .38f;
			auto outer = inner;
			outer.a = 0.f;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, -6.f, -6.f, box.size.x + 12.f, box.size.y + 12.f, 7.f);
			nvgFillPaint(vg, nvgBoxGradient(vg, .5f, .5f, box.size.x - 1.f, box.size.y - 1.f, 3.f, 9.f, inner, outer));
			nvgFill(vg);
		}
		nvgBeginPath(vg);
		nvgRoundedRect(vg, .5f, .5f, box.size.x - 1.f, box.size.y - 1.f, 3.f);
		nvgFillColor(vg, active ? accent : themed(0xdcdcdc, 0x29292b));
		nvgFill(vg);
		nvgStrokeColor(vg, themed(0xa6a6a6, 0x48484b));
		nvgStrokeWidth(vg, .75f);
		nvgStroke(vg);
		const auto ink = active ? (solo ? rgb(0x19191a) : rgb(0xffffff)) : panelInk();
		const Vec center = box.size.div(2.f);
		drawText(vg, center, text, 8.5f, NVG_ALIGN_CENTER, ink, "Nunito-Bold.ttf");
	}
};

} // namespace video
