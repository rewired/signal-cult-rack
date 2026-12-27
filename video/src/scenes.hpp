#pragma once
#include <algorithm>
#include <array>
#include <cfloat>
#include <limits>
#include <vector>
#include "scene_clock.hpp"

namespace video {

// Names the scene and its note in the tooltip.
struct PadQuantity : engine::SwitchQuantity {
	std::string getString() override;
};

// More pads for Scenes, docked on its right in any order. Scenes owns all scenes and reads the
// buttons here. Numbers continue from the module on the left.
struct ScenesPads : StyledModule {
	static constexpr int lanes = PORT_MAX_CHANNELS;
	const int pads;
	std::atomic<ScenesPads*> next{nullptr};
	std::atomic<int> gateRequest{-1}, active{-1}, hosted{0};
	std::array<sc::SchmittGate, lanes> gates;

	ScenesPads(int count, bool ports) : pads(count) {
		config(count, ports, ports, 0);
		for (int i = 0; i < count; ++i)
			configButton<PadQuantity>(i, "Scene " + std::to_string(scenes::count + i + 1))->randomizeEnabled = false;
		if (ports) {
			configInput(0, "Pad gates (polyphonic, channel 1 is the first pad here)");
			configOutput(0, "Active pad gate (polyphonic, channel 1 is the first pad here)");
		}
	}
	void onExpanderChange(const ExpanderChangeEvent& event) override {
		StyledModule::onExpanderChange(event);
		if (event.side == 1)
			next.store(dynamic_cast<ScenesPads*>(rightExpander.module), std::memory_order_release);
	}
	void process(const ProcessArgs&) override {
		if (inputs.empty())
			return;
		// Scenes renews this each sample. Without it the pads are silent.
		const int left = hosted.load(std::memory_order_relaxed);
		if (left > 0)
			hosted.store(left - 1, std::memory_order_relaxed);
		else
			gateRequest.store(-1, std::memory_order_relaxed);
		const int channels = inputs[0].getChannels();
		for (int i = lanes - 1; i >= 0; --i)
			if (gates[i].process(i < channels ? inputs[0].getVoltage(i) : 0.f) && left > 0)
				gateRequest.store(i, std::memory_order_relaxed);
		// The gate output only needs to grow to Rack's channel limit on connection.
		auto& out = outputs[0];
		const int width = out.getChannels();
		if (width > 0 && width < lanes)
			out.setChannels(lanes);
		const int lit = left > 0 ? active.load(std::memory_order_relaxed) : -1;
		for (int i = 0; i < lanes; ++i)
			out.setVoltage(i == lit ? 10.f : 0.f, i);
	}
};
struct ScenesPlus : ScenesPads { ScenesPlus() : ScenesPads(8, false) {} };
struct ScenesPlus16 : ScenesPads { ScenesPlus16() : ScenesPads(16, true) {} };

// Stores the values of learned knobs and recalls them on the grid. The engine writes ordinary
// Rack parameters, so the Recorder captures every change without knowing this module.
struct Scenes : StyledModule {
	static constexpr int maxTargets = 64;
	static constexpr int fadeStride = 128;
	static constexpr int controlStride = 32;
	static constexpr int reacts = 2;
	// Pads start gray. The palette begins with the chromatic cable colors from the shared Inklen
	// preset. Each entry can be changed, and own colors are appended.
	static constexpr unsigned gray = 0xc4c6c8;
	struct PadColor { const char* name; unsigned value; };
	static constexpr int maxColors = 16;
	static constexpr std::array<PadColor, 7> cableColors{{{"Red", 0xf3374b}, {"Orange", 0xff8126}, {"Yellow", 0xffb437},
		{"Green", 0x00b56e}, {"Turquoise", 0x24d9dc}, {"Blue", 0x3695ef}, {"Magenta", 0xe548d0}}};
	static constexpr float untouched = std::numeric_limits<float>::quiet_NaN();

	enum { PAD, STORE = PAD + scenes::count, LEARN, GRID, FADE, REACT, PARAMS = REACT + reacts };
	enum { SCENE_IN, NEXT_IN, CLOCK_IN, RST_IN, REACT_IN, PADS_IN = REACT_IN + reacts, INPUTS };
	enum { SCENE_OUT, CHANGE_OUT, REACT_OUT, PADS_OUT = REACT_OUT + reacts, OUTPUTS };

