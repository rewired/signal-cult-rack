#pragma once
#include "latest_frame.hpp"

namespace video {

inline constexpr std::array rasterSizes{
	Preset{"16:9", {32, 18}}, Preset{"16:9", {64, 36}}, Preset{"16:9", {96, 54}},
	Preset{"4:3", {48, 36}}, Preset{"4:3", {64, 48}}, Preset{"1:1", {32, 32}},
	Preset{"1:1", {64, 64}}, Preset{"9:16", {36, 64}},
};
inline constexpr int defaultRaster = 1;
inline constexpr int maxRasterSamples = [] {
	int count = 0;
	for (const auto& preset : rasterSizes)
		count = std::max(count, preset.size.width * preset.size.height);
	return count;
}();

inline int rasterIndex(Module& module, int param) {
	return clamp(static_cast<int>(module.getParam(param).getValue()), 0, static_cast<int>(rasterSizes.size()) - 1);
}

inline int rasterSamples(Size size) { return size.width * size.height; }

inline int textureIndex(Size size, int rasterSample) {
	return (size.height - 1 - rasterSample / size.width) * size.width + rasterSample % size.width;
}

struct RasterFrame {
	unsigned generation = 0;
	Size size;
	std::array<float, maxRasterSamples> pixels{};
	bool valid = false;
};

inline std::string rasterLabel(int index) {
	const auto& preset = rasterSizes[index];
	return string::f("%s  %d×%d  %.4f MP", preset.ratio, preset.size.width, preset.size.height, preset.size.megapixels());
}

inline void setVideoParamWithHistory(Module& module, int param, float value);

inline void openRasterMenu(Module* module, int param) {
	if (!module) return;
	const int64_t id = module->id;
	auto* menu = createMenu();
	for (int index = 0; index < static_cast<int>(rasterSizes.size()); ++index) {
		menu->addChild(createCheckMenuItem(rasterLabel(index), "",
			[id, param, index] {
				auto* m = sc::findModule<>(id);
				return m && rasterIndex(*m, param) == index;
			},
			[id, param, index] {
				if (auto* m = sc::findModule<>(id))
					setVideoParamWithHistory(*m, param, float(index));
			}));
	}
}

inline Choice* selectionButton(Panel& panel, Vec position, Vec size, std::function<std::string()> label,
	std::function<void()> action = {}) {
	auto* button = new Choice;
	button->box = math::Rect(position, size);
	button->label = std::move(label);
	button->open = std::move(action);
	panel.addChild(button);
	return button;
}

inline void setVideoParamWithHistory(Module& module, int param, float value) {
	auto* quantity = module.getParamQuantity(param);
	const float previous = quantity->getValue();
	if (previous == value)
		return;
	auto* change = new history::ParamChange;
	change->name = "change " + string::lowercase(quantity->name);
	change->moduleId = module.id;
	change->paramId = param;
	change->oldValue = previous;
	change->newValue = value;
	quantity->setValue(value);
	APP->history->push(change);
}

inline ui::MenuItem* parameterMenuItem(int64_t moduleId, int param, int index, const std::string& label) {
	return createCheckMenuItem(label, "",
		[moduleId, param, index] {
			auto* target = sc::findModule<Module>(moduleId);
			return target && target->getParam(param).getValue() == index;
		},
		[moduleId, param, index] {
			if (auto* target = sc::findModule<Module>(moduleId))
				setVideoParamWithHistory(*target, param, index);
		});
}

inline void parameterMenu(Module* module, int param, const std::vector<std::string>& labels) {
	auto* menu = createMenu();
	for (int index = 0; index < static_cast<int>(labels.size()); ++index)
		menu->addChild(parameterMenuItem(module->id, param, index, labels[index]));
}

} // namespace video
