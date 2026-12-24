#pragma once

#include "text_cue_parser.hpp"
#include <osdialog.h>
#include <mutex>

namespace video {

// 12 HP left-expander for VectorText: loads .lrc / .srt (or plain text) cues,
// drives VectorText lines by project time (Sync) or triggers (Trig), and outputs
// a change pulse (TRIG), normalized cue progress (PROG) and active gate (ACTIVE).
struct TextCue : StyledModule {
	enum ParamIds {
		OFFSET,
		OFFSET_CV,
		MODE_PARAM,
		NUM_PARAMS
	};
	enum InputIds {
		OFFSET_IN,
		NEXT_IN,
		PREV_IN,
		RST_IN,
		NUM_INPUTS
	};
	enum OutputIds {
		TRIG_OUT,
		PROG_OUT,
		ACTIVE_OUT,
		NUM_OUTPUTS
	};

	std::shared_ptr<const textcue::CueDoc> doc = std::make_shared<textcue::CueDoc>();
	std::mutex docMutex;
	std::string runtimePath; // Session-only; never serialized into .vcv patches.
	std::string statusError;

	std::atomic<uint64_t> docRevision{1};
	std::atomic<int> cueCount{0};
	std::atomic<bool> docHasTimestamps{false};
	std::atomic<bool> linked{false};
	std::atomic<bool> offsetConnected{false};
	std::atomic<float> offsetVolts{0.f};

	// Trigger-mode state (written on audio thread or UI button actions via pending flags)
	sc::SchmittGate nextGate, prevGate, rstGate;
	std::atomic<int> trigIndex{0};
	std::atomic<int> pendingNext{0}, pendingPrev{0}, pendingRst{0};
	std::atomic<int> lastShownIndex{-1};
	std::atomic<float> lastProgress{0.f};
	std::atomic<bool> lastActive{false};
	std::atomic<double> lastRenderWallTime{-1.0};
	std::atomic<int> liveTrigFlag{0};
	std::atomic<float> trigFlash{0.f};
	dsp::PulseGenerator trigPulse;
	float trigFlashLevel = 0.f;
	TimedValue<float> offsetTimed{0.f};
	TimedValue<int> trigIndexTimed{0};
	int prevLastShown = -1;

