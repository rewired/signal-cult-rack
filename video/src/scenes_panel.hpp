#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include "scenes.hpp"

namespace video {

// Pads are SVG drawings. Their marker tones are replaced before parsing, so any color stays a
// crisp vector drawing. Rack paints the first and last stop of a gradient only.
struct PadArt {
	using Swap = std::pair<const char*, unsigned>;

	static unsigned mix(unsigned a, unsigned b, float amount) {
		unsigned result = 0;
		for (int shift : {16, 8, 0}) {
			const float from = (a >> shift) & 255, to = (b >> shift) & 255;
			result |= unsigned(std::round(from + (to - from) * amount)) << shift;
		}
		return result;
	}

	static window::Svg* paint(const std::string& name, unsigned key, const std::vector<Swap>& swaps) {
		static std::map<std::string, std::string> sources;
		static std::map<std::pair<std::string, unsigned>, std::unique_ptr<window::Svg>> drawings;
		// Dragging a color slider visits many tones.
		if (drawings.size() > 256)
			drawings.clear();
		auto& drawing = drawings[{name, key}];
		if (drawing)
			return drawing.get();
		drawing = std::make_unique<window::Svg>();
		auto& source = sources[name];
		if (source.empty()) {
			std::ifstream file(std::filesystem::u8path(asset::plugin(pluginInstance, "res/scenes/" + name + ".svg")));
			source.assign(std::istreambuf_iterator<char>(file), {});
		}
		auto text = source;
		for (const auto& swap : swaps) {
			const auto tone = string::f("#%06x", swap.second);
			for (size_t at = 0; (at = text.find(swap.first, at)) != std::string::npos; at += tone.size())
				text.replace(at, tone.size(), tone);
		}
		try {
			drawing->loadString(text);
		}
		catch (const std::exception& error) {
			WARN("Scenes pad %s: %s", name.c_str(), error.what());
		}
		return drawing.get();
	}

	static window::Svg* lit(unsigned color) {
		return paint("PadLit", color, {{"#ffc21a", color}, {"#ffd35c", mix(color, 0xffffff, .45f)},
			{"#fff2c6", mix(color, 0xffffff, .85f)}, {"#a87b05", mix(color, 0x000000, .5f)}});
	}
	// Stored pads carry a hint of their color. Empty ones are plain rubber.
	static window::Svg* rubber(unsigned color, bool used) {
		const bool dark = settings::preferDarkPanels;
		const std::array<unsigned, 3> tones = dark ? std::array<unsigned, 3>{0x5c5c5e, 0x434345, 0x707072}
			: std::array<unsigned, 3>{0xa9a9a8, 0x8e8e8d, 0xbcbcbb};
		static constexpr const char* bright[] = {"#a9a9a8", "#8e8e8d", "#bcbcbb"};
		static constexpr const char* dim[] = {"#5c5c5e", "#434345", "#707072"};
		std::vector<Swap> swaps;
		for (int i = 0; i < 3; ++i)
			swaps.push_back({(dark ? dim : bright)[i], used ? mix(tones[i], color, .3f)
				: mix(tones[i], dark ? 0x1c1c1d : 0xc4c4c3, .55f)});
		return paint(dark ? "Pad-dark" : "Pad", used ? color : ~0u, swaps);
	}
};

inline constexpr const char* sceneNames[] = {"Intro", "Verse", "Hook", "Chorus", "Bridge", "Build", "Drop",
	"Break", "Solo", "Outro"};

struct SwatchItem : ui::MenuItem {
	unsigned color = 0;
	void draw(const DrawArgs& args) override {
		ui::MenuItem::draw(args);
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, box.size.x - 40.f, 4.f, 18.f, box.size.y - 8.f, 2.5f);
		nvgFillColor(args.vg, rgb(color));
		nvgFill(args.vg);
	}
};

// Shared by the widgets of one color editor. The last one to close records a single undo step.
struct ColorEdit {
	int64_t moduleId;
	int entry; // -1 until the first change of a new color.
	Scenes::Document before;
	unsigned color;
	float hsv[3];
	std::vector<int> pads; // Fixed on opening. A drag may pass the color of another pad.

	ColorEdit(Scenes* m, int pad, int index) : moduleId(m->id), entry(index), before(m->document()) {
		if (index >= 0) {
			color = m->palette[index];
			for (int i = 0; i < scenes::total; ++i)
				if (m->colors[i] == color)
					pads.push_back(i);
		}
		else {
			color = m->colors[pad] == Scenes::gray ? Scenes::cableColors[0].value : m->colors[pad];
			pads.push_back(pad);
		}
		readColor();
	}
	~ColorEdit() {
		auto* m = sc::findModule<Scenes>(moduleId);
		if (!m || entry < 0)
			return;
		const auto after = m->document();
		if (after == before)
			return;
		sc::pushPropertyAction<Scenes, Scenes::Document>(m, "edit color", before, after,
			[](Scenes* target, const Scenes::Document& doc) { target->setDocument(doc); });
	}
	void readColor() {
		const auto c = rgb(color);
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
			const float level = hsv[2] * (1.f - hsv[1] * clamp(std::min(k, 4.f - k), 0.f, 1.f));
			result = result << 8 | unsigned(std::round(level * 255.f));
		}
		return result;
	}
	void apply(unsigned next) {
		auto* m = sc::findModule<Scenes>(moduleId);
		if (!m || next == color)
			return;
		if (entry < 0) {
			if (int(m->palette.size()) >= Scenes::maxColors)
				return;
			entry = m->palette.size();
			m->palette.push_back(next);
		}
		if (entry < int(m->palette.size()))
			m->recolor(entry, next, pads);
		color = next;
	}
};

