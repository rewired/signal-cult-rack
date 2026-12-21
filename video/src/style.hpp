#pragma once

#include <sc/ui.hpp>
#include <atomic>
#include <cstring>
#include <memory>
#include "capture_clock.hpp"

namespace video {

inline Plugin* pluginInstance = nullptr;

inline NVGcolor rgb(unsigned hex) { return sc::rgbHex(static_cast<int>(hex)); }
inline NVGcolor themed(unsigned light, unsigned dark) { return rgb(settings::preferDarkPanels ? dark : light); }
inline NVGcolor panelInk() { return sc::surfacePalette().panelInk; }
inline NVGcolor outputInk() { return sc::surfacePalette().outputInk; }
inline NVGcolor brandRed(bool onGlass = false) {
	return sc::accentColor(sc::kSignalCultRed, onGlass || settings::preferDarkPanels);
}

struct StyledModule : sc::ModuleBase {
	// Signal changes on the engine side. Only the UI captures cable topology.
	inline static std::atomic<uint64_t> graphRevision{1};
	int64_t replayId = -1;
	int64_t graphId() const { return replayId >= 0 ? replayId : id; }
	void routingChanged() { ++*takeRevision; ++graphRevision; }
	// The Recorder checks these tokens on the engine thread before using any
	// captured port pointers. Rack removes modules between processing blocks.
	std::shared_ptr<std::atomic<uint64_t>> takeRevision = std::make_shared<std::atomic<uint64_t>>(0);
	void onRemove(const RemoveEvent& e) override { routingChanged(); sc::ModuleBase::onRemove(e); }
	void onPortChange(const PortChangeEvent& e) override {
		if(e.type==engine::Port::INPUT) routingChanged();
		sc::ModuleBase::onPortChange(e);
	}
	void onBypass(const BypassEvent& e) override { routingChanged(); sc::ModuleBase::onBypass(e); }
	void onUnBypass(const UnBypassEvent& e) override { routingChanged(); sc::ModuleBase::onUnBypass(e); }

	json_t* dataToJson() override { return json_object(); }
	void dataFromJson(json_t*) override {}
};

inline void drawText(NVGcontext* vg, Vec pos, const std::string& value, float size,
	int align = NVG_ALIGN_LEFT, NVGcolor color = panelInk(), const char* font = nullptr) {
	const auto face = font ? APP->window->loadFont(asset::system(std::string("res/fonts/") + font)) : APP->window->uiFont;
	nvgFontFaceId(vg, (face ? face : APP->window->uiFont)->handle);
	nvgFontSize(vg, size);
	nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, color);
	nvgText(vg, pos.x, pos.y, value.c_str(), nullptr);
}

} // namespace video

#include "cv_controls.hpp"

namespace video {

struct Caption : widget::TransparentWidget {
	std::string text;
	int align;
	bool reversed;
	const CvControl* lockControl = nullptr;

	Caption(Vec center, std::string label, int orientation = NVG_ALIGN_CENTER, bool output = false)
		: text(std::move(label)), align(orientation), reversed(output) {
		box.pos = center.minus(Vec(0, 7));
		box.size = Vec(1, 14);
	}

	void draw(const DrawArgs& args) override {
		const auto ink = lockControl && lockControl->locked.load(std::memory_order_relaxed)
			? brandRed() : (reversed ? outputInk() : panelInk());
		drawText(args.vg, Vec(0, 7), text, align == NVG_ALIGN_LEFT ? 10.5f : 8.f, align, ink);
	}
};

struct Section : widget::TransparentWidget {
	enum Kind { Controls, InputArea, OutputArea, Glass } kind;
	int rows;