	static std::vector<unsigned> startPalette() {
		std::vector<unsigned> result;
		for (const auto& color : cableColors)
			result.push_back(color.value);
		return result;
	}

	// Edited on the UI thread and exchanged as a whole, which also makes every edit one undo step.
	struct Target {
		int64_t module = -1;
		int param = 0;
		bool operator==(const Target& b) const { return module == b.module && param == b.param; }
	};
	struct Look {
		bool used = false;
		std::string name, note;
		unsigned color = gray;
		float fade = 0.f;
		std::array<float, reacts> react{1.f, 1.f};
		std::array<float, maxTargets> values;
		Look() { values.fill(untouched); }
		bool operator==(const Look& b) const {
			return used == b.used && name == b.name && note == b.note && color == b.color && fade == b.fade && react == b.react
				&& std::equal(values.begin(), values.end(), b.values.begin(),
					[](float x, float y) { return x == y || (std::isnan(x) && std::isnan(y)); });
		}
	};
	struct Document {
		std::array<Target, maxTargets> targets;
		std::array<Look, scenes::total> looks;
		std::vector<unsigned> palette = startPalette();
		bool operator==(const Document& b) const { return targets == b.targets && looks == b.looks && palette == b.palette; }
	};
	enum class Learned { Added, Already, Taken, Full, Refused };

	// The engine's copy of the looks. Names and colors stay on the UI thread.
	struct Stored {
		std::atomic<bool> used{false};
		std::atomic<float> fade{0.f};
		std::array<std::atomic<float>, reacts> react;
		std::array<std::atomic<float>, maxTargets> values;
	};
	std::array<Stored, scenes::total> stored;
	std::array<std::string, scenes::total> names, notes;
	std::array<unsigned, scenes::total> colors;
	std::vector<unsigned> palette = startPalette();
	std::array<engine::ParamHandle, maxTargets> handles;

	// One moving knob. A value that differs from the last one written here came from the user.
	struct Lane {
		Module* module = nullptr;
		int param = 0;
		float from = 0.f, to = 0.f, last = 0.f;
		bool live = false;
	};
	std::array<Lane, maxTargets + reacts> lanes;
	bool fading = false;
	int fadeSamples = 0;
	double fadeTime = 0., fadeLength = 0.;

	scenes::SceneClock clock;
	sc::SchmittGate clockGate, resetGate, nextGate;
	std::array<dsp::BooleanTrigger, scenes::total> pads;
	std::array<sc::SchmittGate, PORT_MAX_CHANNELS> padGates;
	dsp::BooleanTrigger storeButton;
	dsp::ClockDivider controls;
	dsp::PulseGenerator change;
	double sinceBeat = 0., period = 0.;
	bool heardBeat = false;
	int lastVoltage = -1;

	std::atomic<ScenesPads*> plus{nullptr};
	std::atomic<int> dockedPads{scenes::count};
	std::atomic<int> steps{scenes::count}; // SCENE input. Drift uses eight.
	std::atomic<int> sections{0}; // Above 1 reads Score's current-section instead.
	std::atomic<int> activeScene{-1}, queuedScene{-1};
	std::atomic<int> storeRequest{-1}, adopt{-1};
	std::atomic<bool> storing{false};
	std::atomic<float> progress{1.f};

