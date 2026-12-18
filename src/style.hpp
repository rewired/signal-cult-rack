#pragma once

#include <atomic>
#include <cstring>
#include <memory>
#include "capture_clock.hpp"

namespace video {

inline Plugin* pluginInstance = nullptr;

inline NVGcolor rgb(unsigned hex) { return nvgRGB(hex >> 16, hex >> 8, hex); }
inline NVGcolor themed(unsigned light, unsigned dark) { return rgb(settings::preferDarkPanels ? dark : light); }
inline NVGcolor panelInk() { return themed(0x252525, 0xEFEFED); }
inline NVGcolor outputInk() { return themed(0xEFEFED, 0x252525); }
inline NVGcolor brandRed(bool onGlass = false) { return onGlass ? rgb(0xe5334b) : themed(0xc8102e, 0xe5334b); }

struct StyledModule : Module {
	// The Recorder checks these tokens on the engine thread before using any
	// captured port pointers. Rack removes modules between processing blocks.
	std::shared_ptr<std::atomic<uint64_t>> takeRevision = std::make_shared<std::atomic<uint64_t>>(0);
	void onRemove(const RemoveEvent& e) override { ++*takeRevision; Module::onRemove(e); }
	void onPortChange(const PortChangeEvent& e) override {
		if(e.type==engine::Port::INPUT) ++*takeRevision;
		Module::onPortChange(e);
	}
	void onBypass(const BypassEvent& e) override { ++*takeRevision; Module::onBypass(e); }
	void onUnBypass(const UnBypassEvent& e) override { ++*takeRevision; Module::onUnBypass(e); }
	std::array<float, 4> screwAngles{};

	StyledModule() {
		for (auto& angle : screwAngles)
			angle = random::uniform() * 1.57079633f;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_t* angles = json_array();
		for (float angle : screwAngles)
			json_array_append_new(angles, json_real(angle));
		json_object_set_new(root, "screwAngles", angles);
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* angles = json_object_get(root, "screwAngles");
		for (size_t i = 0; i < screwAngles.size(); ++i) {
			json_t* angle = json_array_get(angles, i);
			if (json_is_number(angle))
				screwAngles[i] = json_number_value(angle);
		}
	}
};

struct EffectReset {
	dsp::SchmittTrigger trigger;
	std::atomic<unsigned> revision{0};

	void process(Input& input) {
		if (trigger.process(input.getVoltage(), .1f, 1.f))
			revision.fetch_add(1, std::memory_order_relaxed);
	}
};

template <typename Base>
struct ResettableEffect : Base {
	EffectReset effectReset;

