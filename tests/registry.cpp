// Check the actual DLL with Rack's Plugin API without opening a second Rack window.
#include <plugin/Plugin.hpp>
#include <plugin/Model.hpp>
#include <cstdio>
#include <set>
#include <windows.h>

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    auto handle = LoadLibraryA(argv[1]);
    if (!handle) {
        std::fprintf(stderr, "LoadLibrary error %lu\n", GetLastError());
        return 2;
    }
    auto init = reinterpret_cast<void (*)(rack::plugin::Plugin*)>(GetProcAddress(handle, "init"));
    if (!init) return 3;
    rack::plugin::Plugin plugin;
    plugin.slug = "SignalCultRack";
    init(&plugin);
    std::set<std::string> expected(argv + 2, argv + argc);
    for (auto* model : plugin.models) {
        if (model->plugin != &plugin || !expected.erase(model->slug)) {
            std::fprintf(stderr, "Unexpected model %s\n", model->slug.c_str());
            return 4;
        }
    }
    for (auto& missing : expected)
        std::fprintf(stderr, "Missing model %s\n", missing.c_str());
    std::printf("Registered %zu models\n", plugin.models.size());
    return expected.empty() ? 0 : 5;
}