	Section(math::Rect bounds, Kind type, int rowCount = 0) : kind(type), rows(rowCount) { box = bounds; }

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const NVGcolor fill[] = {themed(0xe1e1e0, 0x19191a), themed(0xe7e7e6, 0x1d1d1f),
			themed(0x242425, 0xf3f3f0), rgb(0x10100e)};
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0, 0, box.size.x, box.size.y, 5);
		nvgFillColor(vg, fill[kind]);
		nvgFill(vg);
		for (int row = 1; row < rows; ++row) {
			const float y = row * box.size.y / rows;
			nvgBeginPath(vg);
			nvgMoveTo(vg, 8, y);
			nvgLineTo(vg, box.size.x - 8, y);
			nvgStrokeColor(vg, themed(0xcccccc, 0x363638));
			nvgStrokeWidth(vg, .5f);
			nvgStroke(vg);
		}
	}
};

struct CvParamWidget : app::Knob {
	CvControl* modulation = nullptr;

	void showCvSettings() {
		if (auto* quantity = getParamQuantity())
			openCvSettings(*modulation, quantity->getLabel());
	}

	void onButton(const ButtonEvent& event) override {
		if (modulation && isCvSettingsClick(event)) {
			showCvSettings();
			event.consume(nullptr);
			return;
		}
		app::Knob::onButton(event);
	}

	void appendContextMenu(ui::Menu* menu) override {
		if (!modulation)
			return;
		menu->addChild(createMenuItem("CV modulation\u2026", cvSettingsShortcut, [this] { showCvSettings(); }));
		const float depth = modulation->depth.load(std::memory_order_relaxed);
		menu->addChild(createMenuLabel(string::f("CV depth %+.0f%%", depth * 100.f)));
		menu->addChild(createMenuItem("Reset CV depth", "", [this] { modulation->depth.store(1.f); }));
	}
};

struct CvKnob : CvParamWidget {
	float span = 1.f;
	bool depthDrag = false;
	bool cycleOnClick = false;
	float startValue = 0.f;
	float depthBefore = 1.f;
	float dragDistance = 0.f;

	struct DepthChange : history::ModuleAction {
		int paramId = -1;
		float before = 1.f;
		float after = 1.f;

		void apply(float value) {
			auto* panel = APP->scene->rack->getModule(moduleId);
			auto* knob = panel ? dynamic_cast<CvKnob*>(panel->getParam(paramId)) : nullptr;
			if (knob && knob->modulation)
				knob->modulation->depth.store(value, std::memory_order_relaxed);
		}
		void undo() override { apply(before); }
		void redo() override { apply(after); }
	};

	void pushDepthUndo(float before, float after) {
		if (!module || before == after || !APP || !APP->history)
			return;
		auto* action = new DepthChange;
		action->name = "adjust CV Influence";
		action->moduleId = module->id;
		action->paramId = paramId;
		action->before = before;
		action->after = after;
		APP->history->push(action);
	}

	CvKnob() { box.size = Vec(30, 30); }

	void onButton(const ButtonEvent& event) override {
		if (event.button == GLFW_MOUSE_BUTTON_LEFT && event.action == GLFW_PRESS)
			depthDrag = modulation && event.pos.minus(Vec(15, 15)).norm() > 10.f;
		CvParamWidget::onButton(event);
	}

	void onDoubleClick(const DoubleClickEvent& event) override {
		if (depthDrag && modulation) {
			const float before = modulation->depth.exchange(0.f, std::memory_order_relaxed);
			pushDepthUndo(before, 0.f);
			event.consume(this);
			return;
		}
		CvParamWidget::onDoubleClick(event);
	}

	void onDragStart(const DragStartEvent& event) override {
		if (depthDrag && modulation) {
			depthBefore = modulation->depth.load(std::memory_order_relaxed);
		}
		else {
			auto* quantity = getParamQuantity();
			startValue = quantity ? quantity->getValue() : 0.f;
			dragDistance = 0.f;
			app::Knob::onDragStart(event);
		}
	}

	void onDragEnd(const DragEndEvent& event) override {
		if (depthDrag && modulation) {
			pushDepthUndo(depthBefore, modulation->depth.load(std::memory_order_relaxed));
		}
		else {
			app::Knob::onDragEnd(event);
		}
		depthDrag = false;
	}