	void onReset(const Module::ResetEvent& event) override {
		Base::onReset(event);
		effectReset.revision.fetch_add(1, std::memory_order_relaxed);
	}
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

struct FieldRoute {
	bool supported = false;
	float depth = 0.f, offset = 0.f, low = 0.f, high = 1.f;
	bool bipolar = true, invert = false;
	int channel = 0, source = 0, operation = 0;
};

struct FieldSlider : ui::Slider {
	struct Value : Quantity {
		float* v;
		float lo, initial;
		std::string name;
		float getMinValue() override { return lo; }
		float getValue() override { return *v; }
		void setValue(float f) override { *v = clamp(f, lo, 1.f); }
		float getDefaultValue() override { return initial; }
		std::string getLabel() override { return name; }
		std::string getDisplayValueString() override { return string::f("%.1f%%", *v * 100); }
	} field;
	FieldSlider(float& value, const char* label, float min=0, float initial=0) {
		field.v=&value; field.name=label; field.lo=min; field.initial=initial;
		quantity=&field; box.size=Vec(190,24);
	}
};

inline void fieldMenu(ui::Menu* menu, FieldRoute& r) {
	static const char* sources[]={"FIELD A","FIELD B","FIELD C","FIELD D"};
	static const char* operations[]={"Add","Multiply","Replace"};
	menu->addChild(createSubmenuItem("Source",sources[r.source],[&r](ui::Menu* sub){
		for(int i=0;i<4;i++)sub->addChild(createCheckMenuItem(sources[i],"",[&r,i]{return r.source==i;},[&r,i]{r.source=i;}));
	}));
	menu->addChild(createSubmenuItem("Operation",operations[r.operation],[&r](ui::Menu* sub){
		for(int i=0;i<3;i++)sub->addChild(createCheckMenuItem(operations[i],"",[&r,i]{return r.operation==i;},[&r,i]{r.operation=i;}));
	}));
	static const char* channels[]={"Luminance","Red","Green","Blue","Alpha"};
	menu->addChild(createSubmenuItem("Channel", channels[r.channel], [&r](ui::Menu* sub){
		for(int i=0;i<5;i++)
			sub->addChild(createCheckMenuItem(channels[i],"",[&r,i]{return r.channel==i;},[&r,i]{r.channel=i;}));
	}));
	menu->addChild(new FieldSlider(r.depth,"DEPTH"));
	menu->addChild(new FieldSlider(r.offset,"OFFSET",-1));
	menu->addChild(new FieldSlider(r.low,"MIN"));
	menu->addChild(new FieldSlider(r.high,"MAX",0,1));
	menu->addChild(createCheckMenuItem("Bipolar","",[&r]{return r.bipolar;},[&r]{r.bipolar=!r.bipolar;}));
	menu->addChild(createCheckMenuItem("Invert","",[&r]{return r.invert;},[&r]{r.invert=!r.invert;}));
	menu->addChild(createMenuItem("Clear field modulation","",[&r]{r=FieldRoute{};r.supported=true;}));
}

struct CvControl {
	FieldRoute field;
	std::atomic<float> depth{1.f};
	std::atomic<float> offset{0.f};
	TimedValue<float> current{0.f};
	std::atomic<bool> connected{false};
	std::atomic<bool> locked{false};
	std::atomic<bool> additive{false};
	std::atomic<bool> bipolar{false};

	float update(float base, Input& input, float scale, float low, float high, bool cyclic = false, bool stepped = false) {
		const bool patched = input.isConnected();
		float value = base;
		if (patched && !locked.load(std::memory_order_relaxed)) {
			const float voltage = input.getVoltage();
			const float amount = depth.load(std::memory_order_relaxed);
			const float bias = offset.load(std::memory_order_relaxed);
			if (additive.load(std::memory_order_relaxed)) {
				value += voltage * scale * amount + bias * (high - low);
				if (cyclic)
					value = low + (high - low) * ((value - low) / (high - low) - std::floor((value - low) / (high - low)));
				else
					value = clamp(value, low, high);
			}
			else {
				const float voltageShift = bipolar.load(std::memory_order_relaxed) ? 5.f : 0.f;
				const float phase = clamp((voltage + voltageShift) * .1f, 0.f, 1.f);
				const float normalized = clamp(.5f + (phase - .5f) * amount + bias, 0.f, 1.f);
				value = low + normalized * (high - low);
			}
		}
		if (stepped)
			value = std::round(value);
		current.store(value, std::memory_order_relaxed);
		connected.store(patched, std::memory_order_relaxed);
		return value;
	}

	float value(float base) const {
		return !locked.load(std::memory_order_relaxed) && connected.load(std::memory_order_relaxed)
			? current.load(std::memory_order_relaxed) : base;
	}
};

struct CvDepthSlider : ui::Slider {
	struct Depth : Quantity {
		CvControl& control;
		bool inverted;

		explicit Depth(CvControl& cv) : control(cv), inverted(cv.depth.load() < 0.f) {}
		float getValue() override { return std::abs(control.depth.load()); }
		void setValue(float value) override { control.depth.store((inverted ? -1.f : 1.f) * clamp(value, 0.f, 1.f)); }
		float getDefaultValue() override { return 1.f; }
		std::string getLabel() override { return "DEPTH"; }
		std::string getDisplayValueString() override { return string::f("%.0f", getValue() * 100.f); }
		std::string getUnit() override { return "%"; }

		void setDirection(bool reverse) {
			inverted = reverse;
			setValue(getValue());
		}
	} depth;

