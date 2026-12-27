// Scenes without a window. Uses Rack's engine for modules and knob ownership.
// Build from video/ with the compile_test command in ../audio/tests/README.md.
// Run once with AddressSanitizer after touching fades. It catches writes to deleted modules.
#include <engine/Engine.hpp>
#include <history.hpp>
#undef PRIVATE
#include <rack.hpp>
#include <cfloat>
#include <cstdio>
using namespace rack;
#include "../src/style.hpp"
#include "../src/scenes.hpp"
using namespace video;

static int failures = 0;
static void expect(bool passed, const char* what) {
	std::printf("%s  %s\n", passed ? "PASS" : "FAIL", what);
	failures += !passed;
}
static bool about(float a, float b, float tolerance = 1e-4f) { return std::abs(a - b) < tolerance; }

struct Picture : StyledModule {
	bool locked = false;
	bool parameterLocked(int param) const override { return locked && param == ZOOM; }
	enum { ZOOM, HUE, MODE, PARAMS };
	Picture() {
		config(PARAMS, 0, 0, 0);
		configParam(ZOOM, 0.f, 10.f, 1.f, "Zoom");
		configParam(HUE, 0.f, 1.f, .2f, "Hue");
		configSwitch(MODE, 0.f, 3.f, 0.f, "Mode", {"A", "B", "C", "D"});
	}
};
struct Foreign : Module {
	Foreign() { config(1, 0, 0, 0); configParam(0, 0.f, 1.f, 0.f); }
};

struct Rig {
	static constexpr int rate = 48000, beat = 4800;
	Scenes* scenes = new Scenes;
	Picture* picture = new Picture;
	int64_t frame = 0;
	int beatPhase = 0, changes = 0;
	bool changed = false;

	Rig() {
		APP->engine->addModule(scenes);
		APP->engine->addModule(picture);
		run(64); // Rack's triggers need one released state first.
	}
	~Rig() {
		remove(picture);
		remove(scenes);
	}
	static void remove(Module* module) {
		if (!module) return;
		APP->engine->removeModule(module);
		delete module;
	}
	float value(int param) { return picture->params[param].getValue(); }
	void turn(int param, float to) { picture->params[param].setValue(to); }
	void step(bool clock = false) {
		scenes->inputs[Scenes::CLOCK_IN].setVoltage(clock && beatPhase < 100 ? 10.f : 0.f);
		if (clock) beatPhase = (beatPhase + 1) % beat;
		scenes->process({float(rate), 1.f / rate, frame++});
		const bool high = scenes->outputs[Scenes::CHANGE_OUT].getVoltage() > 1.f;
		changes += high && !changed;
		changed = high;
	}
	void run(int samples, bool clock = false) { while (samples--) step(clock); }
	void press(int param, bool clock = false) {
		scenes->params[param].setValue(1.f);
		run(64, clock);
		scenes->params[param].setValue(0.f);
		run(64, clock);
	}
	void learnAll() {
		for (int i = 0; i < Picture::PARAMS; ++i)
			scenes->learn(picture->id, i);
	}
	void keep(int scene, float zoom, float mode, float fade) {
		turn(Picture::ZOOM, zoom);
		turn(Picture::MODE, mode);
		scenes->params[Scenes::FADE].setValue(fade);
		press(Scenes::STORE);
		press(Scenes::PAD + scene);
		scenes->serviceStore();
		run(64);
	}
	// Scene 1 cuts, scene 2 fades for one second or one beat.
	void twoLooks() {
		learnAll();
		keep(0, 1.f, 0.f, 0.f);
		keep(1, 9.f, 2.f, 1.f);
	}
};