struct ColorSlider : ui::Slider {
	struct Part : Quantity {
		std::shared_ptr<ColorEdit> edit;
		int index;
		float getValue() override { return edit->hsv[index]; }
		void setValue(float value) override {
			edit->hsv[index] = clamp(value, 0.f, 1.f);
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

struct ColorField : ui::TextField {
	std::shared_ptr<ColorEdit> edit;
	void step() override {
		// Follow the sliders unless the user is typing here.
		if (APP->event->getSelectedWidget() != this && text != Scenes::hexColor(edit->color))
			text = Scenes::hexColor(edit->color);
		ui::TextField::step();
	}
	void onChange(const ChangeEvent&) override {
		const int color = Scenes::parseColor(string::trim(text));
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
		nvgFillColor(args.vg, rgb(edit->color));
		nvgFill(args.vg);
	}
};

inline void addColorEditor(ui::Menu* menu, Scenes* m, int scene, int entry) {
	auto edit = std::make_shared<ColorEdit>(m, scene, entry);
	auto* preview = new ColorPreview;
	preview->edit = edit;
	menu->addChild(preview);
	auto* field = new ColorField;
	field->box.size.x = 190.f;
	field->edit = edit;
	field->setText(Scenes::hexColor(edit->color));
	menu->addChild(field);
	for (int i = 0; i < 3; ++i)
		menu->addChild(new ColorSlider(edit, i));
}

// Applies on Enter and when the menu closes.
struct PadTextField : ui::TextField {
	bool note = false;
	int64_t moduleId = -1;
	int scene = 0;
	bool focused = false;
	std::string initial;

	void commit() {
		if (text == initial)
			return;
		initial = text;
		if (auto* target = sc::findModule<Scenes>(moduleId))
			note ? target->noteScene(scene, string::trim(text)) : target->renameScene(scene, string::trim(text));
	}
	~PadTextField() override { commit(); }
	void step() override {
		if (!focused && !note) {
			focused = true;
			APP->event->setSelectedWidget(this);
			selectAll();
		}
		ui::TextField::step();
	}
	void onSelectKey(const SelectKeyEvent& event) override {
		if (event.action == GLFW_PRESS && (event.key == GLFW_KEY_ENTER || event.key == GLFW_KEY_KP_ENTER)) {
			commit();
			if (auto* overlay = getAncestorOfType<ui::MenuOverlay>())
				overlay->requestDelete();
			event.consume(this);
			return;
		}
		ui::TextField::onSelectKey(event);
	}
};

struct ScenePad : app::Switch {
	static constexpr float width = 63.f, height = 56.f;
	int scene = 0;
	float light = 0.f;

	ScenePad() {
		box.size = Vec(width, height);
		momentary = true;
	}

	Scenes* scenes() const { return scene < scenes::total ? scenesHost(module) : nullptr; }
	unsigned color() const {
		static constexpr unsigned preview[] = {Scenes::gray, 0x3695ef, 0xffb437, Scenes::gray};
		if (module)
			return scenes() ? scenes()->colors[scene] : Scenes::gray;
		return preview[scene % 4];
	}
	bool used() const { return module ? scenes() && scenes()->available(scene) : scene < 5 || scene == 8 || scene == 10; }
	bool queued() const { return scenes() && scenes()->queuedScene.load(std::memory_order_relaxed) == scene; }
	std::string name() const {
		if (!module)
			return used() ? scene < 5 ? sceneNames[std::array<int, 5>{0, 1, 6, 7, 9}[scene]] : "Scene " + std::to_string(scene + 1) : "";
		if (!scenes())
			return "";
		const auto& given = scenes()->names[scene];
		return !given.empty() ? given : used() ? "Scene " + std::to_string(scene + 1) : "";
	}
	bool pressed() { return module && getParamQuantity() && getParamQuantity()->getValue() > .5f; }
	static float pulse() { return .5f + .5f * std::sin(float(std::fmod(system::getTime(), 1.) * 6.283185307)); }

	static void ring(NVGcontext* vg, NVGcolor ink, float alpha) {
		ink.a = alpha * .55f;
		auto clear = ink;
		clear.a = 0.f;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, -8.f, -8.f, width + 16.f, height + 16.f, 10.f);
		nvgRoundedRect(vg, 0.f, 0.f, width, height, 5.f);
		nvgPathWinding(vg, NVG_HOLE);
		nvgFillPaint(vg, nvgBoxGradient(vg, 0.f, 0.f, width, height, 5.f, 8.f, ink, clear));
		nvgFill(vg);
		ink.a = alpha;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, -.9f, -.9f, width + 1.8f, height + 1.8f, 5.7f);
		nvgStrokeColor(vg, ink);
		nvgStrokeWidth(vg, 2.2f);
		nvgStroke(vg);
	}

	void number(NVGcontext* vg, NVGcolor ink) {
		drawText(vg, Vec(6.f, 11.f), std::to_string(scene + 1), 12.5f, NVG_ALIGN_LEFT, ink, "Nunito-Bold.ttf");
	}

	void title(NVGcontext* vg, NVGcolor ink) {
		// Uppercase and shorten by characters. A name may contain umlauts.
		auto letters = string::UTF8toUTF32(name());
		for (auto& letter : letters)
			if ((letter >= U'a' && letter <= U'z') || (letter >= 0xe0 && letter <= 0xfe && letter != 0xf7))
				letter -= 0x20;
		auto label = string::UTF32toUTF8(letters);
		const auto measure = [&] {
			const auto font = APP->window->loadFont(asset::system("res/fonts/Nunito-Bold.ttf"));
			nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
			nvgFontSize(vg, 8.8f);
			return nvgTextBounds(vg, 0.f, 0.f, label.c_str(), nullptr, nullptr);
		};
		while (letters.size() > 1 && measure() > width) {
			letters.pop_back();
			label = string::UTF32toUTF8(letters) + "…";
		}
		drawText(vg, Vec(width / 2.f, height + 7.f), label, 8.8f, NVG_ALIGN_CENTER, ink, "Nunito-Bold.ttf");
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		nvgSave(vg);
		if (pressed())
			nvgTranslate(vg, 0.f, .8f);
		if (auto* art = PadArt::rubber(color(), used()))
			art->draw(vg);
		number(vg, settings::preferDarkPanels ? rgb(used() ? 0xe4e4e4 : 0x858587) : rgb(used() ? 0x29292b : 0x7c7c7d));
		nvgRestore(vg);

		title(vg, panelInk());
	}