	Scenes() {
		config(PARAMS, INPUTS, OUTPUTS, 0);
		for (int i = 0; i < scenes::count; ++i)
			configButton<PadQuantity>(PAD + i, "Scene " + std::to_string(i + 1));
		configButton(STORE, "Store. Then choose a scene");
		configSwitch(LEARN, 0.f, 1.f, 0.f, "Learn knobs", {"Off", "On"});
		configSwitch(GRID, 0.f, 2.f, 2.f, "Change", {"Now", "Beat", "Bar (4 beats)"});
		configParam(FADE, 0.f, 16.f, 0.f, "Fade (beats with a clock, otherwise seconds)");
		configParam(REACT, 0.f, 1.f, 1.f, "React A", "%", 0.f, 100.f);
		configParam(REACT + 1, 0.f, 1.f, 1.f, "React B", "%", 0.f, 100.f);
		for (int i = 0; i < PARAMS; ++i)
			getParamQuantity(i)->randomizeEnabled = false;
		configInput(SCENE_IN, "Scene (0-10 V)");
		configInput(NEXT_IN, "Next stored scene trigger");
		configInput(CLOCK_IN, "Clock (one pulse per beat)");
		configInput(RST_IN, "Reset. The next beat starts a bar");
		configInput(REACT_IN, "Signal A");
		configInput(REACT_IN + 1, "Signal B");
		configInput(PADS_IN, "Pad gates (polyphonic, channel 1 is pad 1). Bundle single gates with a merge module");
		configOutput(SCENE_OUT, "Scene (0-10 V in eight steps, queued scene first). Pads after 8 repeat 1-8");
		configOutput(PADS_OUT, "Active pad gate (polyphonic, channel 1 is pad 1)");
		configOutput(CHANGE_OUT, "Scene change trigger");
		configOutput(REACT_OUT, "Signal A scaled by React A");
		configOutput(REACT_OUT + 1, "Signal B scaled by React B");
		configBypass(REACT_IN, REACT_OUT);
		configBypass(REACT_IN + 1, REACT_OUT + 1);
		controls.setDivision(controlStride);
		colors.fill(gray);
		for (auto& look : stored) {
			for (auto& amount : look.react) amount.store(1.f, std::memory_order_relaxed);
			for (auto& value : look.values) value.store(untouched, std::memory_order_relaxed);
		}
		for (auto& handle : handles) {
			handle.color = rgb(0xe5334b);
			handle.text = "Scenes";
			APP->engine->addParamHandle(&handle);
		}
	}
	~Scenes() override {
		for (auto& handle : handles)
			APP->engine->removeParamHandle(&handle);
	}

	// Engine thread ----------------------------------------------------------

	Param* linked(int target) {
		auto& handle = handles[target];
		return handle.module && handle.paramId >= 0 && handle.paramId < int(handle.module->params.size())
			? &handle.module->params[handle.paramId] : nullptr;
	}

	void startLane(Lane& lane, Module* owner, int param, float value, bool cut) {
		if (auto* target = dynamic_cast<StyledModule*>(owner); target && target->parameterLocked(param)) {
			lane.live = false;
			return;
		}
		const auto* quantity = owner->paramQuantities[param];
		if (quantity)
			value = clamp(value, std::min(quantity->minValue, quantity->maxValue), std::max(quantity->minValue, quantity->maxValue));
		auto& knob = owner->params[param];
		const float now = knob.getValue();
		lane = {owner, param, now, value, now, true};
		// Switches and stepped knobs change with the first frame of the fade.
		if (cut || (quantity && quantity->snapEnabled)) {
			knob.setValue(value);
			lane.live = false;
		}
	}

	void recall(int scene) {
		auto& look = stored[scene];
		const float fade = look.fade.load(std::memory_order_relaxed);
		fadeLength = fade * (inputs[CLOCK_IN].isConnected() && period > 0. ? period : 1.);
		const bool cut = !(fadeLength > 0.);
		for (int i = 0; i < maxTargets; ++i) {
			lanes[i].live = false;
			const float value = look.values[i].load(std::memory_order_relaxed);
			if (linked(i) && std::isfinite(value))
				startLane(lanes[i], handles[i].module, handles[i].paramId, value, cut);
		}
		params[FADE].setValue(fade);
		for (int i = 0; i < reacts; ++i)
			startLane(lanes[maxTargets + i], this, REACT + i, look.react[i].load(std::memory_order_relaxed), cut);
		fading = !cut;
		fadeSamples = 0;
		fadeTime = 0.;
		progress.store(cut ? 1.f : 0.f, std::memory_order_relaxed);
	}

	void advanceFade(float sampleTime) {
		if (!fading || ++fadeSamples < fadeStride)
			return;
		fadeSamples = 0;
		fadeTime += double(sampleTime) * fadeStride;
		const float amount = float(std::min(1., fadeTime / fadeLength));
		for (int i = 0; i < int(lanes.size()); ++i) {
			auto& lane = lanes[i];
			if (!lane.live)
				continue;
			// The knob can be unmapped, taken by another mapper or deleted during a fade.
			if (i < maxTargets && (handles[i].module != lane.module || handles[i].paramId != lane.param)) {
				lane.live = false;
				continue;
			}
			if (auto* target = dynamic_cast<StyledModule*>(lane.module); target && target->parameterLocked(lane.param)) {
				lane.live = false;
				continue;
			}
			auto& knob = lane.module->params[lane.param];
			// Param returns exactly what was written. A tolerance would swallow fine adjustments.
			if (knob.getValue() != lane.last) {
				lane.live = false;
				continue;
			}
			lane.last = amount < 1.f ? lane.from + (lane.to - lane.from) * amount : lane.to;
			knob.setValue(lane.last);
		}
		fading = amount < 1.f;
		progress.store(amount, std::memory_order_relaxed);
	}