	explicit CvDepthSlider(CvControl& cv) : depth(cv) {
		quantity = &depth;
		box.size = Vec(188.f, 24.f);
	}
};

struct CvDirectionItem : ui::MenuItem {
	CvDepthSlider::Depth* depth = nullptr;
	bool inverted = false;

	void step() override {
		rightText = depth->inverted == inverted ? "✓" : "";
		ui::MenuItem::step();
	}

	void onAction(const ActionEvent& event) override {
		depth->setDirection(inverted);
		event.unconsume();
	}
};

struct CvOffsetSlider : ui::Slider {
	struct Offset : Quantity {
		CvControl& control;

		explicit Offset(CvControl& cv) : control(cv) {}
		float getMinValue() override { return -1.f; }
		float getMaxValue() override { return 1.f; }
		float getValue() override { return control.offset.load(std::memory_order_relaxed); }
		void setValue(float value) override { control.offset.store(clamp(value, -1.f, 1.f), std::memory_order_relaxed); }
		float getDefaultValue() override { return 0.f; }
		std::string getLabel() override { return "OFFSET"; }
		std::string getDisplayValueString() override { return string::f("%+.0f", getValue() * 100.f); }
		std::string getUnit() override { return "%"; }
	} offset;

	explicit CvOffsetSlider(CvControl& cv) : offset(cv) {
		quantity = &offset;
		box.size = Vec(188.f, 24.f);
	}
};

inline void openCvSettings(CvControl& control, const std::string& label) {
	auto* menu = createMenu();
	menu->addChild(createMenuLabel(label + " \u00b7 CV modulation"));
	for (bool additive : {false, true}) {
		menu->addChild(createCheckMenuItem(additive ? "Add to knob" : "CV sets value", "",
			[&control, additive] { return control.additive.load(std::memory_order_relaxed) == additive; },
			[&control, additive] { control.additive.store(additive, std::memory_order_relaxed); }));
	}
	menu->addChild(createMenuLabel("Direct CV range"));
	for (bool bipolar : {false, true}) {
		menu->addChild(createCheckMenuItem(bipolar ? "\u00b15 V (bipolar)" : "0\u201310 V", "",
			[&control, bipolar] { return control.bipolar.load(std::memory_order_relaxed) == bipolar; },
			[&control, bipolar] { control.bipolar.store(bipolar, std::memory_order_relaxed); }));
	}
	if(control.field.supported)
		menu->addChild(createSubmenuItem("Video field",control.field.depth||control.field.offset?"Active":"Off",[&control](ui::Menu* sub){fieldMenu(sub,control.field);}));
	auto* slider = new CvDepthSlider(control);
	menu->addChild(slider);
	menu->addChild(new CvOffsetSlider(control));
	menu->addChild(createMenuLabel("Direction"));
	for (bool inverted : {false, true}) {
		auto* option = createMenuItem<CvDirectionItem>(inverted ? "Inverted" : "Normal");
		option->depth = &slider->depth;
		option->inverted = inverted;
		menu->addChild(option);
	}
}

inline constexpr const char* cvSettingsShortcut = RACK_MOD_CTRL_NAME "+Right-click";

inline bool isCvSettingsClick(const widget::Widget::ButtonEvent& event) {
	return event.button == GLFW_MOUSE_BUTTON_RIGHT && event.action == GLFW_PRESS
		&& (event.mods & RACK_MOD_MASK) == RACK_MOD_CTRL;
}

template <size_t count>
struct CvModule : StyledModule {
	std::array<CvControl, count> cv;

	virtual void processVideo(const Module::ProcessArgs&) = 0;
	virtual void snapshotMotion(int64_t) {}

	void process(const Module::ProcessArgs& args) final {
		processVideo(args);
		if (args.frame % CaptureClock::stride || !CaptureClock::readers.load(std::memory_order_relaxed))
			return;
		for (auto& control : cv)
			if (control.connected.load(std::memory_order_relaxed))
				control.current.sampleAt(args.frame);
		snapshotMotion(args.frame);
	}

