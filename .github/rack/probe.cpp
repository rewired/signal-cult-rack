#include <rack.hpp>
#include <cstdlib>
using namespace rack;

#ifdef __APPLE__
void toggleSoftwareFallback();
#endif

void init(Plugin*) {
#ifdef __APPLE__
    if (std::getenv("SC_TEST_SOFTWARE_GL"))
        toggleSoftwareFallback();
#endif
}

void destroy() {
#ifdef __APPLE__
    if (std::getenv("SC_TEST_SOFTWARE_GL"))
        toggleSoftwareFallback();
#endif
}

json_t* settingsToJson() {
    INFO("SC probe: settings save");
    if (APP && APP->scene && APP->window && std::getenv("SC_TEST_LIVE")) {
        INFO("SC probe: Rack scene ready");
        APP->window->close();
    }
    return json_object();
}