	// Rack keeps layer 1 bright when the room is dimmed.
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			drawLight(args.vg);
		app::Switch::drawLayer(args, layer);
	}

	void drawLight(NVGcontext* vg) {
		const float level = std::max(light, pressed() ? .55f : 0.f);
		const auto tone = rgb(color());
		// Stored pads stay readable in a dark room.
		if (const float ember = .75f * (1.f - settings::rackBrightness); ember > .01f && used()) {
			number(vg, nvgTransRGBAf(tone, ember));
			title(vg, nvgTransRGBAf(tone, ember));
		}
		if (level > .004f) {
			for (const auto& glow : {std::pair<float, float>{24.f, .42f}, {9.f, .6f}}) {
				const float reach = glow.first;
				auto inner = tone, outer = tone;
				inner.a = glow.second * level * (.7f + settings::haloBrightness);
				outer.a = 0.f;
				nvgBeginPath(vg);
				nvgRect(vg, -reach, -reach, width + 2.f * reach, height + 2.f * reach);
				nvgRoundedRect(vg, .5f, .5f, width - 1.f, height - 1.f, 5.f);
				nvgPathWinding(vg, NVG_HOLE);
				nvgFillPaint(vg, nvgBoxGradient(vg, reach * .3f, reach * .3f, width - reach * .6f, height - reach * .6f,
					8.f, reach * 1.5f, inner, outer));
				nvgFill(vg);
			}
			nvgSave(vg);
			if (pressed())
				nvgTranslate(vg, 0.f, .8f);
			nvgGlobalAlpha(vg, level);
			if (auto* art = PadArt::lit(color()))
				art->draw(vg);
			// The lit body is always light enough for black, even with a dark own color.
			number(vg, rgb(0x000000));
			if (scenes() && scenes()->activeScene.load() == scene && scenes()->edited()) {
				nvgBeginPath(vg);
				nvgCircle(vg, width - 9.f, 9.5f, 2.4f);
				nvgFillColor(vg, rgb(0x000000));
				nvgFill(vg);
			}
			nvgRestore(vg);
		}
		if (queued())
			ring(vg, rgb(0x2f9dff), .45f + .55f * pulse());
		else if (scenes() && scenes()->storing.load())
			ring(vg, rgb(0xff3b4e), .3f + .5f * pulse());
	}

	void appendContextMenu(ui::Menu* menu) override {
		if (!scenes())
			return;
		const int64_t id = scenes()->id;
		const int slot = scene;
		menu->addChild(new ui::MenuSeparator);
		for (bool note : {false, true}) {
			auto* field = new PadTextField;
			field->box.size.x = 220.f;
			field->moduleId = id;
			field->scene = slot;
			field->note = note;
			field->placeholder = note ? "Note, shown on hover" : "Name";
			field->initial = note ? scenes()->notes[scene] : scenes()->names[scene];
			field->setText(field->initial);
			menu->addChild(field);
		}
		menu->addChild(createSubmenuItem("Name suggestions", "", [id, slot](ui::Menu* sub) {
			for (const char* name : sceneNames)
				sub->addChild(createMenuItem(name, "", [id, slot, name] {
					if (auto* m = sc::findModule<Scenes>(id)) m->renameScene(slot, name);
				}));
		}));
		menu->addChild(createSubmenuItem("Color", "", [id, slot](ui::Menu* sub) {
			auto* m = sc::findModule<Scenes>(id);
			if (!m)
				return;
			for (int i = 0; i < int(m->palette.size()); ++i) {
				const unsigned color = m->palette[i];
				auto* item = createMenuItem<SwatchItem>(Scenes::colorName(i, color), "          ", [id, slot, color] {
					if (auto* m = sc::findModule<Scenes>(id)) m->colorScene(slot, color);
				});
				item->color = color;
				sub->addChild(item);
			}
			sub->addChild(new ui::MenuSeparator);
			sub->addChild(createSubmenuItem("Own color", "", [id, slot](ui::Menu* editor) {
				if (auto* m = sc::findModule<Scenes>(id)) addColorEditor(editor, m, slot, -1);
			}, int(m->palette.size()) >= Scenes::maxColors));
			sub->addChild(createSubmenuItem("Edit palette", "", [id](ui::Menu* list) {
				auto* m = sc::findModule<Scenes>(id);
				if (!m)
					return;
				for (int i = 0; i < int(m->palette.size()); ++i)
					list->addChild(createSubmenuItem(Scenes::colorName(i, m->palette[i]), "", [id, i](ui::Menu* editor) {
						auto* m = sc::findModule<Scenes>(id);
						if (!m || i >= int(m->palette.size()))
							return;
						addColorEditor(editor, m, -1, i);
						if (i >= int(Scenes::cableColors.size()))
							editor->addChild(createMenuItem("Remove from palette", "", [id, i] {
								if (auto* m = sc::findModule<Scenes>(id)) m->removeColor(i);
							}));
					}));
			}));
			sub->addChild(createMenuItem("Reset pad to gray", "", [id, slot] {
				if (auto* m = sc::findModule<Scenes>(id)) m->colorScene(slot, Scenes::gray);
			}));
		}));
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("Copy scene to", "", [id, slot, pads = scenes()->padCount()](ui::Menu* sub) {
			for (int i = 0; i < pads; ++i)
				sub->addChild(createMenuItem("Pad " + std::to_string(i + 1), "", [id, slot, i] {
					if (auto* m = sc::findModule<Scenes>(id)) m->copyScene(slot, i);
				}, i == slot));
		}, !used()));
		menu->addChild(createMenuItem("Clear scene", "", [id, slot] {
			if (auto* m = sc::findModule<Scenes>(id)) m->clearScene(slot);
		}, !used()));
	}
};

