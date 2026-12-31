#include "../shared/plugin.hpp"
#include "panel.hpp"

namespace strangepact {
struct Panel : sc::ui::PanelBase {
    explicit Panel(StrangePact* m) {
        setModule(m);
        initPanel(pluginInstance, "res/StrangePact.svg", "res/StrangePact-dark.svg", m, "STRANGE PACT", 13, 0, true, "SIGNAL CULT AUDIO");
        Layout{*this, m, pluginInstance}.build();
    }
};
} // namespace strangepact
void registerStrangePact(rack::Plugin* plugin) {
    plugin->addModel(rack::createModel<strangepact::StrangePact, strangepact::Panel>("StrangePact"));
}