	void onDragMove(const DragMoveEvent& event) override {
		if (depthDrag && modulation) {
			const float fine = (APP->window->getMods() & GLFW_MOD_SHIFT) ? 0.1f : 1.f;
			const float depth = modulation->depth.load(std::memory_order_relaxed);
			modulation->depth.store(clamp(depth - (event.mouseDelta.y / 150.f) * fine, -1.f, 1.f),
				std::memory_order_relaxed);
		}
		else {
			dragDistance += event.mouseDelta.norm();
			app::Knob::onDragMove(event);
		}
	}

	void onAction(const ActionEvent&) override {
		auto* quantity = getParamQuantity();
		if (!cycleOnClick || !quantity || dragDistance >= 3.f || quantity->getValue() != startValue)
			return;
		const float next = startValue >= quantity->getMaxValue() ? quantity->getMinValue() : startValue + 1.f;
		quantity->setValue(next);
		auto* action = new history::ParamChange;
		action->moduleId = module->id;
		action->paramId = paramId;
		action->oldValue = startValue;
		action->newValue = next;
		APP->history->push(action);
	}

	void draw(const DrawArgs& args) override {
		auto* quantity = getParamQuantity();
		sc::ui::CvKnobVisualState st;
		st.baseNorm = quantity ? quantity->getScaledValue() : .5f;
		st.active = true;
		st.modulated = true;
		st.hasAccent = true;
		st.locked = modulation && modulation->locked.load(std::memory_order_relaxed);
		st.cvConnected = modulation && !st.locked && modulation->connected.load(std::memory_order_relaxed);
		const float depth = modulation ? modulation->depth.load(std::memory_order_relaxed) : 1.f;
		if (st.cvConnected && depth != 0.f) {
			const bool additive = modulation->additive.load(std::memory_order_relaxed);
			const float center = (additive ? st.baseNorm : .5f) + modulation->offset.load(std::memory_order_relaxed);
			const float reach = (additive ? span : .5f) * std::abs(depth);
			st.spanLow = clamp(center - reach, 0.f, 1.f);
			st.spanHigh = clamp(center + reach, 0.f, 1.f);
		}
		if (st.cvConnected && quantity) {
			st.liveNorm = clamp(rescale(modulation->current.load(std::memory_order_relaxed),
				quantity->getMinValue(), quantity->getMaxValue(), 0.f, 1.f), 0.f, 1.f);
		}
		sc::ui::drawCvKnob(args.vg, sc::ui::CvKnobGeometry{}, st, settings::preferDarkPanels, sc::kSignalCultRed);
	}
};

struct LockableCvKnob : CvKnob {
	static constexpr const char* lockShortcut = "Shift+Right-click";

	struct LockChange : history::ModuleAction {
		int paramId = -1;
		bool locked = false;

		void set(bool value) {
			auto* panel = APP->scene->rack->getModule(moduleId);
			auto* knob = panel ? dynamic_cast<LockableCvKnob*>(panel->getParam(paramId)) : nullptr;
			if (knob && knob->modulation)
				knob->modulation->locked.store(value, std::memory_order_relaxed);
		}

		void undo() override { set(!locked); }
		void redo() override { set(locked); }
	};

	bool isLocked() const {
		return modulation && modulation->locked.load(std::memory_order_relaxed);
	}

	void toggleLock() {
		const bool lock = !isLocked();
		modulation->locked.store(lock, std::memory_order_relaxed);
		auto* change = new LockChange;
		change->name = lock ? "lock parameter against presets and CV" : "unlock parameter";
		change->moduleId = module->id;
		change->paramId = paramId;
		change->locked = lock;
		APP->history->push(change);
	}