	json_t* dataToJson() override {
		json_t* result = StyledModule::dataToJson();
		json_t* values = json_array();
		json_t* offsets = json_array();
		json_t* modes = json_array();
		json_t* ranges = json_array();
		for (const auto& control : cv) {
			json_array_append_new(values, json_real(control.depth.load(std::memory_order_relaxed)));
			json_array_append_new(offsets, json_real(control.offset.load(std::memory_order_relaxed)));
			json_array_append_new(modes, json_boolean(control.additive.load(std::memory_order_relaxed)));
			json_array_append_new(ranges, json_boolean(control.bipolar.load(std::memory_order_relaxed)));
		}
		json_object_set_new(result, "cvDepth", values);
		json_object_set_new(result, "cvOffset", offsets);
		json_object_set_new(result, "cvAdditive", modes);
		json_object_set_new(result, "cvBipolar", ranges);
		return result;
	}

	void dataFromJson(json_t* root) override {
		StyledModule::dataFromJson(root);
		json_t* values = json_object_get(root, "cvDepth");
		json_t* offsets = json_object_get(root, "cvOffset");
		json_t* modes = json_object_get(root, "cvAdditive");
		json_t* ranges = json_object_get(root, "cvBipolar");
		for (size_t i = 0; i < cv.size(); ++i) {
			json_t* val = json_array_get(values, i);
			cv[i].depth.store(json_is_number(val) ? clamp(static_cast<float>(json_number_value(val)), -1.f, 1.f) : 1.f,
				std::memory_order_relaxed);
			auto* offset = json_array_get(offsets, i);
			cv[i].offset.store(json_is_number(offset) ? clamp(static_cast<float>(json_number_value(offset)), -1.f, 1.f) : 0.f,
				std::memory_order_relaxed);
			cv[i].additive.store(json_is_true(json_array_get(modes, i)), std::memory_order_relaxed);
			cv[i].bipolar.store(json_is_true(json_array_get(ranges, i)), std::memory_order_relaxed);
		}
	}
};

template <size_t count>
struct PresetCvModule : CvModule<count> {
	void setPresetControl(int param, float value, int control) {
		if (!this->cv[control].locked.load(std::memory_order_relaxed))
			this->getParamQuantity(param)->setValue(value);
	}

	json_t* dataToJson() override {
		auto* root = CvModule<count>::dataToJson();
		auto* locks = json_array();
		for (size_t i = 0; i < count; ++i) {
			if (this->cv[i].locked.load(std::memory_order_relaxed))
				json_array_append_new(locks, json_integer(i));
		}
		json_object_set_new(root, "presetLocks", locks);
		return root;
	}

	void clearLocks() {
		for (auto& control : this->cv)
			control.locked.store(false, std::memory_order_relaxed);
	}

	void dataFromJson(json_t* root) override {
		CvModule<count>::dataFromJson(root);
		clearLocks();
		const auto* locks = json_object_get(root, "presetLocks");
		for (size_t i = 0; i < json_array_size(locks); ++i) {
			auto* value = json_array_get(locks, i);
			const auto index = json_integer_value(value);
			if (json_is_integer(value) && index >= 0 && static_cast<size_t>(index) < count)
				this->cv[index].locked.store(true, std::memory_order_relaxed);
		}
	}