	// Calls visit(dock, first pad) from left to right. A bypassed dock ends the chain.
	// Engine thread only (plus/next are raw expander pointers).
	template <class Visit>
	int eachDock(Visit visit) {
		int first = scenes::count;
		for (auto* dock = plus.load(std::memory_order_acquire); dock && !dock->isBypassed() && first < scenes::total;
				dock = dock->next.load(std::memory_order_acquire)) {
			visit(dock, first);
			first += dock->pads;
		}
		const int total = std::min(first, scenes::total);
		dockedPads.store(total, std::memory_order_relaxed);
		return total;
	}
	// Scenes of an absent dock stay stored, but cannot be played. Safe from UI thread.
	int padCount() const { return dockedPads.load(std::memory_order_relaxed); }
	void onExpanderChange(const ExpanderChangeEvent& event) override {
		StyledModule::onExpanderChange(event);
		if (event.side == 1)
			plus.store(dynamic_cast<ScenesPads*>(rightExpander.module), std::memory_order_release);
	}

	bool available(int scene) const {
		return scene >= 0 && scene < padCount() && stored[scene].used.load(std::memory_order_acquire);
	}

	int nextScene() const {
		const int from = clock.queued >= 0 ? clock.queued : clock.active;
		for (int i = 1; i <= scenes::total; ++i)
			if (const int scene = (from + i) % scenes::total; available(scene))
				return scene;
		return -1;
	}

	int voltageRequest() {
		if (!inputs[SCENE_IN].isConnected()) {
			lastVoltage = -1;
			return -1;
		}
		const float volts = inputs[SCENE_IN].getVoltage();
		const int count = sections.load(std::memory_order_relaxed);
		const int scene = count > 1 ? scenes::fromSection(volts, count) : scenes::fromVolts(volts, steps.load(std::memory_order_relaxed));
		// An empty pad may be stored or docked later.
		if (scene == lastVoltage || !available(scene))
			return -1;
		lastVoltage = scene;
		// As in Drift, returning to the active scene withdraws the queued change.
		if (scene == clock.active) {
			clock.queued = -1;
			return -1;
		}
		return scene;
	}

	// Several gates at once: the lowest channel wins. Unlike a tap, a repeated gate neither cancels a
	// queued pad nor restarts the active one, so a drum pattern cannot hold up a fade.
	int gateRequest() {
		auto& in = inputs[PADS_IN];
		const int channels = in.getChannels();
		int request = -1;
		for (int i = PORT_MAX_CHANNELS - 1; i >= 0; --i)
			if (padGates[i].process(i < channels ? in.getVoltage(i) : 0.f) && available(i))
				request = i;
		eachDock([&](ScenesPads* dock, int first) {
			const int gate = dock->gateRequest.exchange(-1, std::memory_order_relaxed);
			if (request < 0 && gate >= 0 && gate < dock->pads && available(first + gate))
				request = first + gate;
			dock->active.store(clock.active - first, std::memory_order_relaxed);
			dock->hosted.store(2, std::memory_order_relaxed);
		});
		if (request >= 0 && request == clock.active) {
			clock.queued = -1;
			return -1;
		}
		return request;
	}

	int padRequest() {
		if (!controls.process())
			return -1;
		if (storeButton.process(params[STORE].getValue() > .5f))
			storing.store(!storing.load());
		int request = -1;
		const auto check = [&](int i, Module* owner, int param) {
			if (i >= scenes::total || !pads[i].process(owner->params[param].getValue() > .5f))
				return;
			if (storing.load()) {
				storing.store(false);
				storeRequest.store(i);
			}
			else if (clock.queued == i)
				clock.queued = -1;
			else
				request = i;
		};
		for (int i = 0; i < scenes::count; ++i)
			check(i, this, PAD + i);
		eachDock([&](ScenesPads* dock, int first) {
			for (int i = 0; i < dock->pads; ++i)
				check(first + i, dock, i);
		});
		return request;
	}