	void onButton(const ButtonEvent& event) override {
		if (modulation && event.button == GLFW_MOUSE_BUTTON_RIGHT && event.action == GLFW_PRESS
			&& (event.mods & RACK_MOD_MASK) == RACK_MOD_SHIFT) {
			toggleLock();
			event.consume(nullptr);
			return;
		}
		if (isLocked()) {
			if (event.button == GLFW_MOUSE_BUTTON_RIGHT && event.action == GLFW_PRESS) {
				auto* menu = createMenu();
				if (auto* quantity = getParamQuantity())
					menu->addChild(createMenuLabel(quantity->getLabel() + ": " + quantity->getDisplayValueString() + quantity->getUnit()));
				menu->addChild(createMenuLabel("LOCKED"));
				menu->addChild(createMenuItem("Unlock parameter", lockShortcut, [this] { toggleLock(); }));
			}
			event.consume(nullptr);
			return;
		}
		CvKnob::onButton(event);
	}

	void onDoubleClick(const DoubleClickEvent& event) override {
		if (isLocked())
			event.consume(nullptr);
		else
			CvKnob::onDoubleClick(event);
	}

	void onHoverScroll(const HoverScrollEvent& event) override {
		if (isLocked())
			event.consume(nullptr);
		else
			CvKnob::onHoverScroll(event);
	}

	void onDragMove(const DragMoveEvent& event) override {
		if (!isLocked())
			CvKnob::onDragMove(event);
	}

	void onAction(const ActionEvent& event) override {
		if (!isLocked())
			CvKnob::onAction(event);
	}

	void appendContextMenu(ui::Menu* menu) override {
		CvKnob::appendContextMenu(menu);
		if (modulation) {
			menu->addChild(createCheckMenuItem("Lock against presets and CV", lockShortcut,
				[this] { return isLocked(); },
				[this] { toggleLock(); }));
		}
	}

	void draw(const DrawArgs& args) override {
		CvKnob::draw(args);
		if (!isLocked())
			return;
		auto* vg = args.vg;
		const auto ink = brandRed();
		const auto icon = themed(0xf4f3ef, 0x141414);
		nvgBeginPath(vg);
		nvgCircle(vg, 15.f, 15.f, 12.5f);
		nvgStrokeColor(vg, ink);
		nvgStrokeWidth(vg, 3.2f);
		nvgStroke(vg);

		nvgSave(vg);
		nvgTranslate(vg, 23.5f, 6.5f);
		nvgBeginPath(vg);
		nvgCircle(vg, 0.f, 0.f, 6.2f);
		nvgFillColor(vg, ink);
		nvgFill(vg);
		nvgStrokeColor(vg, themed(0xe1e1e0, 0x19191a));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, -2.35f, -4.25f, 4.7f, 6.f, 2.15f);
		nvgStrokeColor(vg, icon);
		nvgStrokeWidth(vg, 1.3f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, -3.8f, -.85f, 7.6f, 5.f, .85f);
		nvgFillColor(vg, icon);
		nvgFill(vg);
		nvgRestore(vg);
	}
};

struct SignalPort : PJ301MPort {
	const bool videoSignal;

	explicit SignalPort(bool video) : videoSignal(video) {}

	static bool isVideo(const PortWidget* port) {
		const auto* typed = dynamic_cast<const SignalPort*>(port);
		return typed && typed->videoSignal;
	}

	bool acceptsDraggedCables() const {
		for (CableWidget* cable : APP->scene->rack->getIncompleteCables()) {
			PortWidget* fixed = type == engine::Port::INPUT ? cable->outputPort : cable->inputPort;
			if (fixed && isVideo(fixed) != videoSignal)
				return false;
		}
		return true;
	}

	void onDragEnter(const DragEnterEvent& event) override {
		if (acceptsDraggedCables())
			PJ301MPort::onDragEnter(event);
	}

	void onDragDrop(const DragDropEvent& event) override {
		if (acceptsDraggedCables())
			PJ301MPort::onDragDrop(event);
	}
};

struct CvPort : SignalPort {
	CvPort() : SignalPort(false) {}
};

struct VideoHoverPreview;

enum class VideoKind { Channel = 1, Mask, Distance, Image, Vector };

struct VideoNode;
struct VideoPort : SignalPort {
	VideoKind kind = VideoKind::Image;
	VideoHoverPreview* hoverPreview = nullptr;

	VideoPort() : SignalPort(true) {}
	~VideoPort() override;

