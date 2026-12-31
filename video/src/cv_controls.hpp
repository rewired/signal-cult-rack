#pragma once

// Included after StyledModule and shared drawing helpers.
namespace video {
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

struct FieldRoute {
	bool supported = false;
	// Edited on the UI thread, sampled by the recorder on the audio thread.
	std::atomic<float> depth{0.f}, offset{0.f}, low{0.f}, high{1.f};
	std::atomic<bool> bipolar{true}, invert{false};
	std::atomic<int> channel{0}, source{0}, operation{0};

	void clear() {
		depth = offset = low = 0.f;
		high = 1.f;
		bipolar = true;
		invert = false;
		channel = source = operation = 0;
	}
};

struct FieldSlider : ui::Slider {
	struct Value : Quantity {
		std::atomic<float>* v;
		float lo, initial;
		std::string name;
		float getMinValue() override { return lo; }
		float getValue() override { return *v; }
		void setValue(float f) override { *v = clamp(f, lo, 1.f); }
		float getDefaultValue() override { return initial; }
		std::string getLabel() override { return name; }
		std::string getDisplayValueString() override { return string::f("%.1f%%", *v * 100); }
	} field;
	FieldSlider(std::atomic<float>& value, const char* label, float min=0, float initial=0) {
		field.v=&value; field.name=label; field.lo=min; field.initial=initial;
		quantity=&field; box.size=Vec(190,24);
	}
};

inline std::unique_ptr<history::ModuleChange> beginCvModuleEdit(int64_t moduleId, const char* name) {
	if (moduleId < 0 || !APP || !APP->scene || !APP->scene->rack)
		return {};
	auto* panel = APP->scene->rack->getModule(moduleId);
	if (!panel)
		return {};
	auto change = std::make_unique<history::ModuleChange>();
	change->name = name;
	change->moduleId = moduleId;
	change->oldModuleJ = panel->toJson();
	return change;
}

inline void finishCvModuleEdit(std::unique_ptr<history::ModuleChange> change) {
	if (!change || !APP || !APP->scene || !APP->scene->rack || !APP->history)
		return;
	auto* panel = APP->scene->rack->getModule(change->moduleId);
	if (!panel)
		return;
	change->newModuleJ = panel->toJson();
	if (json_equal(change->oldModuleJ, change->newModuleJ))
		return;
	APP->history->push(change.release());
}

template <class Fn>
inline void applyCvModuleEdit(int64_t moduleId, const char* name, Fn&& fn) {
	auto change = beginCvModuleEdit(moduleId, name);
	fn();
	finishCvModuleEdit(std::move(change));
}

inline void fieldMenu(ui::Menu* menu, FieldRoute& r, int64_t moduleId = -1) {
	static const char* sources[]={"FIELD A","FIELD B","FIELD C","FIELD D"};
	static const char* operations[]={"Add","Multiply","Replace"};
	menu->addChild(createSubmenuItem("Source",sources[r.source],[&r,moduleId](ui::Menu* sub){
		for(int i=0;i<4;i++)sub->addChild(createCheckMenuItem(sources[i],"",[&r,i]{return r.source==i;},[&r,i,moduleId]{
			applyCvModuleEdit(moduleId,"change field source",[&]{r.source=i;});
		}));
	}));
	menu->addChild(createSubmenuItem("Operation",operations[r.operation],[&r,moduleId](ui::Menu* sub){
		for(int i=0;i<3;i++)sub->addChild(createCheckMenuItem(operations[i],"",[&r,i]{return r.operation==i;},[&r,i,moduleId]{
			applyCvModuleEdit(moduleId,"change field operation",[&]{r.operation=i;});
		}));
	}));
	static const char* channels[]={"Luminance","Red","Green","Blue","Alpha"};
	menu->addChild(createSubmenuItem("Channel", channels[r.channel], [&r,moduleId](ui::Menu* sub){
		for(int i=0;i<5;i++)
			sub->addChild(createCheckMenuItem(channels[i],"",[&r,i]{return r.channel==i;},[&r,i,moduleId]{
				applyCvModuleEdit(moduleId,"change field channel",[&]{r.channel=i;});
			}));
	}));
	menu->addChild(new FieldSlider(r.depth,"DEPTH"));
	menu->addChild(new FieldSlider(r.offset,"OFFSET",-1));
	menu->addChild(new FieldSlider(r.low,"MIN"));
	menu->addChild(new FieldSlider(r.high,"MAX",0,1));
	menu->addChild(createCheckMenuItem("Bipolar","",[&r]{return r.bipolar.load();},[&r,moduleId]{
		applyCvModuleEdit(moduleId,"toggle field bipolar",[&]{r.bipolar=!r.bipolar;});
	}));
	menu->addChild(createCheckMenuItem("Invert","",[&r]{return r.invert.load();},[&r,moduleId]{
		applyCvModuleEdit(moduleId,"toggle field invert",[&]{r.invert=!r.invert;});
	}));
	menu->addChild(createMenuItem("Clear field modulation","",[&r,moduleId]{
		applyCvModuleEdit(moduleId,"clear field modulation",[&]{r.clear();});
	}));
}

// Only seed new controls. Patch and take data restore their own ranges.
inline std::atomic<bool> defaultDirectCvBipolar{false};

struct CvControl {
	FieldRoute field;
	std::atomic<float> depth{1.f};
	std::atomic<float> offset{0.f};
	TimedValue<float> current{0.f};
	std::atomic<bool> connected{false};
	std::atomic<bool> locked{false};
	std::atomic<bool> additive{false};
	std::atomic<bool> bipolar{defaultDirectCvBipolar.load(std::memory_order_relaxed)};