	// A stopped clock must not hold back looks while a patch is being built.
	bool followClock(bool pulse, float sampleTime) {
		if (!inputs[CLOCK_IN].isConnected()) {
			heardBeat = false;
			period = 0.;
			return false;
		}
		sinceBeat += sampleTime;
		if (pulse) {
			if (heardBeat)
				period = sinceBeat;
			heardBeat = true;
			sinceBeat = 0.;
		}
		else if (heardBeat && sinceBeat > (period > 0. ? 2.5 * period : 3.)) {
			heardBeat = false;
			period = 0.;
		}
		return heardBeat;
	}

	void process(const ProcessArgs& args) override {
		if (const int scene = adopt.exchange(-1); scene >= 0) {
			clock.active = scene;
			clock.queued = -1;
			fading = false;
			progress.store(1.f, std::memory_order_relaxed);
		}
		const bool pulse = clockGate.process(inputs[CLOCK_IN]);
		const bool restart = resetGate.process(inputs[RST_IN]);
		const bool next = nextGate.process(inputs[NEXT_IN]);
		const bool clocked = followClock(pulse, args.sampleTime);
		const int pad = padRequest(), gate = gateRequest(), voltage = voltageRequest();
		int request = pad >= 0 ? pad : gate >= 0 ? gate : next ? nextScene() : voltage;
		if (!available(request))
			request = -1;

		if (!available(clock.queued))
			clock.queued = -1;
		clock.grid = scenes::Grid(clamp(int(params[GRID].getValue()), 0, 2));
		const int before = clock.active;
		const int scene = clock.step(clocked, pulse, restart, request);
		if (scene >= 0) {
			recall(scene);
			if (scene != before)
				change.trigger(1e-3f);
		}
		else
			advanceFade(args.sampleTime);

		activeScene.store(clock.active, std::memory_order_relaxed);
		queuedScene.store(clock.queued, std::memory_order_relaxed);
		outputs[SCENE_OUT].setVoltage(scenes::volts(clock.out() % scenes::count));
		auto& gates = outputs[PADS_OUT];
		gates.setChannels(std::min(padCount(), PORT_MAX_CHANNELS));
		for (int i = 0; i < PORT_MAX_CHANNELS; ++i)
			gates.setVoltage(i == clock.active ? 10.f : 0.f, i);
		outputs[CHANGE_OUT].setVoltage(change.process(args.sampleTime) ? 10.f : 0.f);
		for (int i = 0; i < reacts; ++i) {
			auto& in = inputs[REACT_IN + i];
			auto& out = outputs[REACT_OUT + i];
			const int channels = std::max(1, in.getChannels());
			const float amount = params[REACT + i].getValue();
			out.setChannels(channels);
			for (int c = 0; c < channels; ++c)
				out.setVoltage(in.getVoltage(c) * amount, c);
		}
	}

	// UI thread --------------------------------------------------------------

	Document document() const {
		Document doc;
		doc.palette = palette;
		for (int i = 0; i < maxTargets; ++i)
			if (handles[i].moduleId >= 0)
				doc.targets[i] = {handles[i].moduleId, handles[i].paramId};
		for (int s = 0; s < scenes::total; ++s) {
			auto& look = doc.looks[s];
			look.used = stored[s].used.load(std::memory_order_acquire);
			look.name = names[s];
			look.note = notes[s];
			look.color = colors[s];
			look.fade = stored[s].fade.load(std::memory_order_relaxed);
			for (int i = 0; i < reacts; ++i)
				look.react[i] = stored[s].react[i].load(std::memory_order_relaxed);
			for (int i = 0; i < maxTargets; ++i)
				look.values[i] = stored[s].values[i].load(std::memory_order_relaxed);
		}
		return doc;
	}