static void learning() {
	{
		Rig test;
		test.twoLooks();
		test.picture->locked = true;
		test.scenes->recall(0);
		expect(test.value(0) == 9.f && test.value(2) == 0.f, "Cut skips only locked controls");
		test.turn(0, 1.f);
		test.scenes->recall(1);
		test.run(12000);
		expect(test.value(0) == 1.f, "Fade skips a locked control");
		test.picture->locked = false;
		test.scenes->recall(1);
		test.run(12000);
		const float held = test.value(0);
		test.picture->locked = true;
		test.run(1000);
		test.picture->locked = false;
		test.run(48000);
		expect(held > 1.f && held < 9.f && test.value(0) == held, "Lock cancels an active fade until next recall");
	}
	Rig r;
	auto& s = *r.scenes;
	expect(s.learn(r.picture->id, 0) == Scenes::Learned::Added && s.learn(r.picture->id, 0) == Scenes::Learned::Already,
		"Learn a knob once");
	auto* foreign = new Foreign;
	APP->engine->addModule(foreign);
	expect(s.learn(foreign->id, 0) == Scenes::Learned::Refused && s.learn(s.id, Scenes::FADE) == Scenes::Learned::Refused
		&& s.learn(r.picture->id, 99) == Scenes::Learned::Refused, "Refuse other plugins, itself and unknown knobs");
	Rig::remove(foreign);
	engine::ParamHandle midi;
	APP->engine->addParamHandle(&midi);
	APP->engine->updateParamHandle(&midi, r.picture->id, Picture::HUE, false);
	expect(s.learn(r.picture->id, Picture::HUE) == Scenes::Learned::Taken && midi.moduleId == r.picture->id,
		"A MIDI-mapped knob stays mapped");
	APP->engine->removeParamHandle(&midi);
	r.keep(0, 3.f, 0.f, 0.f);
	r.turn(Picture::HUE, .7f);
	s.learn(r.picture->id, Picture::MODE, 2.f);
	expect(s.document().looks[0].values[1] == 2.f, "Scenes stored earlier keep the value from before learning");
	s.forget(1);
	s.learn(r.picture->id, Picture::HUE);
	r.turn(Picture::HUE, .1f);
	r.press(Scenes::PAD);
	expect(about(r.value(Picture::HUE), .7f), "A knob learned later starts from the current picture");
	int slot = -1;
	for (int i = 0; i < Scenes::maxTargets; ++i)
		if (s.handles[i].moduleId >= 0 && s.handles[i].paramId == Picture::HUE) slot = i;
	s.forget(slot);
	r.turn(Picture::HUE, .4f);
	r.press(Scenes::PAD);
	expect(about(r.value(Picture::HUE), .4f), "A forgotten knob is left alone");
}

static void playing() {
	{
		Rig r;
		r.twoLooks();
		r.changes = 0;
		r.press(Scenes::PAD);
		expect(about(r.value(0), 1.f) && r.value(2) == 0.f && r.changes == 1, "Fade 0 cuts and sends CHANGE");
		r.press(Scenes::PAD + 5);
		expect(r.scenes->activeScene == 0, "An empty pad does nothing");
		r.press(Scenes::PAD + 1);
		const float mode = r.value(2);
		r.run(24000 - 128);
		const float middle = r.value(0);
		r.run(24000 + 256);
		expect(mode == 2.f && about(middle, 5.f, .05f) && r.value(0) == 9.f, "Fade moves evenly, ends exactly, switches first");
	}
	{
		Rig r;
		r.twoLooks();
		r.press(Scenes::PAD);
		r.press(Scenes::PAD + 1);
		r.run(12000);
		const float hand = std::nextafter(r.value(0), 10.f);
		r.turn(0, hand);
		r.run(48000);
		expect(r.value(0) == hand && r.scenes->edited(), "The smallest turn by hand wins and marks the scene");
		r.press(Scenes::PAD + 1);
		r.run(48000);
		expect(r.value(0) == 9.f && !r.scenes->edited(), "Tapping the active pad restores the look");
	}
	{
		Rig r;
		r.twoLooks();
		r.keep(2, 2.f, 1.f, 1.f);
		r.press(Scenes::PAD);
		r.press(Scenes::PAD + 1);
		r.run(24000);
		float before = r.value(0), jump = 0.f;
		r.scenes->params[Scenes::PAD + 2].setValue(1.f);
		for (int i = 0; i < 50000; ++i) {
			r.step();
			jump = std::max(jump, std::abs(r.value(0) - before));
			before = r.value(0);
		}
		expect(jump < .05f && r.value(0) == 2.f, "A new scene during a fade starts without a jump");
	}
	{
		Rig r;
		r.twoLooks();
		r.press(Scenes::PAD);
		auto& next = r.scenes->inputs[Scenes::NEXT_IN];
		next.channels = 1;
		r.run(10);
		int seen[2];
		for (int& scene : seen) {
			next.setVoltage(10.f);
			r.run(10);
			next.setVoltage(0.f);
			r.run(10);
			scene = r.scenes->activeScene;
		}
		expect(seen[0] == 1 && seen[1] == 0, "NEXT skips empty scenes and wraps");
	}
}