struct SceneButton : app::Switch {
	std::function<std::string()> label;
	std::function<bool()> lit;

	SceneButton() { box.size = Vec(ScenePad::width, 21.f); }
	void face(NVGcontext* vg, NVGcolor fill, NVGcolor edge, NVGcolor ink) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, .5f, .5f, box.size.x - 1.f, box.size.y - 1.f, 3.5f);
		nvgFillColor(vg, fill);
		nvgFill(vg);
		nvgStrokeColor(vg, edge);
		nvgStrokeWidth(vg, .8f);
		nvgStroke(vg);
		drawText(vg, box.size.div(2.f), label ? label() : "", 8.8f, NVG_ALIGN_CENTER, ink, "Nunito-Bold.ttf");
	}
	void draw(const DrawArgs& args) override {
		face(args.vg, themed(0xd9d9d8, 0x2b2b2d), themed(0xa6a6a6, 0x48484b), panelInk());
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1 && lit && lit()) {
			auto inner = rgb(0xe5334b), outer = inner;
			inner.a = .55f;
			outer.a = 0.f;
			nvgBeginPath(args.vg);
			nvgRect(args.vg, -8.f, -8.f, box.size.x + 16.f, box.size.y + 16.f);
			nvgFillPaint(args.vg, nvgBoxGradient(args.vg, 0.f, 0.f, box.size.x, box.size.y, 4.f, 9.f, inner, outer));
			nvgFill(args.vg);
			face(args.vg, rgb(0xe5334b), rgb(0xff7384), rgb(0xffffff));
		}
		app::Switch::drawLayer(args, layer);
	}
};

// Shows what to do next. Click for the list of learned knobs.
struct SceneStatus : Choice {
	SceneStatus() { box.size = Vec(ScenePad::width, 21.f); }
};

struct LiveCaption : Caption {
	std::function<std::string()> source;
	using Caption::Caption;
	void step() override {
		text = source();
		Caption::step();
	}
};

// Moves the light between the pads of one panel.
struct PadLights {
	std::vector<ScenePad*> pads;
	int shown = -1, previous = -1;
	double lastFrame = -1.;

	void step(const Scenes* m) {
		const double now = APP->window->getFrameTime();
		const float elapsed = lastFrame < 0. ? 1.f : clamp(float(now - lastFrame), 0.f, .2f);
		lastFrame = now;
		const int active = m ? m->activeScene.load(std::memory_order_relaxed) : -1;
		if (active != shown) {
			previous = shown;
			shown = active;
		}
		const float progress = m ? m->progress.load(std::memory_order_relaxed) : 1.f;
		for (auto* pad : pads) {
			// During a fade the light travels with the picture.
			const float target = pad->scene == active ? std::max(.25f, progress) : pad->scene == previous ? 1.f - progress : 0.f;
			pad->light += (target - pad->light) * (1.f - std::exp(-elapsed / .05f));
		}
	}
};

// While the mouse rests on a pad, the knobs it would move show where they are going. Lives above
// the rack, so it stays bright in a dark room and reaches knobs in any module.
struct ScenePreview : widget::TransparentWidget {
	Scenes* host = nullptr;
	int scene = -1;
	float strength = 0.f;

	static std::string valueText(engine::ParamQuantity* quantity, float value) {
		if (auto* choice = dynamic_cast<engine::SwitchQuantity*>(quantity)) {
			const int index = int(std::floor(value - choice->minValue));
			if (index >= 0 && index < int(choice->labels.size()))
				return choice->labels[index];
		}
		const float base = quantity->displayBase;
		if (base < 0.f && base != -1.f && value > 0.f)
			value = std::log(value) / std::log(-base);
		else if (base > 0.f)
			value = std::pow(base, value);
		value = value * quantity->displayMultiplier + quantity->displayOffset;
		if (std::abs(value) < 5e-4f)
			value = 0.f;
		const auto unit = string::trim(quantity->getUnit());
		return string::f(std::abs(value) >= 100.f ? "%.0f" : "%.3g", value) + (unit == "%" || unit == "°" ? unit : "");
	}

	static float textWidth(NVGcontext* vg, const std::string& text, float size) {
		const auto font = APP->window->loadFont(asset::system("res/fonts/Nunito-Bold.ttf"));
		nvgFontFaceId(vg, (font ? font : APP->window->uiFont)->handle);
		nvgFontSize(vg, size);
		return nvgTextBounds(vg, 0.f, 0.f, text.c_str(), nullptr, nullptr);
	}

	std::vector<math::Rect> chipBounds;