	void onReset(const Module::ResetEvent& event) override {
		Module::onReset(event);
		clearLocks();
	}
};

struct Screw : widget::TransparentWidget {
	const float* slot = nullptr;

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		nvgSave(vg);
		nvgTranslate(vg, 7.5f, 7.5f);
		nvgBeginPath(vg);
		nvgCircle(vg, 0, .45f, 6.2f);
		nvgFillColor(vg, themed(0x888888, 0x121212));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgCircle(vg, 0, 0, 5.85f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 0, -6.f, 0, 6.f, themed(0xF9F9F9, 0x686868), themed(0x979797, 0x262626)));
		nvgFill(vg);
		nvgRotate(vg, slot ? *slot : .3f);
		nvgBeginPath(vg);
		nvgRect(vg, -.65f, -3.55f, 1.3f, 7.1f);
		nvgRect(vg, -3.55f, -.65f, 7.1f, 1.3f);
		nvgFillColor(vg, themed(0x7A7A7A, 0x121212));
		nvgFill(vg);
		nvgRestore(vg);
	}
};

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
	float dragDistance = 0.f;

	CvKnob() { box.size = Vec(30, 30); }

	void onButton(const ButtonEvent& event) override {
		if (event.button == GLFW_MOUSE_BUTTON_LEFT && event.action == GLFW_PRESS)
			depthDrag = modulation && event.pos.minus(Vec(15, 15)).norm() > 10.f;
		CvParamWidget::onButton(event);
	}

	void onDragStart(const DragStartEvent& event) override {
		if (!depthDrag) {
			auto* quantity = getParamQuantity();
			startValue = quantity ? quantity->getValue() : 0.f;
			dragDistance = 0.f;
			app::Knob::onDragStart(event);
		}
	}

	void onDragEnd(const DragEndEvent& event) override {
		if (!depthDrag)
			app::Knob::onDragEnd(event);
		depthDrag = false;
	}

	void onDragMove(const DragMoveEvent& event) override {
		if (depthDrag) {
			const float depth = modulation->depth.load(std::memory_order_relaxed);
			modulation->depth.store(clamp(depth - event.mouseDelta.y / 150.f, -1.f, 1.f), std::memory_order_relaxed);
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

	static float angle(float p) { return (0.75f + 1.5f * p) * 3.14159265f; }

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const auto accent = brandRed();
		auto* quantity = getParamQuantity();
		const float base = quantity ? quantity->getScaledValue() : .5f;
		const bool patched = modulation && !modulation->locked.load(std::memory_order_relaxed)
			&& modulation->connected.load(std::memory_order_relaxed);
		const float depth = modulation ? modulation->depth.load(std::memory_order_relaxed) : 1.f;
		const auto arc = [vg](float low, float high, float width, NVGcolor color) {
			nvgBeginPath(vg);
			nvgArc(vg, 15, 15, 13, angle(low), angle(high), NVG_CW);
			nvgStrokeWidth(vg, width);
			nvgStrokeColor(vg, color);
			nvgStroke(vg);
		};
		const auto track = themed(0x777777, 0x303030);
		arc(0, 1, 1.7f, patched ? nvgLerpRGBA(track, accent, .14f) : track);
		if (patched && depth != 0.f) {
			const bool additive = modulation->additive.load(std::memory_order_relaxed);
			const float center = (additive ? base : .5f) + modulation->offset.load(std::memory_order_relaxed);
			const float reach = (additive ? span : .5f) * std::abs(depth);
			arc(clamp(center - reach, 0.f, 1.f), clamp(center + reach, 0.f, 1.f), 2.8f,
				nvgLerpRGBA(accent, rgb(0), .18f));
		}
		nvgBeginPath(vg);
		nvgCircle(vg, 15, 15, 9);
		nvgFillColor(vg, themed(0x454545, 0x2a2a2a));
		nvgFill(vg);
		nvgStrokeColor(vg, themed(0x222222, 0x656565));
		nvgStrokeWidth(vg, 1);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgMoveTo(vg, 15 + 3 * std::cos(angle(base)), 15 + 3 * std::sin(angle(base)));
		nvgLineTo(vg, 15 + 7 * std::cos(angle(base)), 15 + 7 * std::sin(angle(base)));
		nvgStrokeColor(vg, rgb(0xf2f2f2));
		nvgStrokeWidth(vg, 1.5f);
		nvgStroke(vg);
		if (patched && quantity) {
			const float live = rescale(modulation->current.load(std::memory_order_relaxed), quantity->getMinValue(),
				quantity->getMaxValue(), 0.f, 1.f);
			const float phase = angle(clamp(live, 0.f, 1.f));
			const float x = 15 + 13 * std::cos(phase);
			const float y = 15 + 13 * std::sin(phase);
			auto glow = brandRed(true);
			auto edge = glow;
			glow.a = settings::preferDarkPanels ? .42f : .24f;
			edge.a = 0.f;
			nvgBeginPath(vg);
			nvgCircle(vg, x, y, 6.5f);
			nvgFillPaint(vg, nvgRadialGradient(vg, x, y, 2, 6.5, glow, edge));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, x, y, 2.7f);
			nvgFillColor(vg, nvgLerpRGBA(brandRed(true), rgb(0xffffff), .32f));
			nvgFill(vg);
			nvgStrokeColor(vg, rgb(0x262626));
			nvgStrokeWidth(vg, 1.25f);
			nvgStroke(vg);
		}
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

enum class VideoKind { Channel = 1, Mask, Distance, Image };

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
		nvgStrokeColor(args.vg, brandRed());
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

	bool draw(NVGcontext* vg, Vec anchor, float height, bool leftAligned = false) const {
		const auto& svg = settings::preferDarkPanels ? dark : light;
		if (!svg)
			return false;
		const Vec size = svg->getSize();
		const float scale = height / size.y;
		nvgSave(vg);
		nvgTranslate(vg, anchor.x - (leftAligned ? 0.f : size.x * scale / 2.f), anchor.y - height / 2.f);
		nvgScale(vg, scale, scale);
		svg->draw(vg);
		nvgRestore(vg);
		return true;
	}
};