static void clocked() {
	Rig r;
	r.twoLooks();
	r.press(Scenes::PAD);
	auto& s = *r.scenes;
	s.inputs[Scenes::CLOCK_IN].channels = 1;
	r.press(Scenes::PAD + 1);
	expect(s.activeScene == 1, "A stopped clock lets pads change at once");
	r.press(Scenes::PAD);
	r.run(4 * Rig::beat + 500, true);
	r.press(Scenes::PAD + 1, true);
	expect(s.activeScene == 0 && s.queuedScene == 1 && about(s.outputs[Scenes::SCENE_OUT].getVoltage(), 1.875f),
		"A running clock queues the pad and SCENE announces it");
	r.press(Scenes::PAD + 1, true);
	expect(s.queuedScene == -1 && about(s.outputs[Scenes::SCENE_OUT].getVoltage(), .625f), "Tapping it again cancels");
	r.press(Scenes::PAD + 1, true);
	while (s.activeScene != 1) r.step(true);
	expect(r.beatPhase == 1, "The change lands on the clock pulse");
	auto& cable = s.inputs[Scenes::SCENE_IN];
	cable.channels = 1;
	cable.setVoltage(1.875f);
	r.run(10, true);
	cable.setVoltage(.625f);
	r.run(10, true);
	const bool waiting = s.queuedScene == 0;
	cable.setVoltage(1.875f);
	r.run(10, true);
	expect(waiting && s.queuedScene == -1, "SCENE back at the active scene withdraws the change");
	cable.channels = 0;
	int bar = 0;
	for (int f = 31; f < 5 * Rig::beat; ++f) { r.step(true); if (r.value(0) == 9.f) { bar = f; break; } }
	expect(std::abs(bar - Rig::beat) <= Scenes::fadeStride, "Fade 1 lasts one beat");
	r.press(Scenes::PAD, true);
	expect(s.queuedScene == 0, "Queue before clock loss");
	r.run(8 * Rig::beat);
	expect(!s.heardBeat, "Three silent beats count as stopped");
	expect(s.queuedScene == -1 && s.activeScene == 0, "Clock timeout commits the queued look");
	r.run(2 * Rig::beat, true);
	expect(s.activeScene == 0 && s.queuedScene == -1, "No stale change on restart");
	r.press(Scenes::PAD + 1, true);
	s.inputs[Scenes::CLOCK_IN].channels = 0;
	r.step(false);
	expect(s.activeScene == 1 && s.queuedScene == -1, "Clock removal commits the queue");
}