	void chip(NVGcontext* vg, Vec center, const std::string& text, NVGcolor tone, float size, float minimum) {
		const float height = std::max(size * 1.75f, minimum), width = std::max(height, textWidth(vg, text, size) + size * 1.1f);
		// Blend+ stacks route buttons directly under mute and solo. Keep each
		// value on its strip and point back to the control when it has to move.
		const Vec target = center;
		const Vec half(width / 2.f + 1.f, height / 2.f + 1.f);
		const auto view = APP->scene->rackScroll->box;
		auto bounds = [&](Vec p) { return math::Rect(p.minus(half), half.mult(2.f)); };
		auto fits = [&](Vec p) {
			const auto box = bounds(p);
			return view.contains(box) && std::none_of(chipBounds.begin(), chipBounds.end(),
				[&](const math::Rect& used) { return used.intersects(box); });
		};
		for (int row = 1; !fits(center) && row <= 6; ++row) {
			const Vec offset(0.f, row * (height + 3.f));
			if (fits(target.plus(offset)))
				center = target.plus(offset);
			else if (fits(target.minus(offset)))
				center = target.minus(offset);
		}
		chipBounds.push_back(bounds(center));
		if (center.y != target.y) {
			nvgBeginPath(vg);
			nvgMoveTo(vg, target.x, target.y);
			nvgLineTo(vg, center.x, center.y);
			nvgStrokeColor(vg, tone);
			nvgStrokeWidth(vg, 1.5f);
			nvgStroke(vg);
		}
		const Vec at = center.minus(Vec(width / 2.f, height / 2.f));
		nvgBeginPath(vg);
		nvgRect(vg, at.x - 10.f, at.y - 8.f, width + 20.f, height + 22.f);
		nvgFillPaint(vg, nvgBoxGradient(vg, at.x, at.y + 3.f, width, height, height / 2.f, 9.f, nvgRGBA(0, 0, 0, 130), nvgRGBA(0, 0, 0, 0)));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, at.x, at.y, width, height, height / 2.f);
		nvgFillColor(vg, tone);
		nvgFill(vg);
		drawText(vg, center, text, size, NVG_ALIGN_CENTER, rgb(0x000000), "Nunito-Bold.ttf");
	}

	// Some controls are plain buttons without a ParamWidget.
	static widget::Widget* findControl(app::ModuleWidget* owner, int param, float value) {
		if (auto* knob = owner->getParam(param))
			return knob;
		for (auto* child : owner->children)
			if (auto* button = dynamic_cast<RoundAction*>(child))
				if (button->paramId == param && (button->paramValue < 0.f || button->paramValue == value))
					return button;
		return nullptr;
	}

	void knob(NVGcontext* vg, widget::Widget* widget, engine::ParamQuantity* quantity, float now, float next, float value, NVGcolor tone) {
		const float zoom = widget->getRelativeZoom(parent);
		const Vec center = widget->getRelativeOffset(widget->box.size.div(2.f), parent);
		const bool moves = now != next, round = widget->box.size.y < widget->box.size.x * 1.5f && dynamic_cast<app::Knob*>(widget);
		// Rows are 27 px apart. Stay on the knob's own ring so stacked knobs do not collide.
		const float radius = (widget->box.size.x / 2.f - 1.6f) * zoom;
		auto faint = tone, clear = tone;
		faint.a = moves ? .35f : .5f;
		clear.a = 0.f;
		const auto outline = [&](float grow) {
			nvgBeginPath(vg);
			if (round)
				nvgCircle(vg, center.x, center.y, radius + grow);
			else {
				const Vec half = widget->box.size.mult(zoom / 2.f).plus(Vec(1.5f * zoom + grow, 1.5f * zoom + grow));
				nvgRoundedRect(vg, center.x - half.x, center.y - half.y, half.x * 2.f, half.y * 2.f, 5.f * zoom);
			}
		};
		if (moves && round) {
			auto glow = tone;
			glow.a = .38f;
			nvgBeginPath(vg);
			nvgCircle(vg, center.x, center.y, radius * 1.45f);
			nvgFillPaint(vg, nvgRadialGradient(vg, center.x, center.y, radius * .8f, radius * 1.45f, glow, clear));
			nvgFill(vg);
		}
		outline(0.f);
		nvgStrokeColor(vg, moves && !round ? tone : faint);
		nvgStrokeWidth(vg, (moves ? 2.4f : 1.6f) * zoom);
		nvgStroke(vg);
		if (!moves)
			return;
		if (round) {
			const auto angle = [](float amount) { return 3.14159265f * (.75f + 1.5f * amount); };
			nvgBeginPath(vg);
			nvgArc(vg, center.x, center.y, radius, angle(now), angle(next), next > now ? NVG_CW : NVG_CCW);
			nvgStrokeColor(vg, tone);
			nvgStrokeWidth(vg, 3.f * zoom);
			nvgLineCap(vg, NVG_ROUND);
			nvgStroke(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, center.x + std::cos(angle(next)) * radius, center.y + std::sin(angle(next)) * radius, 3.f * zoom);
			nvgFillColor(vg, tone);
			nvgFill(vg);
			nvgStrokeColor(vg, rgb(0x101012));
			nvgStrokeWidth(vg, zoom);
			nvgStroke(vg);
			nvgLineCap(vg, NVG_BUTT);
		}
		Vec at = center;
		if (!round && dynamic_cast<app::Knob*>(widget)) // A fader. Float at the target height.
			at.y += (.5f - next) * (widget->box.size.y - 14.f) * zoom;
		chip(vg, at, valueText(quantity, value), tone, clamp(8.6f * zoom, 9.f, 17.f), round ? 17.f * zoom : 0.f);
	}

	void draw(const DrawArgs& args) override {
		if (!host || scene < 0 || strength < .01f)
			return;
		chipBounds.clear();
		auto* vg = args.vg;
		unsigned color = host->colors[scene];
		const auto raw = rgb(color);
		if (.3f * raw.r + .59f * raw.g + .11f * raw.b < .4f)
			color = PadArt::mix(color, 0xffffff, .45f);
		const auto tone = rgb(color);
		const math::Rect view = APP->scene->rackScroll->box.shrink(Vec(26.f, 26.f));
		std::map<app::ModuleWidget*, Vec> outside;
		std::map<app::ModuleWidget*, int> listed;
		nvgSave(vg);
		nvgGlobalAlpha(vg, strength);
		for (int i = 0; i < Scenes::maxTargets; ++i) {
			const float value = host->stored[scene].values[i].load(std::memory_order_relaxed);
			auto* owner = std::isfinite(value) && host->linked(i) ? APP->scene->rack->getModule(host->handles[i].moduleId) : nullptr;
			const int param = host->handles[i].paramId;
			auto* quantity = owner ? owner->module->getParamQuantity(param) : nullptr;
			auto* widget = owner ? findControl(owner, param, value) : nullptr;
			if (!quantity || quantity->maxValue == quantity->minValue)
				continue;
			const Vec center = widget ? widget->getRelativeOffset(widget->box.size.div(2.f), parent)
				: owner->getRelativeOffset(Vec(owner->box.size.x / 2.f, 52.f + 19.f * listed[owner]), parent);
			const float current = host->linked(i)->getValue();
			if (!view.contains(center)) {
				if (current != value)
					outside.emplace(owner, center);
				continue;
			}
			if (!widget) {
				// A menu choice has no place on the panel. Name it below the header.
				if (current == value)
					continue;
				++listed[owner];
				chip(vg, center, quantity->getLabel() + "  " + valueText(quantity, value), tone, clamp(8.6f * owner->getRelativeZoom(parent), 9.f, 17.f), 0.f);
				continue;
			}
			const auto scaled = [&](float v) { return clamp((v - quantity->minValue) / (quantity->maxValue - quantity->minValue), 0.f, 1.f); };
			knob(vg, widget, quantity, scaled(current), scaled(value), value, tone);
		}
		for (const auto& entry : outside) {
			// Point toward modules beyond the edge of the window.
			const std::string label = entry.first->model ? entry.first->model->name : "Module";
			const float half = textWidth(vg, label, 12.f) / 2.f + 10.f;
			const Vec wanted = entry.second;
			const Vec at(clamp(wanted.x, view.pos.x + half, view.pos.x + view.size.x - half), clamp(wanted.y, view.pos.y, view.pos.y + view.size.y));
			chip(vg, at, label, tone, 12.f, 0.f);
			const Vec way = wanted.minus(at).normalize();
			const Vec tip = at.plus(Vec(way.x * (half + 11.f), way.y * 20.f)), side(-way.y * 5.f, way.x * 5.f), back = tip.minus(way.mult(8.f));
			nvgBeginPath(vg);
			nvgMoveTo(vg, tip.x, tip.y);
			nvgLineTo(vg, back.x + side.x, back.y + side.y);
			nvgLineTo(vg, back.x - side.x, back.y - side.y);
			nvgClosePath(vg);
			nvgFillColor(vg, tone);
			nvgFill(vg);
		}
		nvgRestore(vg);
	}
};