struct Panel : ModuleWidget {
	std::string title;
	PanelMark brandMark;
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
		if (headerLogo)
			headerMark.load(headerLogo);
		const std::string assetName = "res/Panel" + std::to_string(hp * 15);
		setPanel(createPanel(asset::plugin(pluginInstance, assetName + ".svg"),
			asset::plugin(pluginInstance, assetName + "-dark.svg")));
		const std::array<Vec, 4> positions{{Vec(0, 0), Vec(box.size.x - 15, 0), Vec(0, 365), Vec(box.size.x - 15, 365)}};
		for (size_t index = 0; index < positions.size(); ++index) {
			auto* screw = createWidget<Screw>(positions[index]);
			screw->box.size = Vec(15, 15);
			screw->slot = module ? &module->screwAngles[index] : nullptr;
			addChild(screw);
		}
	}

	void draw(const DrawArgs& args) override {
		ModuleWidget::draw(args);
		nvgSave(args.vg);
		const float center = box.size.x / 2;
		nvgTextLetterSpacing(args.vg, 1);
		constexpr float markHeight = 30.f;
		if (!headerMark.draw(args.vg, Vec(titleX, titleY), markHeight, true)) {
			auto* vg = args.vg;
			constexpr float textOffset = 35.f;
			// Match the wordmark's 9 px ascenders and 6.4 px x-height.
			constexpr float titleSize = 12.2f;
			const auto font = APP->window->loadFont(asset::plugin(pluginInstance, "res/brand/Oxanium-SemiBold.ttf"));
			nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
			nvgFontSize(vg, titleSize);
			nvgTextLetterSpacing(vg, 0.f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			const float available = box.size.x - titleX - 16.f;
			const float width = nvgTextBounds(vg, 0.f, 0.f, title.c_str(), nullptr, nullptr);
			const bool signet = brandMark.draw(vg, Vec(titleX, titleY), markHeight, true);
			const float offset = signet ? textOffset : 0.f;
			// Keep the same type size and baseline on narrow panels.
			const float tracking = (available - offset - width) / std::max(1.f, float(title.size()));
			nvgTextLetterSpacing(vg, std::min(.8f, tracking));
			nvgFillColor(vg, themed(0xc8102e, 0xf4f3ef));
			nvgText(vg, titleX + offset, titleY + 4.3f, title.c_str(), nullptr);
		}
		const bool narrow = box.size.x < 135.f;
        nvgTextLetterSpacing(args.vg, narrow ? .4f : 1.1f);
        const bool mark = brandMark.draw(args.vg, Vec(center - (narrow ? 36.f : 46.f), 368), narrow ? 13.f : 16.f);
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