static void cables() {
	Rig r;
	r.twoLooks();
	auto& s = *r.scenes;
	auto& in = s.inputs[Scenes::SCENE_IN];
	in.channels = 1;
	r.turn(0, 4.f);
	in.setVoltage(1.875f);
	r.run(10);
	expect(r.value(0) == 4.f, "Plugging SCENE in at the active scene keeps the picture");
	in.setVoltage(.625f);
	r.run(10);
	expect(s.activeScene == 0 && about(r.value(0), 1.f), "SCENE voltage selects a scene");
	s.sections = 4;
	in.setVoltage(10.f / 3.f);
	r.run(10);
	expect(s.activeScene == 1, "Score sections use their own scale");
	auto& a = s.inputs[Scenes::REACT_IN];
	a.channels = 2;
	s.outputs[Scenes::REACT_OUT].channels = 1; // Rack ignores setChannels without a cable.
	a.setVoltage(8.f, 0);
	a.setVoltage(-4.f, 1);
	s.fading = false;
	s.params[Scenes::REACT].setValue(.5f);
	r.step();
	auto& out = s.outputs[Scenes::REACT_OUT];
	expect(out.getChannels() == 2 && about(out.getVoltage(0), 4.f) && about(out.getVoltage(1), -2.f), "REACT scales every channel");
}

static void sidecar() {
	Rig r;
	r.twoLooks();
	auto& s = *r.scenes;
	auto* plus = new ScenesPlus;
	APP->engine->addModule(plus);
	const auto dock = [&](Module* module) {
		s.setExpanderModule(module, 1);
		r.run(64);
	};
	const auto tap = [&](int pad) {
		plus->params[pad].setValue(1.f);
		r.run(64);
		plus->params[pad].setValue(0.f);
		r.run(64);
	};
	dock(plus);
	r.turn(0, 6.f);
	s.params[Scenes::FADE].setValue(0.f);
	r.press(Scenes::STORE);
	tap(1);
	s.serviceStore();
	r.press(Scenes::PAD);
	tap(1);
	expect(s.activeScene == 9 && r.value(0) == 6.f, "Scenes + stores and plays pad 10");
	expect(about(s.outputs[Scenes::SCENE_OUT].getVoltage(), scenes::volts(1)), "Pad 10 sends Drift the same scene as pad 2");
	auto& gates = s.inputs[Scenes::PADS_IN];
	auto& active = s.outputs[Scenes::PADS_OUT];
	active.channels = 1;
	gates.channels = 16;
	const auto hit = [&](std::vector<int> channels) {
		for (int c : channels) gates.setVoltage(10.f, c);
		r.run(20);
		for (int c : channels) gates.setVoltage(0.f, c);
		r.run(20);
	};
	r.run(20);
	hit({0});
	const bool first = s.activeScene == 0 && active.getChannels() == 16 && active.getVoltage(0) == 10.f && active.getVoltage(9) == 0.f;
	hit({9});
	expect(first && s.activeScene == 9 && active.getVoltage(9) == 10.f, "PADS plays by channel and reports the active pad");
	hit({5});
	const bool ignored = s.activeScene == 9;
	hit({0, 1, 9});
	expect(ignored && s.activeScene == 0, "Empty pads ignore gates and the lowest channel wins");
	hit({1});
	r.run(24000);
	hit({1});
	r.run(24500);
	expect(r.value(0) == 9.f, "Repeated gates do not hold up a fade");
	auto& cable = s.inputs[Scenes::SCENE_IN];
	cable.channels = 1;
	cable.setVoltage(1.5f * 10.f / 16.f);
	s.steps = 16;
	dock(nullptr);
	const auto kept = s.document();
	hit({9});
	cable.setVoltage(9.5f * 10.f / 16.f);
	r.run(20);
	expect(s.activeScene == 1 && kept.looks[9].used && active.getChannels() == 8, "Without Scenes + its scenes stay stored but silent");
	json_t* data = s.dataToJson();
	dock(plus);
	r.run(20);
	expect(s.activeScene == 9, "Docking picks up a waiting SCENE voltage in sixteen steps");
	dock(nullptr);
	cable.channels = 0;
	s.dataFromJson(data);
	json_decref(data);
	expect(s.document() == kept && s.steps == 16, "Sixteen scenes survive saving without Scenes +");
	dock(plus);
	plus->setBypassed(true);
	r.press(Scenes::PAD);
	tap(1);
	expect(s.activeScene == 0, "Bypassing Scenes + silences its pads");
	s.setExpanderModule(nullptr, 1);
	Rig::remove(plus);
}

