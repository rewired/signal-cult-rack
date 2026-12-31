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
#include "files.hpp"
inline void useExample(int64_t id, const Example& e) {
    auto m = sc::findModule<Score>(id);
    if (!m)
        return;
    if (m->pending) {
        m->warning = "Apply or revert the draft first";
        return;
    }
    // Parse against an empty document, so the example gets its own layout.
    Edit next = m->edit;
    Document blank;
    blank.graph.nodes.fill(Node{});
    static_cast<Document&>(next) = Reader(blank).read(e.code);
    // One undo step restores the previous score and its knobs.
    auto action = new history::ModuleChange;
    action->name = "load Score example";
    action->moduleId = id;
    action->oldModuleJ = m->toJson();
    m->apply(next);
    for (int i = 0; i < 8; ++i)
        m->params[Score::MacroBase + i].setValue(i < 2 ? e.knobs[i] : 1.f);
    action->newModuleJ = m->toJson();
    APP->history->push(action);
}
inline void exampleMenu(ui::Menu* menu, int64_t id) {
    menu->addChild(createMenuLabel("Replaces this score / Undo restores it"));
    for (auto& e : examples)
        menu->addChild(createMenuItem(e.name, e.hint, [id, &e] { useExample(id, e); }));
}
inline void option(ui::Menu* menu, int64_t id, const std::string& label, Edit next) {
    menu->addChild(createMenuItem(label, "", [=] { change(id, next); }));
}
inline void routes(ui::Menu* menu, int64_t id) {
    auto m = sc::findModule<Score>(id);
    if (!m)
        return;
    auto pick = [id](int mode, int64_t source) {
        if (auto host = sc::findModule<Score>(id)) {
            auto next = host->edit;
            next.mode = mode;
            next.source = source;
            change(id, next);
        }
    };
    auto local = [&](int mode) {
        bool offline = (mode == InputA || mode == InputB) && !m->hasIn.load();
        menu->addChild(createCheckMenuItem(modes[mode], offline ? "Offline" : mode == Live ? "Local" : (mode == InputA || mode == InputB) ? "score in" : "",
            [id, mode] {
                auto host = sc::findModule<Score>(id);
                return host && host->edit.mode == mode;
            }, [=] { pick(mode, -1); }, offline));
    };
    menu->addChild(createMenuLabel("Input source"));
    for (int mode : {Live, InputA, InputB, Loop})
        local(mode);
    menu->addChild(createMenuLabel("Receive from"));
    bool found = false;
    for (auto other : APP->engine->getModuleIds()) {
        auto s = sc::findModule<Score>(other);
        if (!s || other == id)
            continue;
        found = true;
        auto label = "score " + number(other) + " / " + s->edit.title;
        bool blocked = false;
        for (int hops = 0; s && s->edit.mode == Follow; ++hops) {
            if (hops >= 15 || s->edit.source == id) {
                blocked = true;
                break;
            }
            s = sc::findModule<Score>(s->edit.source);
        }
        menu->addChild(createCheckMenuItem(label, blocked ? "Cycle / limit" : "",
            [id, other] {
                auto host = sc::findModule<Score>(id);
                return host && host->edit.mode == Follow && host->edit.source == other;
            }, [=] { pick(Follow, other); }, blocked));
    }
    if (!found)
        menu->addChild(createMenuLabel("No other score in this patch"));
    menu->addChild(createMenuLabel("Demo"));
    local(Demo);
}
inline void busRoutes(ui::Menu* menu, int64_t id) {
    auto m = sc::findModule<Score>(id);
    if (!m) return;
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
#include "rack_panels.hpp"
struct Panel : BankPanel {
    unsigned named = ~0u;
    void step() override {
        if (auto* m = static_cast<Score*>(module)) {
            if (m->saveGesture.exchange(false)) m->keep();
            if (named != m->revision) {
                named = m->revision;
                for (int i = 0; i < 8; ++i)
                    m->getParamQuantity(Score::MacroBase+i)->name = "Macro " + std::to_string(i+1);
                for (int i = 0; i < slots; ++i) {
                    const auto& n = m->edit.graph.nodes[i];
                    if (n.op == Macro) m->getParamQuantity(Score::MacroBase+n.arg-1)->name = m->edit.ids[i+1];
                }
            }
        }
        PanelBase::step();
    }
    explicit Panel(Score* m) {
        begin(m, "Score", "score");
        sc::ui::addDockLight(*this, m ? &m->hasIn : nullptr, true);
        sc::ui::addDockLight(*this, m ? &m->hasOut : nullptr, false);
        label(76,61,"POLY IN");
        label(19,104,"1");
        label(173,60,"SOURCE");
        card(7,76,138,83);
        card(7,175,138,75);
        card(7,273,138,75);
        input(44,104,Score::Pitch,"V/OCT");
        input(83,104,Score::Gate,"GATE");
        input(122,104,Score::Vel,"VEL");
        for (int i = 0; i < 4; ++i)
            input(25+34*i,142,i ? Score::CvBIn+i-1 : Score::CvIn, "CV "+std::to_string(i+1));
        label(76,169,"PERFORMANCE",false,7.4f);
        const char* actions[] = {"TRANS","CAP","MUT","FRZ","SEC","NEXT"};
        for (int i = 0; i < 6; ++i)
            input(37+39*(i%3),196+38*(i/3),Score::TransIn+i,actions[i]);
        label(76,266,"TRANSPORT");
        input(51,294,Score::ClockIn,"CLK");
        input(101,294,Score::PhaseIn,"PHASE");
        input(51,332,Score::RunIn,"RUN");
        input(101,332,Score::ResetIn,"RST");
        card(153,273,252,75);
        dock(m ? &m->monitor : nullptr, nullptr, false, true);
        outputBank(true);
        auto screen = new Screen;
        screen->m = m;
        screen->box = {{153,78},{252,156}};
        addChild(screen);
        auto source = new sc::ui::PanelActionButton;
        source->box = {{194,47},{103,25}};
        source->chevron = {pluginInstance,"expand_more"};
        source->value = [m]() -> string { return m && m->edit.mode == Follow ?
            "Receive " + number(m->edit.source) : modes[m ? m->edit.mode : Live]; };
        source->activate = [m] { if (m) routes(createMenu(), m->id); };
        source->accent = [m] { return sc::panelAccent(m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio)); };
        addChild(source);
        auto studio = new sc::ui::PanelActionButton;
        studio->box = {{303,47},{102,25}};
        studio->icon = {pluginInstance,"open_in_new"};
        studio->value = [] { return "Open Studio"; };
        studio->accent = source->accent;
        studio->activate = [m] { if (m) openStudio(m->id); };
        addChild(studio);
        addParam(createParamCentered<VCVLatch>({191,254},m,Score::Run));
        addParam(createParamCentered<VCVButton>({271,254},m,Score::Reset));
        addParam(createParamCentered<VCVButton>({351,254},m,Score::Keep));
        label(219,254,"RUN"); label(299,254,"RST"); label(380,254,"KEEP");
        for (int i = 0; i < 8; ++i) {
            float x = 170 + (i%4)*63, y = 294 + (i/4)*38;
            label(x+14,y-16,"M"+std::to_string(i+1));
            input(x,y,Score::MacroIn+i,"");
            sc::ui::addCvKnobPair(*this,{x+29,y},m,Score::MacroBase+i,Score::Influence+i,
                [m,i] {
                    sc::ui::CvKnobVisualState v;
                    v.baseNorm = 1.f;
                    if (m) {
                        auto mod = m->macro(i);
                        v.baseNorm = m->params[Score::MacroBase+i].getValue();
                        v.signedInfluence = m->params[Score::Influence+i].getValue();
                        v.spanLow = mod.spanLow; v.spanHigh = mod.spanHigh; v.liveNorm = mod.liveNorm;
                        v.cvConnected = m->inputs[Score::MacroIn+i].isConnected();
                    }
                    return v;
                }, [m]() -> const sc::AccentSpec& {
                    return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
                });
        }
    }
    void appendContextMenu(ui::Menu* menu) override {
        PanelBase::appendContextMenu(menu);
        if (!module)
            return;
        int64_t id = module->id;
        menu->addChild(createSubmenuItem("Initialize Score", "", [id](ui::Menu* sub) {
            sub->addChild(createMenuLabel("Clears the score, draft and recorded take"));
            sub->addChild(createMenuItem("Reset everything and stop", "", [id]() {
                if (auto* widget = APP->scene->rack->getModule(id))
                    widget->resetAction();
            }));
        }));
        menu->addChild(createMenuItem("Open Score...", "", [id] { scoreFileDialog(id, FileCommand::Open); }));
        menu->addChild(createMenuItem("Save Score As...", "", [id] { scoreFileDialog(id, FileCommand::Save); }));
        menu->addChild(createMenuItem("Save Draft As...", "", [id] { scoreFileDialog(id, FileCommand::Draft); }, !static_cast<Score*>(module)->pending));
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
        menu->addChild(createSubmenuItem("Examples", "", [id](ui::Menu* list) { exampleMenu(list, id); }));
        menu->addChild(createSubmenuItem("Clock and end of phrase", "", [id](ui::Menu* list) {
            // field selects CLK IN, CLK OUT or EOP.
            auto choice = [&](const std::string& label, int field, int value) {
                list->addChild(createCheckMenuItem(
                    label, "",
                    [=] {
                        auto m = sc::findModule<Score>(id);
                        return m && m->clockSettings()[field] == value;
                    },
                    [=] {
                        auto m = sc::findModule<Score>(id);
                        if (!m || m->clockSettings()[field] == value)
                            return;
                        auto old = m->clockSettings(), next = old;
                        next[field] = value;
                        m->setClock(next);
                        sc::pushPropertyAction<Score, Score::ClockSettings>(
                            m, "change Score clock", old, next,
                            [](Score* s, const Score::ClockSettings& v) { s->setClock(v); });
                    }));
            };
            const char* rates[] = {"CLK IN pulses per beat", "CLK OUT pulses per beat"};
            for (int field = 0; field < 2; ++field) {
                list->addChild(createMenuLabel(rates[field]));
                for (int n : {1, 2, 4, 24})
                    choice(std::to_string(n) + (n == 1 ? " / quarter note" : ""), field, n);
            }
            list->addChild(createMenuLabel("EOP fires at the end of"));
            const char* events[] = {"Phrase", "Section", "Arrangement"};
            for (int i = 0; i < 3; ++i)
                choice(events[i], 2, i);
        }));
        menu->addChild(createSubmenuItem("Source", "", [id](ui::Menu* list) { routes(list, id); }));
        busRoutes(menu, id);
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
