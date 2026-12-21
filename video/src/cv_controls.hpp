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

} // namespace video
