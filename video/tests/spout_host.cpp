#include <common.hpp>
#include <asset.hpp>
#include <system.hpp>
#include <random.hpp>
#include <audio.hpp>
#include <rtaudio.hpp>
#include <midi.hpp>
#include <rtmidi.hpp>
#include <midiloopback.hpp>
#include <keyboard.hpp>
#include <gamepad.hpp>
#include <plugin.hpp>
#include <library.hpp>
#include <network.hpp>
#include <settings.hpp>
#include <context.hpp>
#include <engine/Engine.hpp>
#include <history.hpp>
#include <app/Browser.hpp>
#include <app/Scene.hpp>
#include <patch.hpp>
#include <ui/common.hpp>
#include <window/Window.hpp>

#include <engine/Module.hpp>
#include <fstream>
using namespace rack;

#include <app/CableWidget.hpp>
#include <app/RackWidget.hpp>
#include <app/ModuleWidget.hpp>
#include <plugin/Model.hpp>
#include <cassert>
#include "../vendor/spout/SpoutLibrary.h"
struct SpoutProbe : widget::Widget {
	int tick = 0;
	bool passed = false;

	SPOUTHANDLE source = nullptr, sink = nullptr;
	std::vector<unsigned char> pixels, result;
	int matches = 0;
	app::ModuleWidget *input = nullptr, *output = nullptr;
	std::string sourceName = "SC QA source " + std::to_string(GetCurrentProcessId());
	std::string returnName = "SC QA return " + std::to_string(GetCurrentProcessId());

	app::ModuleWidget* add(const char* slug, const char* name, int x) {
		auto* model = plugin::getModel("SignalCultVideo", slug);
		auto* m = model->createModule();
		auto* data = json_pack("{s:s}", "sender", name);
		m->dataFromJson(data);
		json_decref(data);
		auto* saved = m->dataToJson();
		assert(std::string(json_string_value(json_object_get(saved, "sender"))) == name);
		json_decref(saved);
		APP->engine->addModule(m);
		auto* widget = model->createModuleWidget(m);
		widget->box.pos = math::Vec(x, 3800);
		APP->scene->rack->addModule(widget);
		return widget;
	}

	void step() override {
		++tick;
		if (tick == 1) {
			auto dll = LoadLibraryW(L"vendor/spout/SpoutLibrary.dll");
			assert(dll);
			auto factory = (SPOUTHANDLE(WINAPI*)())GetProcAddress(dll,"GetSpout");
			assert(factory);
			source = factory();
			sink = factory();
			assert(source && sink);
			source->SetSenderName(sourceName.c_str());
			sink->SetReceiverName(returnName.c_str());
			input = add("VideoReceive", sourceName.c_str(), 1500);
			output = add("VideoSend", returnName.c_str(), 1695);
			auto* wire = new app::CableWidget;
			wire->inputPort = output->getInput(0);
			wire->outputPort = input->getOutput(0);
			wire->color = nvgRGB(0x8b, 0x4a, 0xde);
			wire->updateCable();
			APP->scene->rack->addCable(wire);
		}
		if (tick == 15) {
			bool found = false;
			for (int i = 0; i < sink->GetSenderCount(); ++i) {
				char name[256]{};
				if (sink->GetSender(i, name) && std::string(name)==returnName.c_str()) found=true;
			}
			assert(found);
		}
		if (tick == 31 || tick == 38 || tick == 75 || tick == 82) {
			auto* module = (tick < 75 ? output : input)->module;
			auto* data = module->dataToJson();
			json_object_set_new(data, "flip", json_boolean(tick == 31 || tick == 75));
			module->dataFromJson(data);
			json_decref(data);
		}
		if (tick == 40) source->ReleaseSender();
		if (tick == 55) source->SetSenderName(sourceName.c_str());
		int w = tick < 20 ? 320 : 640, h = 180;
		pixels.resize(w*h*4);
		result.resize(w*h*4);
		for (int i = 0; i < w*h; ++i) {
			pixels[4*i] = i%w;
			pixels[4*i+1] = i/w;
			pixels[4*i+2] = tick < 55 ? 221 : 17;
			pixels[4*i+3] = 125;
		}
		if ((tick < 40 || tick >= 55) && !source->SendImage(pixels.data(), w, h)) {
			APP->window->close();
			return;
		}
		bool ok = sink->ReceiveImage(result.data());
		bool changed = sink->IsUpdated();
		if ((tick == 36 || tick == 80) && ok) {
			bool flipped = true;
			for (int y = 0; y < h; ++y)
				flipped &= !memcmp(result.data()+4*w*y, pixels.data()+4*w*(h-1-y), 4*w);
			fprintf(stderr, "%s flip verified: %d\n", tick == 36 ? "Send" : "Receive", flipped);
			matches += flipped;
		}
		if (tick%10 == 0 || tick == 49) {
			fprintf(stderr,"tick %d, received %d, size %u x %u, match %d, cpu %d\n",tick,ok,sink->GetSenderWidth(),sink->GetSenderHeight(),pixels==result,source->GetCPU());
			if (tick == 49) matches += !ok;
			if ((tick==10 || tick==30 || tick==70) && ok && !changed && pixels==result) matches++;
		}
		if (tick == 86) APP->engine->bypassModule(output->module, true);
		if (tick == 93) {
			fprintf(stderr, "Bypassed sender disconnected: %d\n", !ok);
			matches += !ok;
			APP->engine->bypassModule(output->module, false);
		}
		if (tick == 106) {
			passed = matches == 7 && ok && !changed && pixels == result;
			fprintf(stderr, "Checks %d/7, restored RGBA match: %d\n", matches, pixels == result);
			sink->ReleaseReceiver();
			source->ReleaseSender();
			sink->Release();
			source->Release();
			APP->window->close();
		}
	}
};

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    settings::devMode = true;
    asset::systemDir = argv[1];
    asset::userDir = argv[2];
    system::init();
    system::resetFpuFlags();
    asset::init();
    logger::init();
    random::init();
    string::init();
    settings::init();
    settings::load();
    network::init();
    audio::init();
    rtaudioInit();
    midi::init();
    rtmidiInit();
    keyboard::init();
    gamepad::init();
    midiloopback::init();
    plugin::init();
    app::browserInit();
    library::init();
    ui::init();
    window::init();

    auto* test = new Context;
    contextSet(test);
    test->midiLoopbackContext = new midiloopback::Context;
    test->engine = new engine::Engine;
    test->event = new widget::EventState;
    test->history = new history::State;
    test->scene = new app::Scene;
    test->event->rootWidget = test->scene;
    test->patch = new patch::Manager;
    test->window = new window::Window;
    test->engine->setSampleRate(48000.f);

    SpoutProbe* probe = nullptr;
    {
        probe = new SpoutProbe;

        test->scene->addChild(probe);
    }
    test->window->run();
    bool passed = !probe || probe->passed;

    delete test;
    contextSet(nullptr);
    window::destroy();
    ui::destroy();
    library::destroy();
    midi::destroy();
    audio::destroy();
    plugin::destroy();
    network::destroy();
    settings::destroy();
    logger::destroy();
    return passed ? 0 : 1;
}
