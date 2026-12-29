#include "../shared/plugin.hpp"
#include "panel.hpp"

namespace rift {
struct Panel : sc::ui::PanelBase {
    explicit Panel(Rift* m) {
        setModule(m);
        initPanel(pluginInstance, "res/Rift.svg", "res/Rift-dark.svg", m, "STRANGE PACT", 13);
        Layout{*this, m, pluginInstance}.build();
    }
};
} // namespace rift
void registerRift(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<rift::Rift, rift::Panel>("Rift"));
}