	TextCue() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, 0);
		configParam(OFFSET, -10.f, 10.f, 0.f, "Time offset", " s");
		configParam(OFFSET_CV, -1.f, 1.f, 0.f, "Time offset CV influence", "%", 0.f, 100.f);
		configSwitch(MODE_PARAM, 0.f, 1.f, 0.f, "Advance mode", {"Sync", "Trigger"});
		configInput(OFFSET_IN, "Time offset CV");
		configInput(NEXT_IN, "Next cue trigger");
		configInput(PREV_IN, "Previous cue trigger");
		configInput(RST_IN, "Reset cue trigger");
		configOutput(TRIG_OUT, "Cue change trigger");
		configOutput(PROG_OUT, "Cue progress (0-10 V)");
		configOutput(ACTIVE_OUT, "Active cue gate");
	}

	std::shared_ptr<const textcue::CueDoc> getDoc() {
		std::lock_guard<std::mutex> lock(docMutex);
		return doc;
	}

	void setDoc(const textcue::CueDoc& next) {
		auto snap = std::make_shared<textcue::CueDoc>(next);
		{
			std::lock_guard<std::mutex> lock(docMutex);
			doc = std::move(snap);
		}
		cueCount.store(int(next.items.size()), std::memory_order_relaxed);
		docHasTimestamps.store(next.hasTimestamps, std::memory_order_relaxed);
		trigIndex.store(next.items.empty() ? -1 : 0, std::memory_order_relaxed);
		lastShownIndex.store(-1, std::memory_order_relaxed);
		docRevision.fetch_add(1, std::memory_order_relaxed);
		++*takeRevision;
	}

	void editDoc(const textcue::CueDoc& next) {
		textcue::CueDoc before = *getDoc();
		if (before == next) return;
		setDoc(next);
		sc::pushPropertyAction<TextCue, textcue::CueDoc>(this, "Edit text cues", before, next,
			[](TextCue* m, const textcue::CueDoc& d) { m->setDoc(d); });
	}

	std::string getRuntimePath() {
		std::lock_guard<std::mutex> lock(docMutex);
		return runtimePath;
	}
	void setRuntimePath(const std::string& p) {
		std::lock_guard<std::mutex> lock(docMutex);
		runtimePath = p;
	}
	std::string getError() {
		std::lock_guard<std::mutex> lock(docMutex);
		return statusError;
	}
	void setError(const std::string& e) {
		std::lock_guard<std::mutex> lock(docMutex);
		statusError = e;
	}

	bool syncMode() {
		return params[MODE_PARAM].getValue() < .5f && docHasTimestamps.load(std::memory_order_relaxed);
	}

	float offsetSeconds() {
		const float base = params[OFFSET].getValue();
		const float cv = clamp(offsetVolts.load(std::memory_order_relaxed) * .1f, -1.f, 1.f);
		const float inf = params[OFFSET_CV].getValue();
		return clamp(base + cv * inf * 10.f, -10.f, 10.f);
	}

	sc::ui::CvKnobVisualState offsetVisual() {
		sc::ui::CvKnobVisualState s;
		s.baseNorm = (params[OFFSET].getValue() + 10.f) / 20.f;
		const auto range = sc::ui::evaluateCvModulation(s.baseNorm, params[OFFSET_CV].getValue(),
			offsetVolts.load(std::memory_order_relaxed), -10, 10, false);
		s.cvConnected = offsetConnected.load(std::memory_order_relaxed);
		s.spanLow = range.spanLow;
		s.spanHigh = range.spanHigh;
		s.liveNorm = range.liveNorm;
		return s;
	}

	void onExpanderChange(const ExpanderChangeEvent& e) override {
		StyledModule::onExpanderChange(e);
		if (e.side == 1) routingChanged();
	}

	void stepCue(int delta) {
		const int n = cueCount.load(std::memory_order_relaxed);
		if (n <= 0) {
			trigIndex.store(-1, std::memory_order_relaxed);
			return;
		}
		int cur = trigIndex.load(std::memory_order_relaxed);
		if (cur < 0) cur = 0;
		cur = (cur + delta) % n;
		if (cur < 0) cur += n;
		trigIndex.store(cur, std::memory_order_relaxed);
		liveTrigFlag.store(1, std::memory_order_relaxed);
	}

	void resetCue() {
		const int n = cueCount.load(std::memory_order_relaxed);
		trigIndex.store(n > 0 ? 0 : -1, std::memory_order_relaxed);
		liveTrigFlag.store(1, std::memory_order_relaxed);
	}

	void processBypass(const ProcessArgs& args) override {
		linked.store(false, std::memory_order_relaxed);
		trigFlashLevel = 0.f;
		trigFlash.store(0.f, std::memory_order_relaxed);
		outputs[TRIG_OUT].setVoltage(0.f);
		outputs[PROG_OUT].setVoltage(0.f);
		outputs[ACTIVE_OUT].setVoltage(0.f);
		StyledModule::processBypass(args);
	}

	void process(const ProcessArgs& args) override {
		const bool capture = args.frame % CaptureClock::stride == 0 && CaptureClock::readers.load();
		const bool patchedOff = inputs[OFFSET_IN].isConnected();
		const float offV = patchedOff ? inputs[OFFSET_IN].getVoltage() : 0.f;
		offsetConnected.store(patchedOff, std::memory_order_relaxed);
		offsetVolts.store(offV, std::memory_order_relaxed);
		offsetTimed.store(offV, std::memory_order_relaxed);
		if (capture) offsetTimed.sampleAt(args.frame);

		const bool isDocked = rightExpander.module && rightExpander.module->model &&
			rightExpander.module->model->plugin == pluginInstance &&
			rightExpander.module->model->slug == "VectorText";
		linked.store(isDocked, std::memory_order_relaxed);

		if (nextGate.process(inputs[NEXT_IN].getNormalVoltage(0.f)))
			pendingNext.fetch_add(1, std::memory_order_relaxed);
		if (prevGate.process(inputs[PREV_IN].getNormalVoltage(0.f)))
			pendingPrev.fetch_add(1, std::memory_order_relaxed);
		if (rstGate.process(inputs[RST_IN].getNormalVoltage(0.f)))
			pendingRst.fetch_add(1, std::memory_order_relaxed);

		if (pendingRst.exchange(0, std::memory_order_relaxed) > 0) resetCue();
		const int dn = pendingNext.exchange(0, std::memory_order_relaxed);
		const int dp = pendingPrev.exchange(0, std::memory_order_relaxed);
		if (dn != dp) stepCue(dn - dp);

		const int curIdx = trigIndex.load(std::memory_order_relaxed);
		trigIndexTimed.store(curIdx, std::memory_order_relaxed);
		if (capture) trigIndexTimed.sampleAt(args.frame);

		if (syncMode()) {
			liveTrigFlag.store(0, std::memory_order_relaxed);
			const int shown = lastShownIndex.load(std::memory_order_relaxed);
			if (shown != prevLastShown) {
				prevLastShown = shown;
				if (shown >= 0) {
					trigPulse.trigger(0.01f);
					trigFlashLevel = 1.f;
				}
			}
			outputs[PROG_OUT].setVoltage(lastProgress.load(std::memory_order_relaxed) * 10.f);
			outputs[ACTIVE_OUT].setVoltage(lastActive.load(std::memory_order_relaxed) ? 10.f : 0.f);
		} else {
			if (liveTrigFlag.exchange(0, std::memory_order_relaxed) > 0) {
				trigPulse.trigger(0.01f);
				trigFlashLevel = 1.f;
			}
			const bool hasCue = curIdx >= 0 && cueCount.load(std::memory_order_relaxed) > 0;
			outputs[PROG_OUT].setVoltage(0.f);
			outputs[ACTIVE_OUT].setVoltage(hasCue ? 10.f : 0.f);
		}
		if (trigFlashLevel > 0.f) {
			trigFlashLevel = std::max(0.f, trigFlashLevel - args.sampleTime * 4.5f);
		}
		trigFlash.store(trigFlashLevel, std::memory_order_relaxed);
		outputs[TRIG_OUT].setVoltage(trigPulse.process(args.sampleTime) ? 10.f : 0.f);
	}

	// Resolves the active cue line for VectorTextState.
	struct ResolvedCue {
		bool active = false;
		uint64_t rev = 0;
		int index = -1;
		std::string text;
	};

	ResolvedCue resolveForRender(double projectTime, bool fromRender = true) {
		if (fromRender && APP && APP->window)
			lastRenderWallTime.store(APP->window->getFrameTime(), std::memory_order_relaxed);
		auto snap = getDoc();
		const uint64_t rev = docRevision.load(std::memory_order_relaxed);
		if (!snap || snap->items.empty()) {
			lastShownIndex.store(-1, std::memory_order_relaxed);
			lastProgress.store(0.f, std::memory_order_relaxed);
			lastActive.store(false, std::memory_order_relaxed);
			return {true, rev, -1, ""};
		}
		if (syncMode()) {
			const auto look = textcue::cueAtTime(*snap, projectTime, double(offsetSeconds()));
			lastShownIndex.store(look.index, std::memory_order_relaxed);
			lastProgress.store(float(look.progress), std::memory_order_relaxed);
			lastActive.store(look.active, std::memory_order_relaxed);
			return {true, rev, look.index, look.text ? *look.text : ""};
		}
		const int idx = clamp(trigIndex.load(std::memory_order_relaxed), 0, int(snap->items.size()) - 1);
		lastShownIndex.store(idx, std::memory_order_relaxed);
		lastProgress.store(0.f, std::memory_order_relaxed);
		const std::string& txt = snap->items[size_t(idx)].text;
		lastActive.store(!txt.empty(), std::memory_order_relaxed);
		return {true, rev, idx, txt};
	}

	json_t* dataToJson() override {
		auto* data = sc::ModuleBase::dataToJson();
		auto snap = getDoc();
		if (snap) {
			json_object_set_new(data, "name", json_string(snap->name.c_str()));
			json_object_set_new(data, "format", json_integer(int(snap->format)));
			json_object_set_new(data, "hasTimestamps", json_boolean(snap->hasTimestamps));
			auto* arr = json_array();
			for (const auto& item : snap->items) {
				json_array_append_new(arr, json_pack("{s:f,s:f,s:s}",
					"s", item.startSec, "e", item.endSec, "t", item.text.c_str()));
			}
			json_object_set_new(data, "items", arr);
		}
		return data;
	}

	void dataFromJson(json_t* data) override {
		sc::ModuleBase::dataFromJson(data);
		textcue::CueDoc d;
		if (auto* v = json_object_get(data, "name"); v && json_is_string(v))
			d.name = json_string_value(v);
		if (auto* v = json_object_get(data, "format"); v && json_is_integer(v))
			d.format = textcue::Format(clamp(int(json_integer_value(v)), 0, 3));
		if (auto* v = json_object_get(data, "hasTimestamps"); v && json_is_boolean(v))
			d.hasTimestamps = json_boolean_value(v);
		if (auto* arr = json_object_get(data, "items"); arr && json_is_array(arr)) {
			size_t idx = 0;
			json_t* el = nullptr;
			json_array_foreach(arr, idx, el) {
				if (d.items.size() >= textcue::kMaxCues) break;
				double s = -1.0, e = -1.0;
				const char* t = nullptr;
				if (json_unpack(el, "{s:F,s:F,s:s}", "s", &s, "e", &e, "t", &t) == 0 && t) {
					bool san = false;
					d.items.push_back({std::isfinite(s) ? (d.hasTimestamps ? std::max(0.0, s) : s) : -1.0,
					                   std::isfinite(e) ? e : -1.0,
					                   textcue::sanitizeUtf8(t, san)});
				}
			}
		}
		if (d.hasTimestamps) {
			std::stable_sort(d.items.begin(), d.items.end(), [](const textcue::CueItem& a, const textcue::CueItem& b) {
				return a.startSec < b.startSec;
			});
		}
		setDoc(d);
	}
};

