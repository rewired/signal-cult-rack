#include "shared/plugin.hpp"

#include "plate.hpp"
void registerHotCathode(rack::Plugin*);
void registerRotor(rack::Plugin*);
void registerNixie(rack::Plugin*);
void registerTension(rack::Plugin*);
void registerRevenant(rack::Plugin*);
void registerTape(rack::Plugin*);
void registerStrangePact(rack::Plugin*);
void registerScore(rack::Plugin*);
void registerOverchoir(rack::Plugin*);
void registerAmpCone(rack::Plugin*);
void registerDrums(rack::Plugin*);
void registerAnalog(rack::Plugin*);
void registerAudio(rack::Plugin* plugin) {
#ifdef SC_COMBINED
    constexpr const char* plateSlug = "Plate4P";
#else
    constexpr const char* plateSlug = "Plate";
#endif
    pluginInstance = plugin;
    registerDrift(plugin);
    registerFilterRite(plugin);
    plugin->addModel(rack::createModel<audioPlates::Plate, audioPlates::Panel>(plateSlug));
    registerScore(plugin);
    registerOverchoir(plugin);
    registerAmpCone(plugin);

    registerStrangePact(plugin);
    registerTape(plugin);
    registerTension(plugin);
    registerRevenant(plugin);
    registerNixie(plugin);
    registerHotCathode(plugin);
    registerRotor(plugin);
    registerAnalog(plugin);
    registerDrums(plugin);
}

#ifndef SC_COMBINED
#ifdef _WIN32
__declspec(dllexport)
#endif
void init(rack::Plugin* plugin) {
    registerAudio(plugin);
}
#endif
