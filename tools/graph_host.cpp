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

extern "C" __declspec(dllimport) void* __stdcall GetProcAddress(void*, const char*);
using GraphJob = int(*)(const char*,const char*,const char*);

int main(int argc, char** argv) {
    if (argc != 8) return 2;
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
    // No hardware driver or wall-clock engine in an offline job.
    midi::init();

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

    // No RtAudio driver is registered. Clear any master ID persisted in the patch.
    test->engine->setMasterModule(nullptr);
    glfwMakeContextCurrent(test->window->win);
    auto* sc = plugin::getPlugin("SignalCultVideo");
    auto job = sc ? reinterpret_cast<GraphJob>(GetProcAddress(sc->handle,"graphJob")) : nullptr;
    bool passed = job && test->engine->getModuleIds().size()==std::stoul(argv[6])
        && test->engine->getNumCables()==std::stoul(argv[7])
        && job(argv[3],argv[4],argv[5])==0;
    if (!passed) WARN("Graph job failed or patch incomplete");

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