struct ScenesPanel : Panel {
	static constexpr float padTop = 48.f, padPitchX = 71.f, padPitchY = 73.f;
	static constexpr float buttonY = 194.f, mixTop = 220.f, mixHeight = 61.f;
	PadLights lights;

	std::map<int64_t, std::vector<float>> watched;
	app::ParamWidget* foreign = nullptr;
	std::vector<std::pair<int64_t, int>> asking;
	WeakPtr<ScenePreview> preview;
	double restingSince = -1.;
	std::string message;
	double messageUntil = 0.;

	Scenes* scenes() const { return static_cast<Scenes*>(module); }

	explicit ScenesPanel(Scenes* m) : Panel(m, 20, "Scenes") {
		for (int i = 0; i < scenes::count; ++i) {
			auto* pad = createParam<ScenePad>(Vec(inset + padPitchX * (i % 4), padTop + padPitchY * (i / 4)), m, Scenes::PAD + i);
			pad->scene = i;
			pad->light = !m && i == 2 ? 1.f : 0.f;
			lights.pads.push_back(pad);
			addParam(pad);
		}
		const auto button = [&](int column, int param) {
			auto* result = createParam<SceneButton>(Vec(inset + padPitchX * column, buttonY), m, param);
			addParam(result);
			return result;
		};
		auto* store = button(0, Scenes::STORE);
		store->momentary = true;
		store->label = [m] { return m && m->storing.load() ? "CANCEL" : "STORE"; };
		store->lit = [m] { return m && m->storing.load(); };
		auto* learn = button(1, Scenes::LEARN);
		learn->label = [] { return "LEARN"; };
		learn->lit = [m] { return m && m->params[Scenes::LEARN].getValue() > .5f; };
		auto* grid = button(2, Scenes::GRID);
		grid->label = [m] {
			static constexpr const char* names[] = {"NOW", "BEAT", "BAR"};
			return std::string("GRID  ") + names[m ? clamp(int(m->params[Scenes::GRID].getValue()), 0, 2) : 2];
		};
		auto* status = createWidget<SceneStatus>(Vec(inset + padPitchX * 3, buttonY));
		status->label = [this] { return statusText(); };
		status->open = [this] { if (module) openTargets(); };
		addChild(status);

		const float knobY = mixTop + 24.f, wordY = mixTop + 50.f;
		addChild(new Section({Vec(inset, mixTop), Vec(56.f, mixHeight)}, Section::Controls));
		addParam(createParamCentered<CvKnob>(Vec(inset + 28.f, knobY), m, Scenes::FADE));
		auto* fade = new LiveCaption(Vec(inset + 28.f, wordY), "FADE");
		fade->source = [m]() -> std::string {
			const float value = m ? m->params[Scenes::FADE].getValue() : 0.f;
			if (value <= 0.f)
				return m ? "CUT" : "FADE";
			const bool beats = m->inputs[Scenes::CLOCK_IN].isConnected();
			return string::f(value < 10.f ? "%.1f %s" : "%.0f %s", value, beats ? "BEATS" : "SEC");
		};
		addChild(fade);
		addChild(new Caption(Vec(inset + 28.f, mixTop + 5.5f), "FADE"));
		for (int i = 0; i < Scenes::reacts; ++i) {
			const float left = inset + 61.f + 110.f * i;
			const std::string letter(1, char('A' + i));
			addChild(new Section({Vec(left, mixTop), Vec(105.f, mixHeight)}, Section::InputArea));
			addChild(new Section({Vec(left + 71.f, mixTop), Vec(34.f, mixHeight)}, Section::OutputArea));
			addInput(createInputCentered<CvPort>(Vec(left + 18.f, knobY), m, Scenes::REACT_IN + i));
			addParam(createParamCentered<CvKnob>(Vec(left + 52.f, knobY), m, Scenes::REACT + i));
			addOutput(createOutputCentered<CvPort>(Vec(left + 88.f, knobY), m, Scenes::REACT_OUT + i));
			addChild(new Caption(Vec(left + 18.f, wordY), letter + " IN"));
			addChild(new Caption(Vec(left + 52.f, wordY), "REACT"));
			addChild(new Caption(Vec(left + 88.f, wordY), letter, NVG_ALIGN_CENTER, true));
		}

		inputSection(5);
		signalIn(Scenes::SCENE_IN, 0, "SCENE");
		signalIn(Scenes::NEXT_IN, 1, "NEXT");
		signalIn(Scenes::CLOCK_IN, 2, "CLOCK");
		signalIn(Scenes::RST_IN, 3, "RST");
		signalIn(Scenes::PADS_IN, 4, "PADS");
		outputSection(3);
		signalOut(Scenes::PADS_OUT, 0, 3, "PADS");
		signalOut(Scenes::SCENE_OUT, 1, 3, "SCENE");
		signalOut(Scenes::CHANGE_OUT, 2, 3, "CHG");
	}

