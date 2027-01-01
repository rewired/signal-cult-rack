#pragma once
#include "controls.hpp"

namespace sc::ui::palette {
using namespace rack;

struct SwatchItem : rack::ui::MenuItem {
	unsigned color = 0;
	void draw(const DrawArgs& args) override {
		rack::ui::MenuItem::draw(args);
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, box.size.x - 40.f, 4.f, 18.f, box.size.y - 8.f, 2.5f);
		nvgFillColor(args.vg, sc::rgbHex(color));
		nvgFill(args.vg);
	}
};

// A menu retains the edit until its last widget closes. Consumers own
// the target and commit one undo action in their edit destructor.
struct ColorEdit {
	unsigned color = 0;
	float hsv[3]{};
	virtual ~ColorEdit() = default;
	virtual void apply(unsigned color) = 0;
	static std::string hexColor(unsigned value) { return string::f("#%06X", value); }
	static int parseColor(const std::string& text) {
		const std::string digits = text.substr(!text.empty() && text[0] == '#');
		if (digits.size() != 6 || digits.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
			return -1;
		return int(std::strtoul(digits.c_str(), nullptr, 16));
	}
	void readColor() {
		const auto c = sc::rgbHex(color);
		const float high = std::max({c.r, c.g, c.b}), low = std::min({c.r, c.g, c.b}), span = high - low;
		if (span > 0.f) {
			const float sector = high == c.r ? (c.g - c.b) / span : high == c.g ? 2.f + (c.b - c.r) / span : 4.f + (c.r - c.g) / span;
			hsv[0] = (sector < 0.f ? sector + 6.f : sector) / 6.f;
		}
		else
			hsv[0] = 0.f;
		hsv[1] = high > 0.f ? span / high : 0.f;
		hsv[2] = high;
	}
	static unsigned fromHsv(const float* hsv) {
		unsigned result = 0;
		for (float offset : {5.f, 3.f, 1.f}) {
			const float k = std::fmod(offset + hsv[0] * 6.f, 6.f);
			const float level = hsv[2] * (1.f - hsv[1] * rack::math::clamp(std::min(k, 4.f - k), 0.f, 1.f));
			result = result << 8 | unsigned(std::round(level * 255.f));
		}
		return result;
	}
};

struct ColorSlider : rack::ui::Slider {
	struct Part : Quantity {
		std::shared_ptr<ColorEdit> edit;
		int index;
		float getValue() override { return edit->hsv[index]; }
		void setValue(float value) override {
			edit->hsv[index] = rack::math::clamp(value, 0.f, 1.f);
			edit->apply(ColorEdit::fromHsv(edit->hsv));
		}
		float getDefaultValue() override { return index ? 1.f : 0.f; }
		std::string getLabel() override { return std::array<const char*, 3>{"Hue", "Saturation", "Brightness"}[index]; }
		std::string getDisplayValueString() override { return string::f("%.0f", getValue() * (index ? 100.f : 360.f)); }
		std::string getUnit() override { return index ? "%" : "°"; }
	} part;
	ColorSlider(std::shared_ptr<ColorEdit> edit, int index) {
		part.edit = std::move(edit);
		part.index = index;
		quantity = &part;
		box.size.x = 190.f;
	}
};

struct ColorField : rack::ui::TextField {
	std::shared_ptr<ColorEdit> edit;
	void step() override {
		// Follow the sliders unless the user is typing here.
		if (APP->event->getSelectedWidget() != this && text != ColorEdit::hexColor(edit->color)) {
			text = ColorEdit::hexColor(edit->color);
			cursor = std::clamp(cursor, 0, int(text.size()));
			selection = std::clamp(selection, 0, int(text.size()));
		}
		rack::ui::TextField::step();
	}
	void onChange(const ChangeEvent&) override {
		const int color = ColorEdit::parseColor(string::trim(text));
		if (color < 0 || unsigned(color) == edit->color)
			return;
		edit->apply(color);
		edit->readColor();
	}
};

struct ColorPreview : widget::Widget {
	std::shared_ptr<ColorEdit> edit;
	ColorPreview() { box.size = Vec(190.f, 22.f); }
	void draw(const DrawArgs& args) override {
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 6.f, 3.f, box.size.x - 12.f, box.size.y - 6.f, 3.f);
		nvgFillColor(args.vg, sc::rgbHex(edit->color));
		nvgFill(args.vg);
	}
};

inline void addColorEditor(rack::ui::Menu* menu, const std::shared_ptr<ColorEdit>& edit) {
	auto* preview = new ColorPreview;
	preview->edit = edit;
	menu->addChild(preview);
	auto* field = new ColorField;
	field->box.size.x = 190.f;
	field->edit = edit;
	field->setText(ColorEdit::hexColor(edit->color));
	menu->addChild(field);
	for (int i = 0; i < 3; ++i)
		menu->addChild(new ColorSlider(edit, i));
}

} // namespace sc::ui::palette