static void chain() {
	Rig r;
	r.twoLooks();
	auto& s = *r.scenes;
	ScenesPads* small = new ScenesPlus;
	ScenesPads* big = new ScenesPlus16;
	APP->engine->addModule(small);
	APP->engine->addModule(big);
	const auto run = [&](int samples) {
		for (int i = 0; i < samples; ++i) {
			r.step();
			small->process({48000.f, 1.f / 48000, i});
			big->process({48000.f, 1.f / 48000, i});
		}
	};
	const auto dock = [&](Module* left, Module* right) {
		left->setExpanderModule(right, 1);
		if (right) right->setExpanderModule(left, 0);
	};
	dock(&s, small);
	dock(small, big);
	run(64);
	s.store(29);
	s.store(12);
	run(64);
	auto& in = big->inputs[0];
	auto& out = big->outputs[0];
	expect(out.getChannels() == 0, "Scenes + 16 leaves an unpatched gate output disconnected");
	in.channels = 16;
	out.channels = 1;
	run(20);
	expect(out.getChannels() == 16, "Scenes + 16 opens all gate channels on connection");
	in.setVoltage(10.f, 13);
	run(20);
	expect(s.padCount() == 32 && s.activeScene == 29 && out.getVoltage(13) == 10.f, "Numbers continue across + 8 and + 16, with own gates");
	out.channels = 0;
	run(1);
	expect(out.getChannels() == 0, "Unplugging the active gate output keeps it disconnected");
	out.channels = 1;
	run(1);
	expect(out.getChannels() == 16 && out.getVoltage(13) == 10.f && out.getVoltage(15) == 0.f,
		"Reconnecting restores all 16 channels and the active gate on the first sample");
	s.noteScene(29, "End");
	expect(big->getParamQuantity(13)->getString() == "Scene 30  ·  End", "Docked pads find their scene for the tooltip");
	in.setVoltage(0.f, 13);
	big->params[13].setValue(1.f);
	s.recall(0);
	s.clock.active = 0;
	run(64);
	expect(s.activeScene == 29, "A pad at the end of the row plays its scene");
	big->params[13].setValue(0.f);
	run(64);
	const auto doc = s.document();
	json_t* data = s.dataToJson();
	const int saved = json_array_size(json_object_get(data, "scenes"));
	s.dataFromJson(data);
	json_decref(data);
	expect(saved == 30 && s.document() == doc && s.activeScene == 29, "Saving keeps scenes up to the last one in use");
	dock(small, nullptr);
	dock(&s, big);
	run(64);
	in.setVoltage(10.f, 4);
	run(20);
	expect(s.padCount() == 24 && s.activeScene == 12, "Rearranged modules renumber their pads");
	dock(&s, nullptr);
	run(64);
	expect(out.getVoltage(4) == 0.f, "An undocked module drops its gate");
	Rig::remove(big);
	Rig::remove(small);
}

static void lifetime() {
	Rig r;
	r.twoLooks();
	r.press(Scenes::PAD);
	r.press(Scenes::PAD + 1);
	r.run(1000);
	const auto id = r.picture->id;
	json_t* saved = r.picture->paramsToJson();
	Rig::remove(r.picture);
	r.picture = nullptr;
	r.scenes->process({48000.f, 1.f / 48000, 0});
	for (int i = 0; i < 60000; ++i) r.scenes->process({48000.f, 1.f / 48000, i});
	expect(r.scenes->missing(0) && !r.scenes->fading, "Deleting a module during a fade is safe and shown as missing");
	r.scenes->store(1);
	r.picture = new Picture;
	r.picture->paramsFromJson(saved);
	json_decref(saved);
	r.picture->id = id;
	APP->engine->addModule(r.picture);
	r.press(Scenes::PAD);
	r.press(Scenes::PAD + 1);
	r.run(50000);
	expect(r.value(0) == 9.f, "Restoring the module restores its look");
}