struct TextCueButton : ui::Button {
	std::function<std::string()> labelFn;
	std::function<void()> actionFn;
	std::function<bool()> activeFn;

	void onAction(const ActionEvent&) override {
		if (actionFn) actionFn();
	}

	void draw(const DrawArgs& args) override {
		auto* vg = args.vg;
		const bool dark = settings::preferDarkPanels;
		const bool active = activeFn && activeFn();
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.f, 0.f, box.size.x, box.size.y, 3.f);
		nvgFillColor(vg, active ? brandRed() : (dark ? nvgRGB(38, 38, 41) : nvgRGB(224, 224, 226)));
		nvgFill(vg);
		nvgStrokeColor(vg, dark ? nvgRGB(68, 68, 72) : nvgRGB(178, 178, 182));
		nvgStrokeWidth(vg, .75f);
		nvgStroke(vg);
		const std::string text = labelFn ? labelFn() : std::string();
		const auto font = APP->window->uiFont;
		if (font && !text.empty()) {
			nvgScissor(vg, 3.f, 0.f, std::max(0.f, box.size.x - 6.f), box.size.y);
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 9.f);
			nvgFillColor(vg, active ? nvgRGB(252, 252, 252) : (dark ? nvgRGB(234, 234, 236) : nvgRGB(24, 24, 26)));
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgText(vg, box.size.x * .5f, box.size.y * .5f, text.c_str(), nullptr);
		}
		nvgRestore(vg);
	}
};