	// Rack already holds the engine lock while loading and resetting.
	void setDocument(const Document& doc, bool locked = false) {
		const auto bind = [&](engine::ParamHandle& handle, const Target& target) {
			if (locked)
				APP->engine->updateParamHandle_NoLock(&handle, target.module, target.param, false);
			else
				APP->engine->updateParamHandle(&handle, target.module, target.param, false);
		};
		// Release first. A knob may have moved to another place in the list.
		const auto bound = [&](int i) { return Target{handles[i].moduleId, handles[i].paramId} == doc.targets[i]; };
		for (int i = 0; i < maxTargets; ++i)
			if (handles[i].moduleId >= 0 && !bound(i))
				bind(handles[i], {});
		// A knob that belongs to MIDI-Map or another Scenes stays there.
		for (int i = 0; i < maxTargets; ++i)
			if (doc.targets[i].module >= 0 && !bound(i))
				bind(handles[i], doc.targets[i]);
		palette = doc.palette;
		for (int s = 0; s < scenes::total; ++s) {
			const auto& look = doc.looks[s];
			names[s] = look.name;
			notes[s] = look.note;
			colors[s] = look.color;
			stored[s].used.store(false, std::memory_order_release);
			stored[s].fade.store(look.fade, std::memory_order_relaxed);
			for (int i = 0; i < reacts; ++i)
				stored[s].react[i].store(look.react[i], std::memory_order_relaxed);
			for (int i = 0; i < maxTargets; ++i)
				stored[s].values[i].store(look.values[i], std::memory_order_relaxed);
			stored[s].used.store(look.used, std::memory_order_release);
		}
	}

	template <class Edit>
	void edit(const std::string& label, Edit change) {
		const auto before = document();
		auto after = before;
		change(after);
		if (after == before)
			return;
		setDocument(after);
		sc::pushPropertyAction<Scenes, Document>(this, label, before, after,
			[](Scenes* m, const Document& doc) { m->setDocument(doc); });
	}

	// Scenes stored earlier get the value from before the user moved the knob.
	Learned learn(int64_t moduleId, int paramId, float before = untouched) {
		auto* target = dynamic_cast<StyledModule*>(APP->engine->getModule(moduleId));
		if (!target || target == this || paramId < 0 || paramId >= int(target->params.size()))
			return Learned::Refused;
		if (target->model)
			for (const char* slug : {"Scenes", "ScenesPlus", "ScenesPlus16", "FormatMaster", "Recorder"})
				if (target->model->slug == slug)
					return Learned::Refused;
		if (auto* owner = APP->engine->getParamHandle(moduleId, paramId))
			return owner >= handles.data() && owner < handles.data() + maxTargets ? Learned::Already : Learned::Taken;
		for (int i = 0; i < maxTargets; ++i) {
			if (handles[i].moduleId >= 0)
				continue;
			const float value = std::isfinite(before) ? before : target->params[paramId].getValue();
			edit("learn knob", [&](Document& doc) {
				doc.targets[i] = {moduleId, paramId};
				for (auto& look : doc.looks)
					look.values[i] = look.used ? value : untouched;
			});
			return Learned::Added;
		}
		return Learned::Full;
	}

	void forget(int target) {
		edit("forget knob", [&](Document& doc) {
			doc.targets[target] = {};
			for (auto& look : doc.looks)
				look.values[target] = untouched;
		});
	}

	// A deleted module keeps its earlier value, so undoing the deletion restores the look.
	void store(int scene) {
		edit("store scene", [&](Document& doc) {
			auto& look = doc.looks[scene];
			look.used = true;
			look.fade = params[FADE].getValue();
			for (int i = 0; i < reacts; ++i)
				look.react[i] = params[REACT + i].getValue();
			for (int i = 0; i < maxTargets; ++i) {
				if (auto* knob = linked(i))
					look.values[i] = knob->getValue();
				else if (doc.targets[i].module < 0)
					look.values[i] = untouched;
			}
		});
		adopt.store(scene);
	}
	void clearScene(int scene) {
		edit("clear scene", [&](Document& doc) {
			const unsigned color = doc.looks[scene].color;
			doc.looks[scene] = {};
			doc.looks[scene].color = color;
		});
	}
	void copyScene(int from, int to) {
		edit("copy scene", [&](Document& doc) { doc.looks[to] = doc.looks[from]; });
	}
	void renameScene(int scene, const std::string& name) {
		edit("rename scene", [&](Document& doc) { doc.looks[scene].name = name; });
	}

	void noteScene(int scene, const std::string& note) {
		edit("note scene", [&](Document& doc) { doc.looks[scene].note = note; });
	}
	void colorScene(int scene, unsigned color) {
		edit("color scene", [&](Document& doc) { doc.looks[scene].color = color & 0xffffff; });
	}