	void onEnter(const EnterEvent& event) override;
	void onLeave(const LeaveEvent& event) override;
	void onDragStart(const DragStartEvent& event) override;
	void closeHoverPreview();

	void draw(const DrawArgs& args) override {
		PJ301MPort::draw(args);
		const Vec center = box.size.div(2);
		const float stroke = type == engine::Port::OUTPUT ? 3.5f : 2.25f;
		nvgBeginPath(args.vg);
		nvgCircle(args.vg, center.x, center.y, std::min(center.x, center.y) - stroke / 2.f);
		nvgStrokeWidth(args.vg, stroke);
		nvgStrokeColor(args.vg, kind == VideoKind::Vector
			? sc::accentColor(sc::ui::kAttributeInk, settings::preferDarkPanels) : brandRed());
		nvgStroke(args.vg);
	}
};

struct RoundAction : ui::Button {
	std::function<void()> fire;
	std::function<bool()> lit;

	RoundAction() { box.size = Vec(24, 24); }

	void onAction(const ActionEvent&) override {
		if (fire)
			fire();
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		nvgBeginPath(vg);
		nvgCircle(vg, 12, 12, 10.5f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 0, 1, 0, 23, themed(0xd5d5d4, 0x535354), themed(0xacacad, 0x262626)));
		nvgFill(vg);
		nvgStrokeColor(vg, themed(0x747474, 0x151515));
		nvgStrokeWidth(vg, .75f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, 12, 12, 3.2f);
		nvgFillColor(vg, lit && lit() ? brandRed() : themed(0x777777, 0x909090));
		nvgFill(vg);
	}
};

struct PanelMark {
	std::shared_ptr<window::Svg> light;
	std::shared_ptr<window::Svg> dark;

	void load(const std::string& name) {
		light = window::Svg::load(asset::plugin(pluginInstance, "res/brand/" + name + "-light.svg"));
		dark = window::Svg::load(asset::plugin(pluginInstance, "res/brand/" + name + "-dark.svg"));
	}

	float drawWidth(NVGcontext* vg, Vec anchor, float height, bool leftAligned = false) const {
		const auto& svg = settings::preferDarkPanels ? dark : light;
		if (!svg || svg->getSize().y <= 0.f)
			return 0.f;
		const Vec size = svg->getSize();
		const float scale = height / size.y;
		const float renderedW = size.x * scale;
		sc::ui::drawSignet(vg, *svg, Vec(anchor.x - (leftAligned ? 0.f : renderedW / 2.f), anchor.y), height);
		return renderedW;
	}

	bool draw(NVGcontext* vg, Vec anchor, float height, bool leftAligned = false) const {
		return drawWidth(vg, anchor, height, leftAligned) > 0.f;
	}
};

struct Panel : ModuleWidget {
	std::string title;
	PanelMark brandMark;
	PanelMark faviconMark;
	PanelMark headerMark;
	static constexpr float inset = 12.f;
	static constexpr float titleX = 16.f;
	static constexpr float titleY = 21.f;
	static constexpr float bodyTop = 60.f;
	static constexpr float groupTitleY = 51.f;
	static constexpr float rowPitch = 27.25f;
	static constexpr float portOffset = 31.f;
	static constexpr float portPitch = 32.f;
	static constexpr float ioTop = 286.f;
	static constexpr float ioHeight = 53.f;
	static constexpr float portY = 306.f;
	static constexpr float portKindY = 323.5f;
	static constexpr float portLabelY = 333.f;
	static constexpr float choiceHeight = 24.f;
	static constexpr float choicePitch = 36.f;
	static constexpr float lowerChoiceY = 254.f;
	static constexpr float footerChoiceY = 294.f;