struct TextCuePanel : Panel {
	std::string previewName, previewBadge, previewPrev, previewNow, previewNext, previewStatus, previewError;
	bool previewLinked = false;
	float previewFlash = 0.f;
	std::string previewCueCounter = "00 / 00";
	static const sc::AccentSpec& accent() { return sc::kSignalCultRed; }

	static TextCueButton* addBtn(widget::Widget* parent, math::Rect rect,
	                             std::function<std::string()> label,
	                             std::function<void()> action,
	                             std::function<bool()> active = {}) {
		auto* b = new TextCueButton;
		b->box = rect;
		b->labelFn = std::move(label);
		b->actionFn = std::move(action);
		b->activeFn = std::move(active);
		parent->addChild(b);
		return b;
	}

	static void loadFile(TextCue* m, const std::string& path) {
		if (!m || path.empty()) return;
		textcue::CueDoc next;
		std::string err;
		bool sanitized = false;
		if (!textcue::readFileBounded(path, next, err, sanitized)) {
			m->setError(err);
			return;
		}
		m->setRuntimePath(path);
		m->editDoc(next);
		m->setError(sanitized ? "UTF-8 sanitized" : "");
	}

	explicit TextCuePanel(TextCue* m) : Panel(m, 12, "Text Cue") {
		// Row 1: Loader + Reload
		addBtn(this, {{inset, 46.f}, {104.f, 22.f}},
			[] { return "Load .lrc / .srt"; },
			[m] {
				if (!m) return;
				auto* filters = osdialog_filters_parse("Lyrics / Subtitles:lrc,srt,txt");
				char* p = osdialog_file(OSDIALOG_OPEN, nullptr, nullptr, filters);
				osdialog_filters_free(filters);
				if (!p) return;
				std::string path(p);
				std::free(p);
				loadFile(m, path);
			});
		addBtn(this, {{120.f, 46.f}, {48.f, 22.f}},
			[] { return "Reload"; },
			[m] {
				if (!m) return;
				const std::string p = m->getRuntimePath();
				if (!p.empty()) loadFile(m, p);
			});

		// Row 2: Mode toggle + Clear
		addBtn(this, {{inset, 154.f}, {104.f, 20.f}},
			[m] {
				if (!m) return "Mode: Sync";
				const bool trig = m->params[TextCue::MODE_PARAM].getValue() >= .5f;
				return trig ? "Mode: Trigger" : (m->docHasTimestamps.load(std::memory_order_relaxed) ? "Mode: Sync" : "Mode: Manual");
			},
			[m] {
				if (!m) return;
				auto* q = m->getParamQuantity(TextCue::MODE_PARAM);
				q->setValue(q->getValue() >= .5f ? 0.f : 1.f);
			},
			[m] { return m && m->syncMode(); });
		addBtn(this, {{120.f, 154.f}, {48.f, 20.f}},
			[] { return "Clear"; },
			[m] {
				if (!m) return;
				m->setRuntimePath("");
				m->setError("");
				m->editDoc({});
			});

		// Controls section: OFFSET CV knob + Cue readout
		addChild(new Section({{inset, 180.f}, {156.f, 64.f}}, Section::Controls, 2));
		addInput(createInputCentered<CvPort>({31.f, 196.f}, m, TextCue::OFFSET_IN));
		auto knobs = sc::ui::addCvKnobPair(*this, {149.f, 196.f}, m, TextCue::OFFSET, TextCue::OFFSET_CV,
			[m] { return m ? m->offsetVisual() : sc::ui::CvKnobVisualState{}; }, accent);
		registerCvRow(getInput(TextCue::OFFSET_IN), 149.f, knobs);
		addChild(new Caption({49.f, 191.f}, "OFFSET", NVG_ALIGN_LEFT));
		auto* offsetRead = new sc::ui::Caption({49.f, 196.f}, {78.f, 13.f}, "0.00 s");
		offsetRead->align = NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE;
		addChild(offsetRead);
		offsetReadout = [m, offsetRead] {
			if (!m) return;
			offsetRead->text = string::f("%+.2f s", m->offsetSeconds());
		};

		// Trigger buttons inside row 2 of controls section
		addBtn(this, {{18.f, 219.f}, {45.f, 19.f}}, [] { return "< PREV"; }, [m] { if (m) m->pendingPrev.fetch_add(1, std::memory_order_relaxed); });
		addBtn(this, {{67.f, 219.f}, {45.f, 19.f}}, [] { return "NEXT >"; }, [m] { if (m) m->pendingNext.fetch_add(1, std::memory_order_relaxed); });
		addBtn(this, {{116.f, 219.f}, {46.f, 19.f}}, [] { return "RST"; }, [m] { if (m) m->pendingRst.fetch_add(1, std::memory_order_relaxed); });

		// Bottom I/O (custom 25 px pitch so 3 inputs + 3 outputs fit cleanly on 12 HP without overlap)
		addChild(new Section({{inset, ioTop}, {76.f, ioHeight}}, Section::InputArea));
		const char* inNames[] = {"NEXT", "PREV", "RST"};
		const float inXs[] = {25.f, 50.f, 75.f};
		for (int i = 0; i < 3; ++i) {
			addInput(createInputCentered<CvPort>({inXs[i], portY}, m, TextCue::NEXT_IN + i));
			addChild(new Caption({inXs[i], portLabelY}, inNames[i]));
		}

		addChild(new Section({{92.f, ioTop}, {76.f, ioHeight}}, Section::OutputArea));
		const char* outNames[] = {"TRIG", "PROG", "ACTV"};
		const float outXs[] = {105.f, 130.f, 155.f};
		for (int i = 0; i < 3; ++i) {
			addOutput(createOutputCentered<sc::ui::OutputPort>({outXs[i], portY}, m, i));
			addChild(new Caption({outXs[i], portLabelY}, outNames[i]));
		}
	}

