// Included inside namespace score.
inline std::string number(int64_t id) {
    return "#" + std::to_string(id % 10000);
}
inline std::string inlet(int i) {
    return i == 0 ? "IN" : i < 0 ? "--" : i == bus ? "BUS" : rack::string::f("%02d", i);
}
inline void change(int64_t id, Edit next) {
    if (auto m = sc::findModule<Score>(id)) {
        auto old = m->edit;
        if (!(old.graph == next.graph) && old.textCode == next.textCode)
            next.textCode.clear();
        if (m->apply(next))
            sc::pushPropertyAction<Score, Edit>(m, "Edit Score graph", old, next,
                                                [](Score* s, const Edit& v) { s->apply(v); });
    }
}
inline void option(ui::Menu* menu, int64_t id, const std::string& label, Edit next) {
    menu->addChild(createMenuItem(label, "", [=] { change(id, next); }));
}
inline void routes(ui::Menu* menu, int64_t id) {
    auto m = sc::findModule<Score>(id);
    if (!m)
        return;
    auto next = m->edit;
    menu->addChild(createMenuLabel("Score " + std::to_string(id) + " / transport owner"));
    for (int i = 0; i < Follow; ++i) {
        next.mode = i;
        next.source = -1;
        option(menu, id, modes[i], next);
    }
    menu->addChild(createMenuLabel("Receive notes, value and transport / 1 sample per hop"));
    for (auto other : APP->engine->getModuleIds()) {
        auto s = sc::findModule<Score>(other);
        if (!s || other == id)
            continue;
        bool blocked = false;
        for (int hops = 0; s && s->edit.mode == Follow; ++hops) {
            if (hops >= 15 || s->edit.source == id) {
                blocked = true;
                break;
            }
            s = sc::findModule<Score>(s->edit.source);
        }
        next.mode = Follow;
        next.source = other;
        auto label = "Score " + number(other) + " / " + std::to_string(other);
        menu->addChild(createMenuItem(
            label,
            blocked                   ? "Cycle / limit"
            : m->edit.source == other ? "Connected"
                                      : "",
            [=] { change(id, next); }, blocked));
    }
    menu->addChild(
        createSubmenuItem("BUS value / 1 sample delay",
                          m->edit.remote < 0 ? "Default" : number(m->edit.remote), [id](ui::Menu* list) {
                              if (auto target = sc::findModule<Score>(id)) {
                                  auto choice = target->edit;
                                  choice.remote = -1;
                                  option(list, id, "Use transport source or zero", choice);
                                  for (auto other : APP->engine->getModuleIds())
                                      if (sc::findModule<Score>(other)) {
                                          choice.remote = other;
                                          option(list, id, "CV from Score " + number(other), choice);
                                      }
                              }
                          }));
    menu->addChild(createMenuLabel("Sending to"));
    for (auto other : APP->engine->getModuleIds()) {
        auto s = sc::findModule<Score>(other);
        if (s && s->edit.mode == Follow && s->edit.source == id)
            menu->addChild(createMenuLabel("Notes + clock to " + std::to_string(other)));
        if (s && s->edit.remote == id)
            menu->addChild(createMenuLabel("Delayed CV to " + std::to_string(other)));
    }
}
#include "studio.hpp"
struct Screen : widget::OpaqueWidget {
    Score* m = nullptr;
    void onButton(const ButtonEvent& e) override {
        if (!m || e.action != GLFW_PRESS || e.button != GLFW_MOUSE_BUTTON_LEFT)
            return;
        e.consume(this);
        auto id = m->id;
        float y = e.pos.y;
        if (y < 55)
            routes(createMenu(), id);
        else if (y < 224)
            openStudio(id);
        else {
            m->keep();
        }
    }
    void draw(const DrawArgs& args) override {
        auto vg = args.vg;
        float w = box.size.x;
        auto a = sc::displayAccent(m ? m->getAccentIndex() : 4);
        auto ink = sc::surfacePalette(true);
        auto rect = [&](float x, float y, float width, float height, NVGcolor color) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y, width, height, 3);
            nvgFillColor(vg, color);
            nvgFill(vg);
        };
        rect(0, 0, w, box.size.y, ink.displayGlass);
        if (!APP->window->uiFont)
            return;
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        auto label = [&](float x, float y, const std::string& str, NVGcolor c, float size = 11) {
            nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, c);
            nvgFontSize(vg, size);
            nvgText(vg, x, y, str.c_str(), nullptr);
        };
        Edit edit = m ? m->edit : Edit{};
        auto& g = edit.graph;
        label(10, 14, m ? "SCORE  " + number(m->id) : "SCORE", a);
        label(128, 14, m && m->transport ? "PLAY" : "STOP", ink.mutedInk, 10);
        int mask = m ? m->lanes.load() : 0;
        for (int i = 0; i < voices; ++i)
            rect(10 + i * 10.75f, 247, 8, 4, mask & (1 << i) ? a : ink.divider);
        rect(6, 27, w - 12, 24, ink.panelTop);
        label(12, 39, edit.mode == Follow ? "Receive  " + number(edit.source) : modes[edit.mode],
              ink.panelInk);
        label(w - 25, 39, "+", a, 14);
        rect(6, 57, w - 12, 26, a);
        label(18, 70, "OPEN STUDIO    /    PATCH + CODE", ink.displayGlass, 10);
        int row = 0;
        for (int i = 1; i <= slots && row < 4; ++i)
            if (edit.present(i)) {
                int y = 97 + row++ * 21;
                label(11, y, inlet(i), a, 10);
                label(35, y, names[g.nodes[i - 1].op], ink.panelInk);
                label(135, y, "< " + inlet(g.nodes[i - 1].src), ink.mutedInk, 10);
            }
        int part = m ? m->section.load() : 0;
        string caption = part < int(edit.sections.size()) ? edit.sections[part].first : edit.title;
        label(10, 178, caption.substr(0, 16), a, 10);
        label(112, 178, "OUT " + inlet(g.notes) + "/" + inlet(g.cv), ink.mutedInk, 9);
        rect(5, 187, w - 10, 36, ink.panelTop);
        int used = 0, index = 0;
        for (int i = 0; i < slots; ++i)
            if (g.nodes[i].op == Macro) {
                used |= 1 << (g.nodes[i].arg - 1);
                index = i;
            }
        if (!used)
            label(12, 205, "Add Macro in Studio", ink.mutedInk, 10);
        else if (used == 1) {
            label(34, 205, "M1   " + edit.ids[index + 1].substr(0, 13), a);
            label(142, 205, rack::string::f("%.0f%%", m->params[Score::MacroBase].getValue() * 100), ink.panelInk, 10);
        } else {
            for (int i = 0; i < 8; ++i)
                if (used & (1 << i))
                    label(13 + i * 22, 193, "M" + std::to_string(i + 1), a, 8);
        }
        label(10, 236, "KEEP   " + std::to_string(m ? m->events.load() : 0), a);
        label(96, 236, "SAVED   " + std::to_string(m ? m->kept.size : 0), ink.mutedInk, 10);
        const char* status[] = {"",
                                "Missing source",
                                "Keep a take first",
                                "Capture overflow",
                                "Invalid input",
                                "Route cycle / limit"};
        std::string msg = m ? m->warning : "";
        if (msg.empty() && m)
            msg = status[m->state.load()];
        if (msg.empty())
            msg = rack::string::f("%02d held      %4.2f V", m ? m->held.load() : 0,
                                  m ? 10.f * m->level.load() : 0.f);
        label(10, 262, msg, ink.panelInk);
        rect(10, 278, w - 20, 5, ink.panelTop);
        if (m && m->level > 0)
            rect(10, 278, (w - 20) * m->level.load(), 5, a);
    }
};
struct Panel : sc::ui::PanelBase {
    Trimpot* knobs[8]{};
    void step() override {
        int used = 0;
        if (auto* m = static_cast<Score*>(module))
            for (auto& n : m->edit.graph.nodes)
                if (n.op == Macro)
                    used |= 1 << (n.arg - 1);
        for (int i = 0; i < 8; ++i) {
            knobs[i]->setVisible(used & (1 << i));
            knobs[i]->box.pos.y = (used == 1 ? 254.f : 260.f) - knobs[i]->box.size.y / 2;
        }
        sc::ui::PanelBase::step();
    }
    explicit Panel(Score* m) {
        setModule(m);
        initPanel(pluginInstance, "res/Score.svg", "res/Score-dark.svg", m, "SCORE", 13);
        auto chrome = new sc::ui::ThemeFramebuffer;
        chrome->box.size = box.size;
        addChild(chrome);
        using Card = sc::ui::SectionCard;
        chrome->addChild(new Card({6, 47}, {43, 197}, Card::Kind::Input));
        chrome->addChild(new Card({251, 47}, {43, 159}, Card::Kind::Output));
        auto text = [&](float x, float y, const char* s, bool out = false) {
            chrome->addChild(new sc::ui::Caption({x - 22, y - 5}, {44, 10}, s, 8, out));
        };
        const char* in[] = {"V/OCT", "GATE", "VEL", "RUN", "RST"};
        for (int i = 0; i < 5; ++i) {
            float y = 72 + 39 * i;
            text(27, y - 17, in[i]);
            addInput(createInputCentered<sc::ui::InputPort>({27, y}, m, i));
            if (i < 4) {
                text(272, y - 17, i == 3 ? "CV" : in[i], true);
                addOutput(createOutputCentered<sc::ui::OutputPort>({272, y}, m, i));
            }
        }
        text(27, 263, "RUN");
        text(27, 308, "RST");
        addParam(createParamCentered<VCVLatch>({27, 283}, m, Score::Run));
        addParam(createParamCentered<VCVButton>({27, 328}, m, Score::Reset));
        auto view = new Screen;
        view->m = m;
        view->box = {{55, 49}, {190, 295}};
        addChild(view);
        for (int i = 0; i < 8; ++i)
            addParam(knobs[i] = createParamCentered<Trimpot>({74.f + i * 22.f, 260}, m, Score::MacroBase + i));
    }
    void appendContextMenu(ui::Menu* menu) override {
        PanelBase::appendContextMenu(menu);
        if (!module)
            return;
        int64_t id = module->id;
        menu->addChild(createSubmenuItem("Send to Drift", "", [id](ui::Menu* list) {
            auto m = sc::findModule<Score>(id);
            if (!m)
                return;
            Plan plan;
            Transfer phrase;
            auto error = compileDocument(m->edit, plan);
            if (error.empty())
                error = phrase.read(plan);
            if (m->transport || m->params[Score::Run].getValue() >= .5f)
                error = "Stop Score first";
            if (!error.empty()) {
                list->addChild(createMenuLabel(error));
                return;
            }
            driftDestinations(list, phrase, [id, revision = m->revision](const std::string& msg) {
                auto source = sc::findModule<Score>(id);
                if (!source)
                    return false;
                bool ok = source->revision == revision && !source->transport &&
                          source->params[Score::Run].getValue() < .5f;
                source->warning = ok ? msg : "Score changed. Retry";
                return ok;
            });
        }));
        routes(menu, id);
        menu->addChild(createMenuItem("Open studio", "", [id] { openStudio(id); }));
        menu->addChild(createMenuItem("New chance seed", "", [id] {
            if (auto m = sc::findModule<Score>(id)) {
                auto next = m->edit;
                next.graph.seed = random::u32() % 1000000000;
                change(id, next);
            }
        }));
        menu->addChild(createMenuItem("Reset graph", "", [id] {
            if (auto m = sc::findModule<Score>(id)) {
                auto next = m->edit;
                static_cast<Document&>(next) = Document{};
                change(id, next);
            }
        }));
    }
};