	// Changes an entry and the pads that used it. Leaves undo to the caller, so a drag is one step.
	void recolor(int entry, unsigned color, const std::vector<int>& pads) {
		palette[entry] = color;
		for (int pad : pads)
			colors[pad] = color;
	}
	void removeColor(int entry) {
		edit("remove color", [&](Document& doc) {
			if (entry >= int(cableColors.size()) && entry < int(doc.palette.size()))
				doc.palette.erase(doc.palette.begin() + entry);
		});
	}

	// The panel calls this each frame. STORE itself may come from MIDI on the engine thread.
	void serviceStore() {
		if (const int scene = storeRequest.exchange(-1); scene >= 0)
			store(scene);
	}

	bool missing(int target) const { return handles[target].moduleId >= 0 && !handles[target].module; }

	// Whether the picture has moved away from the active scene.
	bool edited() {
		const int scene = activeScene.load(std::memory_order_relaxed);
		if (!available(scene) || progress.load(std::memory_order_relaxed) < 1.f)
			return false;
		auto& look = stored[scene];
		if (params[FADE].getValue() != look.fade.load(std::memory_order_relaxed))
			return true;
		for (int i = 0; i < reacts; ++i)
			if (params[REACT + i].getValue() != look.react[i].load(std::memory_order_relaxed))
				return true;
		for (int i = 0; i < maxTargets; ++i) {
			const float value = look.values[i].load(std::memory_order_relaxed);
			if (auto* knob = linked(i); knob && std::isfinite(value) && knob->getValue() != value)
				return true;
		}
		return false;
	}

	// Loading and saving -----------------------------------------------------

	json_t* dataToJson() override {
		auto* root = StyledModule::dataToJson();
		const auto doc = document();
		json_object_set_new(root, "version", json_integer(1));
		json_object_set_new(root, "active", json_integer(activeScene.load(std::memory_order_relaxed)));
		json_object_set_new(root, "steps", json_integer(steps.load(std::memory_order_relaxed)));
		json_object_set_new(root, "sections", json_integer(sections.load(std::memory_order_relaxed)));
		auto* targets = json_array();
		for (const auto& target : doc.targets)
			if (target.module >= 0)
				json_array_append_new(targets, json_pack("{s:I,s:i}", "module", json_int_t(target.module), "param", target.param));
		json_object_set_new(root, "targets", targets);
		if (doc.palette != startPalette()) {
			auto* colors = json_array();
			for (unsigned color : doc.palette)
				json_array_append_new(colors, json_string(hexColor(color).c_str()));
			json_object_set_new(root, "palette", colors);
		}
		auto* looks = json_array();
		int count = scenes::total;
		while (count > scenes::count && doc.looks[count - 1] == Look{})
			--count;
		for (int s = 0; s < count; ++s) {
			const auto& look = doc.looks[s];
			auto* item = json_object();
			if (!look.name.empty())
				json_object_set_new(item, "name", json_string(look.name.c_str()));
			if (!look.note.empty())
				json_object_set_new(item, "note", json_string(look.note.c_str()));
			if (look.color != gray)
				json_object_set_new(item, "color", json_string(hexColor(look.color).c_str()));
			if (look.used) {
				json_object_set_new(item, "fade", json_real(look.fade));
				json_object_set_new(item, "react", json_pack("[f,f]", look.react[0], look.react[1]));
				auto* values = json_array();
				for (int i = 0; i < maxTargets; ++i)
					if (doc.targets[i].module >= 0)
						json_array_append_new(values, std::isfinite(look.values[i]) ? json_real(look.values[i]) : json_null());
				json_object_set_new(item, "values", values);
			}
			json_array_append_new(looks, item);
		}
		json_object_set_new(root, "scenes", looks);
		return root;
	}