	std::function<void()> offsetReadout;

	void step() override {
		if (offsetReadout) offsetReadout();
		if (auto* m = static_cast<TextCue*>(module)) {
			if (m->syncMode() && APP && APP->window && APP->engine) {
				const double now = APP->window->getFrameTime();
				const double lastRender = m->lastRenderWallTime.load(std::memory_order_relaxed);
				if (!m->linked.load(std::memory_order_relaxed) || lastRender < 0.0 || now - lastRender > 0.25)
					m->resolveForRender(double(APP->engine->getFrame()) * double(APP->engine->getSampleTime()), false);
			}
			previewLinked = m->linked.load(std::memory_order_relaxed);
			previewFlash = m->trigFlash.load(std::memory_order_relaxed);
			previewError = m->getError();
			auto snap = m->getDoc();
			const int total = snap ? int(snap->items.size()) : 0;
			const int idx = m->lastShownIndex.load(std::memory_order_relaxed);
			previewName = (snap && !snap->name.empty()) ? snap->name : "No file loaded";
			previewBadge = snap ? textcue::formatBadge(snap->format) : "EMPTY";
			if (total > 0 && idx >= 0 && idx < total) {
				const auto& cur = snap->items[size_t(idx)];
				previewCueCounter = string::f("%02d / %02d  %s", idx + 1, total, textcue::formatTime(cur.startSec).c_str());
				previewPrev = idx > 0 ? snap->items[size_t(idx - 1)].text : "";
				previewNow = cur.text.empty() ? "(break)" : cur.text;
				previewNext = (idx + 1 < total) ? snap->items[size_t(idx + 1)].text : "";
			} else {
				previewCueCounter = string::f("-- / %02d", total);
				previewPrev.clear();
				previewNow = total > 0 ? "(waiting)" : "Load .lrc or .srt";
				previewNext = (total > 0) ? snap->items[0].text : "";
			}
			// Flatten newlines for compact 1-line preview.
			auto oneLine = [](std::string& s) {
				for (char& ch : s) if (ch == '\n' || ch == '\r') ch = ' ';
			};
			oneLine(previewPrev);
			oneLine(previewNow);
			oneLine(previewNext);
		}
		Panel::step();
	}

