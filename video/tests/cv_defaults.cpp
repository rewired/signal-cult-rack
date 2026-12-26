// Link with the Signal Cult Video component objects and libRack.
#include <rack.hpp>
#include <cassert>
using namespace rack;
#include "../src/style.hpp"

struct Probe : video::CvModule<2> {
	void processVideo(const ProcessArgs&) override {}
};

int main() {
	Probe existing;
	assert(!existing.cv[0].bipolar);
	video::defaultDirectCvBipolar = true;
	auto* settings = settingsToJson();
	auto* empty = json_object();
	settingsFromJson(empty);
	assert(!video::defaultDirectCvBipolar);
	settingsFromJson(settings);
	json_decref(settings);

	Probe added;
	assert(!existing.cv[0].bipolar);
	assert(added.cv[0].bipolar && added.cv[1].bipolar);
	Input input;
	input.channels = 1;
	auto map = [&](float voltage) {
		input.setVoltage(voltage);
		return added.cv[0].update(.25f, input, .1f, 0.f, 1.f);
	};
	assert(map(-5.f) == 0.f && map(0.f) == .5f && map(5.f) == 1.f);
	added.cv[0].bipolar = false;
	assert(map(0.f) == 0.f && map(5.f) == .5f && map(10.f) == 1.f);
	auto* patch = added.dataToJson();
	existing.dataFromJson(patch);
	json_decref(patch);
	assert(!existing.cv[0].bipolar && existing.cv[1].bipolar);
	added.dataFromJson(empty);
	json_decref(empty);
	assert(!added.cv[0].bipolar && !added.cv[1].bipolar);
}