static void saving() {
	Rig r;
	r.twoLooks();
	auto& s = *r.scenes;
	s.renameScene(1, "Drop");
	s.noteScene(1, "Kick takes over");
	expect(s.getParamQuantity(Scenes::PAD + 1)->getString() == "Drop  ·  Kick takes over"
		&& s.getParamQuantity(Scenes::PAD)->getString() == "Scene 1", "A pad names its scene and note on hover");
	s.colorScene(0, 0xff8126);
	s.colorScene(1, 0x3695ef);
	s.recolor(1, 0x9f7bff, {0});
	s.palette.push_back(0x123abc);
	expect(s.colors[0] == 0x9f7bff && s.colors[1] == 0x3695ef && Scenes::colorName(0, s.palette[0]) == "Red"
		&& Scenes::colorName(1, s.palette[1]) == "#9F7BFF" && Scenes::colorName(7, s.palette[7]) == "#123ABC",
		"A changed or own color shows its hex value");
	s.sections = 4;
	const auto doc = s.document();
	json_t* data = s.dataToJson();
	APP->engine->resetModule(&s);
	expect(s.document() == Scenes::Document{} && s.activeScene == -1, "Initialize clears everything");
	r.turn(0, 6.f);
	s.dataFromJson(data);
	r.run(1000);
	expect(s.document() == doc && s.activeScene == 1 && s.sections == 4 && r.value(0) == 6.f, "Load restores all scenes and moves nothing");
	{
		auto* copy = new Scenes;
		copy->dataFromJson(data);
		APP->engine->addModule(copy);
		expect(copy->handles[0].moduleId < 0 && s.handles[0].module == r.picture, "A duplicate leaves the original in control");
		Rig::remove(copy);
	}
	json_decref(data);
	json_error_t error;
	data = json_loads("{\"active\":7,\"palette\":[4,\"blue\",\"#010203\"],\"sections\":-3,\"targets\":[5,{\"module\":\"x\",\"param\":-1}],\"scenes\":[{\"color\":\"#12345\",\"values\":[null,1e99,\"a\"],"
		"\"fade\":-5,\"react\":[9]},3,{},{},{},{},{},{},{},{}]}", 0, &error);
	s.dataFromJson(data);
	json_decref(data);
	r.press(Scenes::PAD);
	expect(s.activeScene == 0 && s.sections == 0 && s.params[Scenes::FADE].getValue() == 0.f && s.params[Scenes::REACT].getValue() == 1.f
		&& s.colors[0] == Scenes::gray && s.palette.size() == 7 && s.palette[0] == 0xf3374b && s.palette[2] == 0x010203,
		"Damaged data loads safely");
	s.dataFromJson(nullptr);
	expect(s.document() == Scenes::Document{}, "Missing data loads empty");
}

static void undoing() {
	history::State history;
	APP->history = &history;
	Rig r;
	r.twoLooks();
	auto& s = *r.scenes;
	const auto before = s.document();
	r.keep(1, 5.f, 1.f, 0.f);
	const auto after = s.document();
	const int actions = history.actions.size();
	r.press(Scenes::PAD);
	r.press(Scenes::PAD + 1);
	r.run(1000);
	expect(int(history.actions.size()) == actions, "Playing scenes adds no undo steps");
	history.undo();
	const bool undone = s.document() == before;
	history.redo();
	expect(undone && s.document() == after, "Undo and redo a replaced scene");
	APP->history = nullptr;
}

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	Context context;
	contextSet(&context);
	random::init();
	APP->engine = new engine::Engine;
	learning();
	playing();
	clocked();
	cables();
	sidecar();
	chain();
	lifetime();
	saving();
	undoing();
	delete APP->engine;
	APP->engine = nullptr;
	contextSet(nullptr);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