	void draw(const DrawArgs& args) override {
		Panel::draw(args);
		auto* vg = args.vg;
		const auto font = APP->window->uiFont;
		if (!font) return;
		nvgSave(vg);

		// Status & Cue Preview Screen (12, 74, 156, 74)
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 12.f, 74.f, 156.f, 74.f, 4.f);
		nvgFillColor(vg, nvgRGB(16, 16, 18));
		nvgFill(vg);
		nvgStrokeColor(vg, nvgRGB(52, 52, 56));
		nvgStrokeWidth(vg, .75f);
		nvgStroke(vg);

		nvgFontFaceId(vg, font->handle);
		// Format badge pill
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 18.f, 80.f, 34.f, 13.f, 2.f);
		nvgFillColor(vg, previewBadge == "EMPTY" ? nvgRGB(52, 52, 56) : brandRed());
		nvgFill(vg);
		nvgFontSize(vg, 7.5f);
		nvgFillColor(vg, nvgRGB(250, 250, 250));
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgText(vg, 35.f, 86.5f, previewBadge.c_str(), nullptr);

		// File name
		nvgScissor(vg, 56.f, 78.f, 106.f, 16.f);
		nvgFontSize(vg, 8.5f);
		nvgFillColor(vg, nvgRGB(228, 228, 232));
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, 56.f, 86.5f, previewName.c_str(), nullptr);
		nvgResetScissor(vg);

		// Cue counter / timestamp
		nvgFontSize(vg, 7.5f);
		nvgFillColor(vg, previewError.empty() ? nvgRGB(150, 150, 158) : nvgRGB(255, 110, 120));
		nvgText(vg, 18.f, 101.f, previewError.empty() ? previewCueCounter.c_str() : previewError.c_str(), nullptr);

		// 3-line lyric preview (prev / now / next)
		nvgScissor(vg, 18.f, 108.f, 144.f, 36.f);
		nvgFontSize(vg, 7.5f);
		nvgFillColor(vg, nvgRGB(110, 110, 118));
		nvgText(vg, 18.f, 114.f, previewPrev.c_str(), nullptr);
		nvgFontSize(vg, 9.f);
		nvgFillColor(vg, nvgRGB(248, 248, 250));
		nvgText(vg, 18.f, 126.f, previewNow.c_str(), nullptr);
		nvgFontSize(vg, 7.5f);
		nvgFillColor(vg, nvgRGB(110, 110, 118));
		nvgText(vg, 18.f, 138.f, previewNext.c_str(), nullptr);
		nvgResetScissor(vg);

		// Bottom dock link badge (above footer)
		const float by = 345.f;
		const float flash = previewFlash;
		if (previewLinked || flash > 0.01f) {
			nvgBeginPath(vg);
			nvgCircle(vg, 22.f, by, 5.5f + flash * 2.5f);
			nvgFillColor(vg, nvgRGBA(229, 51, 75, int(60 + flash * 120)));
			nvgFill(vg);
		}
		nvgBeginPath(vg);
		nvgCircle(vg, 22.f, by, 3.2f);
		if (flash > 0.01f) {
			const int g = int(51 + flash * 195);
			const int b = int(75 + flash * 170);
			nvgFillColor(vg, nvgRGB(std::min(255, int(229 + flash * 26)), std::min(255, g), std::min(255, b)));
		} else {
			nvgFillColor(vg, previewLinked ? brandRed() : nvgRGB(96, 96, 102));
		}
		nvgFill(vg);
		nvgFontSize(vg, 7.5f);
		nvgFillColor(vg, previewLinked ? themed(0x1e1e20, 0xf0f0f2) : themed(0x6e6e74, 0x909098));
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, 30.f, by, previewLinked ? "TEXT LINKED" : "DOCK LEFT OF TEXT", nullptr);

		// Right-edge seam bridge LED (aligns with VectorText's left-edge LED at y=70.5)
		const float sy = 70.5f;
		const float sx = box.size.x - 4.5f;
		if (previewLinked || flash > 0.01f) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg, sx - 2.5f, sy - 11.f, 7.f, 22.f, 2.5f);
			nvgFillColor(vg, nvgRGBA(229, 51, 75, int(48 + flash * 130)));
			nvgFill(vg);
		}
		nvgBeginPath(vg);
		nvgRoundedRect(vg, sx, sy - 8.f, 3.5f, 16.f, 1.5f);
		if (previewLinked || flash > 0.01f) {
			const int g = int(51 + flash * 195);
			const int b = int(75 + flash * 170);
			nvgFillColor(vg, nvgRGB(std::min(255, int(229 + flash * 26)), std::min(255, g), std::min(255, b)));
		} else {
			nvgFillColor(vg, nvgRGB(82, 82, 88));
		}
		nvgFill(vg);

		nvgRestore(vg);
	}
};

} // namespace video