	~ScenesPanel() override {
		if (preview) {
			preview->host = nullptr;
			preview->requestDelete();
		}
	}

	void previewHoveredPad() {
		auto* pad = dynamic_cast<ScenePad*>(APP->event->getHoveredWidget());
		const double now = APP->window->getFrameTime();
		const bool wanted = pad && pad->scenes() == scenes() && scenes()->available(pad->scene) && !scenes()->storing.load();
		if (!wanted)
			restingSince = -1.;
		else if (restingSince < 0.)
			restingSince = now;
		// A short rest keeps the rack calm while playing the pads.
		const bool visible = wanted && now - restingSince > .18;
		if (visible && !preview) {
			auto* overlay = new ScenePreview;
			overlay->host = scenes();
			APP->scene->addChildAbove(overlay, APP->scene->rackScroll);
			preview = overlay;
		}
		if (!preview)
			return;
		if (visible)
			preview->scene = pad->scene;
		preview->box.size = APP->scene->box.size;
		preview->strength += ((visible ? 1.f : 0.f) - preview->strength) * .3f;
	}

	int learnedCount() const {
		return std::count_if(scenes()->handles.begin(), scenes()->handles.end(), [](const auto& handle) { return handle.moduleId >= 0; });
	}
	std::string statusText() const {
		if (!module)
			return "12 KNOBS";
		if (system::getTime() < messageUntil)
			return message;
		if (scenes()->storing.load())
			return "PICK A PAD";
		const int count = learnedCount();
		if (scenes()->params[Scenes::LEARN].getValue() > .5f)
			return count ? string::f("TURN  %d", count) : "TURN KNOBS";
		return count == 1 ? "1 KNOB" : string::f("%d KNOBS", count);
	}
	void say(std::string text) {
		message = std::move(text);
		messageUntil = system::getTime() + 1.8;
	}

	static std::string targetName(const engine::ParamHandle& handle) {
		if (!handle.module)
			return "Missing module";
		auto* quantity = handle.module->getParamQuantity(handle.paramId);
		return (handle.module->model ? handle.module->model->name : "Module") + "  ·  " + (quantity ? quantity->getLabel() : "Knob");
	}

	void openTargets() {
		auto* menu = createMenu();
		const int64_t id = module->id;
		const int count = learnedCount();
		menu->addChild(createMenuLabel(count ? "Learned knobs. Click one to forget it" : "No knobs yet. Press LEARN and turn some"));
		for (int i = 0; i < Scenes::maxTargets; ++i) {
			if (scenes()->handles[i].moduleId < 0)
				continue;
			menu->addChild(createMenuItem(targetName(scenes()->handles[i]), "Forget", [id, i] {
				if (auto* m = sc::findModule<Scenes>(id)) m->forget(i);
			}));
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		auto* m = scenes();
		const int64_t id = m->id;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("SCENE input", m->sections ? "Score sections" : m->steps == 16 ? "Sixteen steps" : "Eight steps", [id](ui::Menu* sub) {
			for (int count : {8, 16})
				sub->addChild(createCheckMenuItem(count == 8 ? "Eight steps (Drift, Scenes)" : "Sixteen steps", "",
					[id, count] {
						auto* t = sc::findModule<Scenes>(id);
						return t && !t->sections && t->steps == count;
					},
					[id, count] {
						if (auto* t = sc::findModule<Scenes>(id)) { t->sections = 0; t->steps = count; }
					}));
			sub->addChild(createMenuLabel("Score current-section"));
			for (int n = 2; n <= 16; ++n)
				sub->addChild(createCheckMenuItem(string::f("%d sections", n), "",
					[id, n] {
						auto* t = sc::findModule<Scenes>(id);
						return t && t->sections == n;
					},
					[id, n] {
						if (auto* t = sc::findModule<Scenes>(id)) t->sections = n;
					}));
		}));
	}

