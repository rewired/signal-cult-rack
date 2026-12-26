namespace driftio {
template <bool input> struct PolyPanel : app::ModuleWidget {
    using Unit = PolyUnit<input>;
    explicit PolyPanel(Unit* m) {
        setModule(m);
        std::string file = input ? "res/DriftInPoly" : "res/DriftOutPoly";
        setPanel(createPanel(asset::plugin(pluginInstance, file + ".svg"),
                             asset::plugin(pluginInstance, file + "-dark.svg")));
        sc::ui::addPanelBrand(*this, pluginInstance, input ? "drift in" : "drift out", 14, 88, false);
        sc::ui::addPanelScrews(*this, m);
        sc::ui::addDockLight(*this, m ? &m->connected : nullptr, !input);
        auto caption = [&](float x, float y, float w, std::string text, bool inverse = false) {
            addChild(new sc::ui::Caption({x, y}, {w, 13}, text, 8.5f, inverse));
        };
        caption(85, 15, 28, "POLY");
        caption(8, 55, 104, "POLY  x8", !input);
        caption(8, 327, 104, "8 BUSES", !input);
        caption(14, 364, 92, "SIGNAL CULT");
        for (int i = 0; i < 8; i++) {
            float y = panel::row(i);
            if (input)
                addInput(createInputCentered<sc::ui::InputPort>({22, y}, m, i));
            else
                addOutput(createOutputCentered<sc::ui::OutputPort>({98, y}, m, i));
            auto b = new sc::ui::PanelActionButton;
            b->box = Rect(input ? 47 : 11, y - 10, 62, 20);
            b->chevron = sc::ui::PanelIcon(pluginInstance, "expand_more");
            b->accent = []() { return sc::displayAccent(sc::productAccent(sc::ProductId::Audio)); };
            auto route = [m, i]() {
                if (!m)
                    return i;
                int ids[8];
                m->mapping(ids);
                return ids[i];
            };
            b->value = [route]() { return std::string(Unit::routes[route()].code); };
            b->hint = [route]() { return std::string(Unit::routes[route()].name) + " / channels 1-8"; };
            b->activate = [m, i]() {
                if (!m)
                    return;
                int ids[8];
                m->mapping(ids);
                auto menu = createMenu();
                for (int j = 0; j < Unit::count; j++) {
                    bool used = std::find(ids, ids + 8, j) != ids + 8;
                    menu->addChild(createMenuItem(
                        Unit::routes[j].name, CHECKMARK(ids[i] == j),
                        [id = m->id, i, j]() {
                            auto unit = sc::findModule<Unit>(id);
                            if (!unit)
                                return;
                            int current[8];
                            unit->mapping(current);
                            if (std::find(current, current + 8, j) != current + 8)
                                return;
                            auto h = new history::ParamChange;
                            h->moduleId = id;
                            h->paramId = i;
                            h->name = "assign Drift bus";
                            h->oldValue = unit->params[i].getValue();
                            h->newValue = j;
                            unit->params[i].setValue(j);
                            APP->history->push(h);
                        },
                        used && ids[i] != j));
                }
            };
            addChild(b);
        }
    }
};
} // namespace driftio
