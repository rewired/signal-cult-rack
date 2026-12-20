#include <rack.hpp>
#include <sc/ui.hpp>

void registerAudio(rack::Plugin*);
void registerVideo(rack::Plugin*);
void registerLink(rack::Plugin*);

#ifdef _WIN32
__declspec(dllexport)
#endif
void init(rack::Plugin* plugin) {
    registerAudio(plugin);
    registerVideo(plugin);
    registerLink(plugin);
}
