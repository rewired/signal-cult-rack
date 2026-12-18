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

struct TakeProbe : widget::Widget {
 int tick=0; bool passed=false; std::string path;
 void step() override {
  if(++tick==1) {
   auto* lab=APP->engine->getModule(3);
   if (!lab || lab->params[0].getValue()!=0 || lab->params[1].getValue()!=0) {
     APP->window->close(); return;
   }
   INFO("Take patch stopped. RUN=0 RST=0");
 }
 if (!APP->engine->getMasterModule()) APP->engine->stepBlock(800);
 if(tick<1500 && !std::ifstream(asset::user("result.txt")))return;
 APP->patch->saveAutosave();
 passed=APP->engine->getModuleIds().size()==std::stoul(path);
 APP->window->close();
 }
};
int main(int argc, char** argv) {
    if (argc != 5) return 2;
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
    test->engine->setSampleRate(48000.f);test->patch->launch(argv[3]);

    TakeProbe* probe = nullptr;
    if (std::string(argv[4]) != "manual") {
        probe = new TakeProbe;
        probe->path=argv[4];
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