	// Returns -1 unless the text is #RRGGBB. The # is optional.
	static int parseColor(const std::string& text) {
		const std::string digits = text.substr(!text.empty() && text[0] == '#');
		if (digits.size() != 6 || digits.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
			return -1;
		return int(std::strtoul(digits.c_str(), nullptr, 16));
	}
	static std::string hexColor(unsigned color) { return string::f("#%06X", color); }
	// A changed entry no longer deserves its name.
	static std::string colorName(int entry, unsigned color) {
		return entry < int(cableColors.size()) && cableColors[entry].value == color ? cableColors[entry].name : hexColor(color);
	}

	static float number(json_t* value, float low, float high, float fallback) {
		const double x = json_number_value(value);
		return json_is_number(value) && std::isfinite(x) ? clamp(float(x), low, high) : fallback;
	}

	void forgetPlayback() {
		clock = {};
		fading = false;
		lastVoltage = -1;
		heardBeat = false;
		period = 0.;
		storing = false;
		storeRequest = adopt = activeScene = queuedScene = -1;
		progress = 1.f;
		params[LEARN].setValue(0.f);
	}

	void dataFromJson(json_t* root) override {
		StyledModule::dataFromJson(root);
		forgetPlayback();
		Document doc;
		size_t i;
		json_t* item;
		json_array_foreach(json_object_get(root, "targets"), i, item) {
			auto* module = json_object_get(item, "module");
			auto* param = json_object_get(item, "param");
			if (i < maxTargets && json_is_integer(module) && json_is_integer(param) && json_integer_value(param) >= 0)
				doc.targets[i] = {json_integer_value(module), int(json_integer_value(param))};
		}
		json_array_foreach(json_object_get(root, "palette"), i, item) {
			const char* text = json_string_value(item);
			const int color = text ? parseColor(text) : -1;
			if (i >= maxColors || color < 0)
				continue;
			if (i < cableColors.size())
				doc.palette[i] = color;
			else
				doc.palette.push_back(color);
		}
		json_array_foreach(json_object_get(root, "scenes"), i, item) {
			if (i >= scenes::total)
				break;
			auto& look = doc.looks[i];
			if (const char* name = json_string_value(json_object_get(item, "name")))
				look.name = name;
			if (const char* note = json_string_value(json_object_get(item, "note")))
				look.note = note;
			if (const char* text = json_string_value(json_object_get(item, "color")))
				if (const int color = parseColor(text); color >= 0)
					look.color = color;
			auto* values = json_object_get(item, "values");
			look.used = json_is_array(values);
			if (!look.used)
				continue;
			look.fade = number(json_object_get(item, "fade"), 0.f, 16.f, 0.f);
			for (int r = 0; r < reacts; ++r)
				look.react[r] = number(json_array_get(json_object_get(item, "react"), r), 0.f, 1.f, 1.f);
			for (int t = 0; t < maxTargets; ++t)
				look.values[t] = number(json_array_get(values, t), -FLT_MAX, FLT_MAX, untouched);
		}
		setDocument(doc, true);
		sections = clamp(int(json_integer_value(json_object_get(root, "sections"))), 0, 16);
		steps = json_integer_value(json_object_get(root, "steps")) == 16 ? 16 : scenes::count;
		auto* active = json_object_get(root, "active");
		const int scene = json_is_integer(active) ? int(json_integer_value(active)) : -1;
		// Scenes + docks after loading.
		if (scene >= 0 && scene < scenes::total && stored[scene].used)
			clock.active = scene;
		activeScene = clock.active;
	}

	void onReset(const ResetEvent& event) override {
		StyledModule::onReset(event);
		setDocument({}, true);
		sections = 0;
		steps = scenes::count;
		forgetPlayback();
	}
};

// Docked pads show the scenes of the module at the left end of the chain.
inline Scenes* scenesHost(Module* module) {
	for (; module; module = module->leftExpander.module) {
		if (auto* host = dynamic_cast<Scenes*>(module))
			return host;
		if (!dynamic_cast<ScenesPads*>(module) || module->isBypassed())
			break;
	}
	return nullptr;
}
inline int firstPad(Module* module) {
	int first = scenes::count;
	if (dynamic_cast<Scenes*>(module))
		return 0;
	while (module && (module = module->leftExpander.module))
		if (auto* dock = dynamic_cast<ScenesPads*>(module))
			first += dock->pads;
		else
			break;
	return first;
}

inline std::string PadQuantity::getString() {
	const int scene = firstPad(module) + paramId;
	std::string text = "Scene " + std::to_string(scene + 1);
	const auto* host = scenesHost(module);
	if (!host || scene >= scenes::total)
		return text;
	if (!host->names[scene].empty())
		text = host->names[scene];
	if (!host->notes[scene].empty())
		text += "  ·  " + host->notes[scene];
	return text;
}

} // namespace video