	Panel(StyledModule* module, int hp, std::string name, const char* headerLogo = nullptr)
		: title(string::lowercase(name)) {
		setModule(module);
		if (module) {
			for (int i = 0; i < module->getNumParams(); ++i) {
				if (auto* quantity = module->getParamQuantity(i))
					quantity->name = string::uppercase(quantity->name);
			}
		}
		brandMark.load("signal-cult");
		faviconMark.load("signal-cult-favicon");
		if (headerLogo)
			headerMark.load(headerLogo);
		const std::string assetName = "res/Panel" + std::to_string(hp * 15);
		setPanel(createPanel(asset::plugin(pluginInstance, assetName + ".svg"),
			asset::plugin(pluginInstance, assetName + "-dark.svg")));
		sc::ui::addPanelScrews(*this, module);
	}

	void draw(const DrawArgs& args) override {
		ModuleWidget::draw(args);
		nvgSave(args.vg);
		const float center = box.size.x / 2;
		nvgTextLetterSpacing(args.vg, 1);
		constexpr float markHeight = 30.f;
		if (!headerMark.draw(args.vg, Vec(titleX, titleY), markHeight, true)) {
			auto* vg = args.vg;
			// Match the wordmark's 9 px ascenders and 6.4 px x-height.
			constexpr float titleSize = 12.2f;
			const auto font = APP->window->loadFont(sc::ui::brandTitleFontPath(pluginInstance));
			nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
			nvgFontSize(vg, titleSize);
			nvgTextLetterSpacing(vg, 0.f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			const float available = box.size.x - titleX - 16.f;
			const float width = nvgTextBounds(vg, 0.f, 0.f, title.c_str(), nullptr, nullptr);
			const float signetW = brandMark.drawWidth(vg, Vec(titleX, titleY), markHeight, true);
			const float offset = signetW > 0.f ? signetW + 7.f : 0.f;
			// Keep the same type size and baseline on narrow panels.
			const float tracking = (available - offset - width) / std::max(1.f, float(title.size()));
			nvgTextLetterSpacing(vg, std::min(.8f, tracking));
			nvgFillColor(vg, themed(0xc8102e, 0xf4f3ef));
			nvgText(vg, titleX + offset, titleY + 4.3f, title.c_str(), nullptr);
		}
		const bool narrow = box.size.x < 135.f;
        nvgTextLetterSpacing(args.vg, narrow ? .4f : 1.1f);
        const bool mark = faviconMark.draw(args.vg, Vec(center - (narrow ? 36.f : 46.f), 368), narrow ? 13.f : 16.f);
		drawText(args.vg, Vec(center + (mark ? 8.f : 0.f), 368), "SIGNAL CULT VIDEO", narrow ? 7 : 8, NVG_ALIGN_CENTER,
			themed(0x141414, 0xf4f3ef), "Nunito-Bold.ttf");
		nvgRestore(args.vg);
	}

	static constexpr float rowTop(int row) { return bodyTop + rowPitch * row; }
	static constexpr float rowY(int row) { return rowTop(row) + rowPitch / 2.f; }
	float columnPitch(int count, float left = 0.f) const { return (box.size.x - left - inset) / count; }

	void controlBank(float left, float width, int rows, const char* heading = nullptr, float top = bodyTop) {
		if (heading)
			addChild(new Caption(Vec(left + width / 2.f, top - (bodyTop - groupTitleY)), heading));
		if (rows > 0)
			addChild(new Section({Vec(left, top), Vec(width, rowPitch * rows)}, Section::Controls, rows));
	}

	void controls(int rows) {
		controlBank(inset, box.size.x - 2.f * inset, rows);
	}

	template <typename KnobType = CvKnob>
	KnobType* cvRow(StyledModule* module, int param, int input, CvControl* control, int row, const char* label,
		float span = 1.f, float left = 0.f, float top = bodyTop) {
		const float y = top + rowPitch * (row + .5f);
		addInput(createInputCentered<CvPort>(Vec(left + portOffset, y), module, input));
		auto* knob = createParamCentered<KnobType>(Vec(left + 62, y), module, param);
		knob->modulation = control;
		knob->span = span;
		addParam(knob);
		if (label) {
			auto* caption = new Caption(Vec(left + 80, y), string::uppercase(label), NVG_ALIGN_LEFT);
			caption->lockControl = control;
			addChild(caption);
		}
		return knob;
	}

	static constexpr float inputX(int slot) { return portOffset + portPitch * slot; }
	float outputX(int slot, int count) const { return box.size.x - inputX(count - 1 - slot); }
	static constexpr float portGroupWidth(int count) { return 2.f * (portOffset - inset) + portPitch * (count - 1); }

	void inputSection(int count) {
		addChild(new Section({Vec(inset, ioTop), Vec(portGroupWidth(count), ioHeight)}, Section::InputArea));
	}

	void outputSection(int count) {
		const float width = portGroupWidth(count);
		addChild(new Section({Vec(box.size.x - inset - width, ioTop), Vec(width, ioHeight)}, Section::OutputArea));
	}

	void portCaption(float x, const char* label, bool output, const char* kind = nullptr) {
		if (kind)
			addChild(new Caption(Vec(x, portKindY), kind, NVG_ALIGN_CENTER, output));
		const float y = kind ? portLabelY : (portKindY + portLabelY) / 2.f;
		addChild(new Caption(Vec(x, y), label, NVG_ALIGN_CENTER, output));
	}

	VideoPort* videoIn(int id, int slot = 0, const char* label = "IN") {
		const float x = inputX(slot);
		auto* input = createInputCentered<VideoPort>(Vec(x, portY), module, id);
		if (std::strcmp(label, "MASK") == 0)
			input->kind = VideoKind::Mask;
		addInput(input);
		portCaption(x, label, false);
		return input;
	}

	void videoOutput(int id, int slot, int count, const char* label, VideoKind kind = VideoKind::Image) {
		const float x = outputX(slot, count);
		auto* output = createOutputCentered<VideoPort>(Vec(x, portY), module, id);
		output->kind = kind;
		addOutput(output);
		portCaption(x, label, true);
	}

	void videoOut() {
		outputSection(1);
		videoOutput(0, 0, 1, "OUT");
	}

	template <size_t count>
	std::array<Caption*, count> videoInputColumn(const std::array<const char*, count>& labels) {
		std::array<Caption*, count> captions{};
		addChild(new Section({Vec(inset, bodyTop), Vec(box.size.x - 2.f * inset, rowPitch * count)}, Section::InputArea));
		for (size_t i = 0; i < count; ++i) {
			const float y = rowY(i);
			auto* input = createInputCentered<VideoPort>(Vec(portOffset, y), module, i);
			if (std::strcmp(labels[i], "MASK") == 0)
				input->kind = VideoKind::Mask;
			addInput(input);
			captions[i] = new Caption(Vec(portOffset + 20.f, y), labels[i], NVG_ALIGN_LEFT);
			addChild(captions[i]);
		}
		return captions;
	}

	template <size_t count>
	std::array<Caption*, count> videoOutputColumn(const std::array<const char*, count>& labels) {
		std::array<Caption*, count> captions{};
		const float first = portY - rowPitch * (count - 1);
		addChild(new Section({Vec(inset, first - rowPitch / 2.f), Vec(box.size.x - 2.f * inset, rowPitch * count)},
			Section::OutputArea));
		for (size_t i = 0; i < count; ++i) {
			const float y = first + rowPitch * i;
			auto* output = createOutputCentered<VideoPort>(Vec(outputX(0, 1), y), module, i);
			output->kind = VideoKind::Channel;
			addOutput(output);
			captions[i] = new Caption(Vec(inset + 11.f, y), labels[i], NVG_ALIGN_LEFT, true);
			addChild(captions[i]);
		}
		return captions;
	}

	void signalIn(int id, int slot, const char* label, const char* kind = nullptr) {
		const float x = inputX(slot);
		addInput(createInputCentered<CvPort>(Vec(x, portY), module, id));
		portCaption(x, label, false, kind);
	}

	void signalOut(int id, int slot, int count, const char* label) {
		const float x = outputX(slot, count);
		addOutput(createOutputCentered<CvPort>(Vec(x, portY), module, id));
		portCaption(x, label, true);
	}
};

} // namespace video