	float update(float base, Input& input, float scale, float low, float high, bool cyclic = false, bool stepped = false) {
		const bool patched = input.isConnected();
		float value = base;
		if (patched && !locked.load(std::memory_order_relaxed)) {
			const float raw = input.getVoltage();
			const float voltage = std::isfinite(raw) ? raw : 0.f;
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

	int64_t moduleId = -1;
	std::unique_ptr<history::ModuleChange> change;

	explicit CvDepthSlider(CvControl& cv, int64_t moduleId = -1) : depth(cv), moduleId(moduleId) {
		quantity = &depth;
		box.size = Vec(188.f, 24.f);
	}

	void onDragStart(const DragStartEvent& event) override {
		change = beginCvModuleEdit(moduleId, "adjust CV depth");
		ui::Slider::onDragStart(event);
	}

	void onDragEnd(const DragEndEvent& event) override {
		ui::Slider::onDragEnd(event);
		finishCvModuleEdit(std::move(change));
	}
};

struct CvDirectionItem : ui::MenuItem {
	CvDepthSlider::Depth* depth = nullptr;
	bool inverted = false;
	int64_t moduleId = -1;

	void step() override {
		rightText = depth->inverted == inverted ? "✓" : "";
		ui::MenuItem::step();
	}

	void onAction(const ActionEvent& event) override {
		applyCvModuleEdit(moduleId, "change CV direction", [&] { depth->setDirection(inverted); });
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
	int64_t moduleId = -1;
	std::unique_ptr<history::ModuleChange> change;

	explicit CvOffsetSlider(CvControl& cv, int64_t moduleId = -1) : offset(cv), moduleId(moduleId) {
		quantity = &offset;
		box.size = Vec(188.f, 24.f);
	}

	void onDragStart(const DragStartEvent& event) override {
		change = beginCvModuleEdit(moduleId, "adjust CV offset");
		ui::Slider::onDragStart(event);
	}

	void onDragEnd(const DragEndEvent& event) override {
		ui::Slider::onDragEnd(event);
		finishCvModuleEdit(std::move(change));
	}
};

inline void addDirectCvRanges(ui::Menu* menu, std::atomic<bool>& range, int64_t moduleId = -1) {
	for (bool bipolar : {false, true}) {
		menu->addChild(createCheckMenuItem(bipolar ? "\u00b15 V (bipolar)" : "0\u201310 V", "",
			[&range, bipolar] { return range.load(std::memory_order_relaxed) == bipolar; },
			[&range, bipolar, moduleId] {
				applyCvModuleEdit(moduleId, "change CV range", [&] { range.store(bipolar, std::memory_order_relaxed); });
			}));
	}
}

inline void openCvSettings(CvControl& control, const std::string& label, int64_t moduleId = -1) {
	auto* menu = createMenu();
	menu->addChild(createMenuLabel(label + " \u00b7 CV modulation"));
	for (bool additive : {false, true}) {
		menu->addChild(createCheckMenuItem(additive ? "Add to knob" : "CV sets value", "",
			[&control, additive] { return control.additive.load(std::memory_order_relaxed) == additive; },
			[&control, additive, moduleId] {
				applyCvModuleEdit(moduleId, "change CV mode", [&] { control.additive.store(additive, std::memory_order_relaxed); });
			}));
	}
	menu->addChild(createMenuLabel("Direct CV range"));
	addDirectCvRanges(menu, control.bipolar, moduleId);
	if(control.field.supported)
		menu->addChild(createSubmenuItem("Video field",control.field.depth||control.field.offset?"Active":"Off",[&control,moduleId](ui::Menu* sub){fieldMenu(sub,control.field,moduleId);}));
	auto* slider = new CvDepthSlider(control, moduleId);
	menu->addChild(slider);
	menu->addChild(new CvOffsetSlider(control, moduleId));
	menu->addChild(createMenuLabel("Direction"));
	for (bool inverted : {false, true}) {
		auto* option = createMenuItem<CvDirectionItem>(inverted ? "Inverted" : "Normal");
		option->depth = &slider->depth;
		option->inverted = inverted;
		option->moduleId = moduleId;
		menu->addChild(option);
	}
	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createSubmenuItem("Signal Cult Video default range", "", [](ui::Menu* sub) {
		sub->addChild(createMenuLabel("New modules only"));
		addDirectCvRanges(sub, defaultDirectCvBipolar);
	}));
}

inline constexpr const char* cvSettingsShortcut = RACK_MOD_CTRL_NAME "+Right-click";

inline bool isCvSettingsClick(const widget::Widget::ButtonEvent& event) {
	return event.button == GLFW_MOUSE_BUTTON_RIGHT && event.action == GLFW_PRESS
		&& (event.mods & RACK_MOD_MASK) == RACK_MOD_CTRL;
}

template <size_t count>
struct CvModule : StyledModule {
	std::array<CvControl, count> cv;

	void collectTakeControls(std::vector<CvControl*>& controls) override {
		for (auto& control : cv)
			controls.push_back(&control);
	}

	virtual void processVideo(const Module::ProcessArgs&) = 0;
	virtual void snapshotMotion(int64_t) {}

	void process(const Module::ProcessArgs& args) override {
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
struct PresetCvModule : sc::PresetCvModule<CvModule<count>> {
	bool parameterLocked(int param) const override {
		return size_t(param) < count && this->cv[param].locked.load(std::memory_order_relaxed);
	}
};

} // namespace video
