#pragma once

#include <sc/ui.hpp>
#include <sc/port_lanes.hpp>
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

struct AnalogPortState;
using AnalogWire = sc::PortLane;
struct VideoPorts : sc::PortLanes {
	using sc::PortLanes::PortLanes;
	AnalogWire* makeLane(bool output) override;
	void savePortSettings(json_t* root);
	void loadPortSettings(json_t* root);
	int64_t replayId = -1;
	int64_t graphId() const { return replayId >= 0 ? replayId : owner.id; }
	virtual void portSettingsChanged() {}
};

struct CvControl;
struct StyledModule : sc::WithPortLanes<sc::ui::CvBankModule, VideoPorts> {
	void portSettingsChanged() override { routingChanged(); }
	virtual bool parameterLocked(int) const { return false; }
	// A video-to-DSP converter may record the sampled values as a polyphonic input.
	virtual engine::Input* sampledTakeInput(int) { return nullptr; }
	virtual void collectTakeControls(std::vector<CvControl*>&) {}
	// Signal changes on the engine side. Only the UI captures cable topology.
	inline static std::atomic<uint64_t> graphRevision{1};
	void routingChanged() { ++*takeRevision; ++graphRevision; }
	// The Recorder checks these tokens on the engine thread before using any
	// captured port pointers. Rack removes modules between processing blocks.
	std::shared_ptr<std::atomic<uint64_t>> takeRevision = std::make_shared<std::atomic<uint64_t>>(0);
	void onRemove(const RemoveEvent& e) override { routingChanged(); sc::ModuleBase::onRemove(e); }
	void onPortChange(const PortChangeEvent& e) override {
		if(e.type==engine::Port::INPUT) routingChanged();
		WithPortLanes::onPortChange(e);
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
	float availableWidth = 0.f;

	Caption(Vec center, std::string label, int orientation = NVG_ALIGN_CENTER, bool output = false)
		: text(std::move(label)), align(orientation), reversed(output) {
		box.pos = center.minus(Vec(0, 7));
		box.size = Vec(1, 14);
	}

	void draw(const DrawArgs& args) override {
		const auto ink = lockControl && lockControl->locked.load(std::memory_order_relaxed)
			? brandRed() : (reversed ? outputInk() : panelInk());
		float size = align == NVG_ALIGN_LEFT ? 10.5f : 8.f;
		if (availableWidth > 0.f && !text.empty()) {
			nvgFontFaceId(args.vg, APP->window->uiFont->handle);
			nvgFontSize(args.vg, size);
			const float width = nvgTextBounds(args.vg, 0, 0, text.c_str(), nullptr, nullptr);
			if (width > availableWidth) size *= availableWidth / width;
		}
		drawText(args.vg, Vec(0, 7), text, size, align, ink);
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

	struct DepthChange : history::ModuleAction {
		int paramId = -1;
		float before = 1.f;
		float after = 1.f;

		void apply(float value) {
			auto* panel = APP->scene->rack->getModule(moduleId);
			auto* knob = panel ? dynamic_cast<CvParamWidget*>(panel->getParam(paramId)) : nullptr;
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

	// Knobs that replace ParamWidget::draw show their owner here, such as MIDI-Map or Scenes.
	void drawMapping(NVGcontext* vg) {
		const auto* handle = module ? APP->engine->getParamHandle(module->id, paramId) : nullptr;
		if (!handle)
			return;
		nvgBeginPath(vg);
		nvgCircle(vg, box.size.x - 2.5f, box.size.y - 2.5f, 2.8f);
		nvgFillColor(vg, handle->color);
		nvgFill(vg);
		nvgStrokeColor(vg, themed(0xf4f4f3, 0x101010));
		nvgStrokeWidth(vg, .8f);
		nvgStroke(vg);
	}

	void clearInfluence() {
		if (modulation)
			pushDepthUndo(modulation->depth.exchange(0.f, std::memory_order_relaxed), 0.f);
	}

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
		menu->addChild(createMenuItem("Clear Influence", "", [this] { clearInfluence(); }));
	}
};

struct CvKnob : CvParamWidget {
	float span = 1.f;
	bool depthDrag = false;
	bool cycleOnClick = false;
	float startValue = 0.f;
	float depthBefore = 1.f;
	float dragDistance = 0.f;

	CvKnob() { box.size = Vec(30, 30); }

	void onButton(const ButtonEvent& event) override {
		if (event.button == GLFW_MOUSE_BUTTON_LEFT && event.action == GLFW_PRESS)
			depthDrag = modulation && event.pos.minus(Vec(15, 15)).norm() > 10.f;
		CvParamWidget::onButton(event);
	}

	void onDoubleClick(const DoubleClickEvent& event) override {
		if (depthDrag && modulation) {
			clearInfluence();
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
		drawMapping(args.vg);
	}
};

struct LockableCvKnob : sc::ui::LockableCvKnob<CvKnob> {
    std::atomic<bool>* presetLock() const override {
        return modulation ? &modulation->locked : nullptr;
    }
};

struct SignalPort : sc::ui::ConnectionPort<PJ301MPort> {
	const bool videoSignal;

	explicit SignalPort(bool video) : videoSignal(video) {}

	static bool isVideo(const PortWidget* port) {
		const auto* typed = dynamic_cast<const SignalPort*>(port);
		return typed && typed->videoSignal;
	}

	virtual bool acceptsAnalog() const { return false; }
	bool acceptsDraggedCables() const {
		for (CableWidget* cable : APP->scene->rack->getIncompleteCables()) {
			PortWidget* fixed = type == engine::Port::INPUT ? cable->outputPort : cable->inputPort;
			if (fixed && isVideo(fixed) != videoSignal) {
				auto* video = videoSignal ? this : dynamic_cast<const SignalPort*>(fixed);
				if (!video || !video->acceptsAnalog()) return false;
			}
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

inline NVGcolor videoSignalInk(VideoKind kind) {
	// The Signal Cult Inklen preset assigns video to Rack palette slots 5â€“9.
	// Read Rack's palette without changing its colors or Inklen's settings.
	size_t index = 4;
	unsigned fallback = 0xe548d0;
	switch (kind) {
		case VideoKind::Mask: index = 5; fallback = 0x343438; break;
		case VideoKind::Distance: index = 6; fallback = 0xff8126; break;
		case VideoKind::Channel: index = 7; fallback = 0xd1d1d5; break;
		case VideoKind::Vector: index = 8; fallback = 0x24d9dc; break;
		default: break;
	}
	return index < settings::cableColors.size() ? settings::cableColors[index] : rgb(fallback);
}

struct VideoNode;
struct VideoPort : SignalPort {
	VideoKind kind = VideoKind::Image;
	VideoHoverPreview* hoverPreview = nullptr;
	bool previewNeedsCable = false;

	std::shared_ptr<AnalogPortState> analog;
	bool acceptsAnalog() const override {
		return kind==VideoKind::Image || kind==VideoKind::Mask || kind==VideoKind::Channel;
	}
	void step() override;
	void appendContextMenu(ui::Menu*) override;
	void onContextDestroy(const ContextDestroyEvent&) override;
	VideoPort() : SignalPort(true) {}
	~VideoPort() override;

	void onEnter(const EnterEvent& event) override;
	void onLeave(const LeaveEvent& event) override;
	void onDragStart(const DragStartEvent& event) override;
	void closeHoverPreview();

	NVGcolor connectionLightColor(app::CableWidget* cable) const override {
		const auto* input = dynamic_cast<const VideoPort*>(cable->inputPort);
		const auto* output = dynamic_cast<const VideoPort*>(cable->outputPort);
		if (input && output)
			return videoSignalInk(input->kind == VideoKind::Image ? output->kind : input->kind);
		return videoSignalInk(kind);
	}

	void draw(const DrawArgs& args) override {
		PJ301MPort::draw(args);
		const Vec center = box.size.div(2);
		const float stroke = type == engine::Port::OUTPUT ? 3.5f : 2.25f;
		const NVGcolor ink = videoSignalInk(kind);
		const float luminance = .2126f * ink.r + .7152f * ink.g + .0722f * ink.b;
		// Keep charcoal and light gray identifiable against both panel themes.
		constexpr float outline = .8f;
		nvgBeginPath(args.vg);
		nvgCircle(args.vg, center.x, center.y, std::min(center.x, center.y) - (stroke + outline) / 2.f);
		nvgStrokeWidth(args.vg, stroke + outline);
		nvgStrokeColor(args.vg, luminance < .25f ? rgb(0xeeeeee) : rgb(0x101012));
		nvgStroke(args.vg);
		nvgStrokeWidth(args.vg, stroke);
		nvgStrokeColor(args.vg, ink);
		nvgStroke(args.vg);
	}
};

struct RoundAction : ui::Button {
	std::function<void()> fire;
	std::function<bool()> lit;
	// Lets Scenes find the button of a parameter. A choice button also names its value.
	int paramId = -1;
	float paramValue = -1.f;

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

struct Panel : sc::ui::CvBankPanel {
	PanelMark faviconMark;
	PanelMark headerMark;
	static constexpr float inset = sc::ui::kPanelInset;
	static constexpr float titleX = 16.f;
	static constexpr float titleY = 21.f;
	static constexpr float bodyTop = 60.f;
	static constexpr float groupTitleY = 51.f;
	static constexpr float rowPitch = 27.25f;
	static constexpr float portOffset = sc::ui::kCvInputX;
	static constexpr float portPitch = 32.f;
	static constexpr float ioTop = 286.f;
	static constexpr float ioHeight = 53.f;
	static constexpr float portY = sc::ui::kPrimaryIoY;
	static constexpr float portKindY = 323.5f;
	static constexpr float portLabelY = 333.f;
	static constexpr float choiceHeight = 24.f;
	static constexpr float choicePitch = 36.f;
	static constexpr float lowerChoiceY = 254.f;
	static constexpr float footerChoiceY = 294.f;

	Panel(StyledModule* module, int hp, std::string name, const char* headerLogo = nullptr) {
		setModule(module);
		if (module) {
			for (int i = 0; i < module->getNumParams(); ++i) {
				if (auto* quantity = module->getParamQuantity(i))
					quantity->name = string::uppercase(quantity->name);
			}
		}
		faviconMark.load("signal-cult-favicon");
		if (headerLogo)
			headerMark.load(headerLogo);
		const std::string assetName = "res/Panel" + std::to_string(hp * 15);
		setPanel(createPanel(asset::plugin(pluginInstance, assetName + ".svg"),
			asset::plugin(pluginInstance, assetName + "-dark.svg")));
		if (!headerMark.light || !headerMark.dark)
			sc::ui::addPanelBrand(*this, pluginInstance, string::lowercase(name).c_str(), titleX, box.size.x - 16.f, false);
		sc::ui::addPanelScrews(*this, module);
	}

	void draw(const DrawArgs& args) override {
		ModuleWidget::draw(args);
		nvgSave(args.vg);
		const float center = box.size.x / 2;
		nvgTextLetterSpacing(args.vg, 1);
		if (headerMark.light && headerMark.dark)
			headerMark.draw(args.vg, Vec(titleX, titleY), 30.f, true);
		const bool narrow = box.size.x < 135.f;
        nvgTextLetterSpacing(args.vg, narrow ? .4f : 1.1f);
        const bool mark = faviconMark.draw(args.vg, Vec(center - (narrow ? 36.f : 46.f), 368), narrow ? 13.f : 16.f);
		drawText(args.vg, Vec(center + (mark ? 8.f : 0.f), 368), productFooter, narrow ? 7 : 8, NVG_ALIGN_CENTER,
			themed(0x141414, 0xf4f3ef), "Nunito-Bold.ttf");
		nvgRestore(args.vg);
	}

	const char* productFooter = "SIGNAL CULT VIDEO";
	static constexpr float rowTop(int row) { return bodyTop + rowPitch * row; }
	static constexpr float rowY(int row) { return rowTop(row) + rowPitch / 2.f; }
	float columnPitch(int count, float left = 0.f) const { return (box.size.x - left - inset) / count; }

	// The horizontal span comes from the control card, independently of row pitch.
	std::map<int, float> cvColumnWidths;
	void controlBank(float left, float width, int rows, const char* heading = nullptr, float top = bodyTop) {
		cvColumnWidths[std::lround(left - inset)] = width;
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
		float span = 1.f, float left = 0.f, float top = bodyTop, float width = 0.f) {
		const float y = top + rowPitch * (row + .5f);
		auto* jack = createInputCentered<CvPort>(Vec(left + portOffset, y), module, input);
		addInput(jack);
		if (!width) {
			auto column = cvColumnWidths.find(std::lround(left));
			width = column == cvColumnWidths.end() ? 156.f : std::min(156.f, column->second);
		}
		const float knobX = left + inset + width - 18.f;
		auto* knob = createParamCentered<KnobType>(Vec(knobX, y), module, param);
		registerCvRow(jack, knobX, {knob});
		knob->modulation = control;
		knob->span = span;
		addParam(knob);
		if (label) {
			auto* caption = new Caption(Vec(left + sc::ui::kCvCaptionX, y), string::uppercase(label), NVG_ALIGN_LEFT);
			caption->availableWidth = knobX - caption->box.pos.x - 17.f;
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
	std::array<Caption*, count> videoInputColumn(const std::array<const char*, count>& labels,
		VideoKind kind = VideoKind::Image) {
		std::array<Caption*, count> captions{};
		addChild(new Section({Vec(inset, bodyTop), Vec(box.size.x - 2.f * inset, rowPitch * count)}, Section::InputArea));
		for (size_t i = 0; i < count; ++i) {
			const float y = rowY(i);
			auto* input = createInputCentered<VideoPort>(Vec(portOffset, y), module, i);
			input->kind = std::strcmp(labels[i], "MASK") == 0 ? VideoKind::Mask : kind;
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