	// Watches values instead of clicks. That covers knobs, faders, buttons and menus alike, and the
	// Influence ring does not count.
	void learnMoved() {
		auto* m = scenes();
		if (m->params[Scenes::LEARN].getValue() < .5f) {
			watched.clear();
			foreign = nullptr;
			return;
		}
		auto* rack = APP->scene->rack;
		if (watched.empty())
			rack->setTouchedParam(nullptr);
		auto* touched = rack->getTouchedParam();
		if (touched && touched != foreign && touched->module && !dynamic_cast<StyledModule*>(touched->module))
			say("NOT VIDEO");
		foreign = touched;

		struct Move { app::ModuleWidget* owner; int param; float before; };
		std::vector<Move> moves;
		for (auto* owner : rack->getModules()) {
			auto* source = dynamic_cast<StyledModule*>(owner->module);
			if (!source || dynamic_cast<Scenes*>(source) || dynamic_cast<ScenesPads*>(source))
				continue;
			auto& known = watched[source->id];
			const bool first = known.size() != source->params.size();
			known.resize(source->params.size());
			for (size_t i = 0; i < known.size(); ++i) {
				const float value = source->params[i].getValue();
				if (!first && value != known[i])
					moves.push_back({owner, int(i), known[i]});
				known[i] = value;
			}
		}
		// A preset or Initialize moves many at once. Learning those would only fill the list.
		if (moves.size() > 6)
			return say("ONE BY ONE");
		for (const auto& move : moves) {
			auto* widget = move.owner->getParam(move.param);
			auto* button = dynamic_cast<app::Switch*>(widget);
			if (button && button->momentary)
				continue;
			switch (m->learn(move.owner->module->id, move.param, move.before)) {
				case Scenes::Learned::Added: {
					say("LEARNED");
					auto* video = dynamic_cast<CvParamWidget*>(widget);
					if (video && video->modulation && video->modulation->connected.load() && !video->modulation->additive.load())
						asking.push_back({move.owner->module->id, move.param});
					break;
				}
				// MIDI-Map may be moving its own knobs meanwhile.
				case Scenes::Learned::Taken: if (widget && widget == touched) say("IN USE"); break;
				case Scenes::Learned::Full: say("64 IS FULL"); break;
				case Scenes::Learned::Refused: if (widget && widget == touched) say("NOT VIDEO"); break;
				case Scenes::Learned::Already: break;
			}
		}
	}

	// "CV sets value" ignores the knob, so a scene would change nothing.
	void askAboutCables() {
		if (asking.empty() || APP->event->getDraggedWidget())
			return;
		const auto target = asking.front();
		asking.erase(asking.begin());
		const auto find = [target]() -> CvControl* {
			auto* panel = APP->scene->rack->getModule(target.first);
			auto* knob = panel ? dynamic_cast<CvParamWidget*>(panel->getParam(target.second)) : nullptr;
			return knob ? knob->modulation : nullptr;
		};
		auto* panel = APP->scene->rack->getModule(target.first);
		if (!find() || !panel->module)
			return;
		auto* menu = createMenu();
		auto* pq = panel->module->getParamQuantity(target.second);
		menu->addChild(createMenuLabel((pq ? pq->getLabel() : "Knob") + " is set by a cable"));
		menu->addChild(createMenuLabel("Scenes can only move it if the cable adds to the knob."));
		menu->addChild(createMenuItem("Add cable to knob", "Recommended", [find] {
			if (auto* control = find()) control->additive.store(true, std::memory_order_relaxed);
		}));
		menu->addChild(createMenuItem("Leave as it is", "", [] {}));
	}

	void step() override {
		if (module) {
			scenes()->serviceStore();
			lights.step(scenes());
			previewHoveredPad();
			learnMoved();
			askAboutCables();
		}
		Panel::step();
	}
};

struct ScenesPadsPanel : Panel {
	static constexpr float top = ScenesPanel::padTop + 2.f;
	PadLights lights;

	ScenesPadsPanel(ScenesPads* m, int hp, const char* name, int count, int columns, float left) : Panel(m, hp, name) {
		for (int i = 0; i < count; ++i) {
			auto* pad = createParam<ScenePad>(Vec(left + ScenesPanel::padPitchX * (i % columns),
				top + ScenesPanel::padPitchY * (i / columns)), m, i);
			pad->scene = scenes::count + i;
			lights.pads.push_back(pad);
			addParam(pad);
		}
	}
	void step() override {
		if (module) {
			const int first = firstPad(module);
			for (int i = 0; i < int(lights.pads.size()); ++i) {
				if (lights.pads[i]->scene == first + i)
					continue;
				lights.pads[i]->scene = first + i;
				module->getParamQuantity(i)->name = "SCENE " + std::to_string(first + i + 1);
			}
			lights.step(scenesHost(module));
		}
		Panel::step();
	}
	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		if (!module || scenesHost(module))
			return;
		const float center = box.size.x / 2.f, y = top + 2.f * ScenesPanel::padPitchY - 9.f;
		sc::ui::drawDisplayGlass(args.vg, center - 66.f, y - 18.f, 132.f, 36.f);
		drawText(args.vg, Vec(center, y - 6.f), "PLACE ME RIGHT", 10.f, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
		drawText(args.vg, Vec(center, y + 7.f), "OF SCENES", 10.f, NVG_ALIGN_CENTER, brandRed(true), "ShareTechMono-Regular.ttf");
	}
};

struct ScenesPlusPanel : ScenesPadsPanel {
	explicit ScenesPlusPanel(ScenesPlus* m) : ScenesPadsPanel(m, 12, "Scenes + 8", 8, 2, 23.f) {}
};

struct ScenesPlus16Panel : ScenesPadsPanel {
	explicit ScenesPlus16Panel(ScenesPlus16* m) : ScenesPadsPanel(m, 24, "Scenes + 16", 16, 4, inset) {
		const float left = inset + 4.f * ScenesPanel::padPitchX + 4.f, width = box.size.x - inset - left, x = left + width / 2.f;
		addChild(new Section({Vec(left, top), Vec(width, 56.f)}, Section::InputArea));
		addInput(createInputCentered<CvPort>(Vec(x, top + 22.f), m, 0));
		addChild(new Caption(Vec(x, top + 45.f), "PADS"));
		const float low = top + 3.f * ScenesPanel::padPitchY;
		addChild(new Section({Vec(left, low), Vec(width, 56.f)}, Section::OutputArea));
		addOutput(createOutputCentered<CvPort>(Vec(x, low + 22.f), m, 0));
		addChild(new Caption(Vec(x, low + 45.f), "PADS", NVG_ALIGN_CENTER, true));
	}
};

} // namespace video
