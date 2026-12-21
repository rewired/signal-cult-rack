// Test-only plugin. Run exclusively with the isolated profile created by run.ps1.
#include <sc/ui.hpp>
#include <array>
#include <fstream>

using namespace rack;
static Plugin* pluginInstance;

struct Probe : sc::ModuleBase {
    sc::AttributeMapping mapping{"index"};
    Probe() {
        config(3, 1, 1, 0);
        configParam(0, 0.f, 1.f, .5f, "Base");
        configParam(1, -1.f, 1.f, .2f, "CV Influence", "%", 0.f, 100.f);
        configParam(2, -1.f, 1.f, -.4f, "Attribute Amount", "%", 0.f, 100.f);
        configInput(0, "CV");
        configOutput(0, "Test voltage");
        for (auto* q : paramQuantities)
            q->smoothEnabled = false;
    }
    void process(const ProcessArgs&) override { outputs[0].setVoltage(2.5f); }
    json_t* dataToJson() override {
        auto* j = ModuleBase::dataToJson();
        json_object_set_new(j, "rotation", sc::attributeToJson(mapping));
        return j;
    }
    void dataFromJson(json_t* j) override {
        ModuleBase::dataFromJson(j);
        mapping = sc::attributeFromJson(json_object_get(j, "rotation"));
    }
};

struct ProbeWidget : app::ModuleWidget {
    sc::ui::AttributeSwitch* toggle = new sc::ui::AttributeSwitch;
    sc::ui::AttributeBinding binding;
    Probe* probe;
    engine::Cable* cable = nullptr;
    int frame = 0;
    int failures = 0;
    std::ofstream log;

    explicit ProbeWidget(Probe* m) : probe(m) {
        setModule(m);
        box.size = {180, 380};
        sc::ui::addPanelBrand(*this, pluginInstance, "attribute test", 42);
        sc::ui::addPanelScrews(*this, m);
        toggle->box.pos = {80, 52};
        addChild(toggle);
        addChild(new sc::ui::Caption({15, 52}, {60, 19}, "INFLUENCE"));
        addChild(new sc::ui::Caption({80, 88}, {40, 12}, "ROTATE"));
        addChild(new sc::ui::SectionCard({127, 286}, {42, 55}, sc::ui::SectionCard::Kind::Output));
        addChild(new sc::ui::Caption({128, 320}, {40, 16}, "TEST", 8.f, true));
        addInput(createInputCentered<sc::ui::InputPort>({31, 100}, m, 0));
        addOutput(createOutputCentered<sc::ui::OutputPort>({148, 307}, m, 0));
        binding = sc::ui::bindAttribute(toggle->layer, m,
            [](Probe* p) { return p->mapping; },
            [](Probe* p, const sc::AttributeMapping& a) { p->mapping = a; },
            [](Probe*) { return std::vector<sc::AttributeDescriptor>{{"index","Index"},{"random","Random"}}; });
        auto cv = [m] { return m ? m->params[1].getValue() * m->inputs[0].getVoltage() / 5.f : 0.f; };
        sc::ui::addAttributeKnobPair(*this, {62, 100}, m, 0, 1, 2, binding,
            [m] {
                sc::ui::CvKnobVisualState s;
                if (m) {
                    s.baseNorm = m->params[0].getValue();
                    s.cvConnected = m->inputs[0].isConnected();
                    auto r = sc::ui::evaluateCvModulation(s.baseNorm, m->params[1].getValue(),
                                                          m->inputs[0].getVoltage(), -5, 5, false);
                    s.spanLow = r.spanLow;
                    s.spanHigh = r.spanHigh;
                    s.liveNorm = r.liveNorm;
                }
                return s;
            }, []() -> const sc::AccentSpec& { return sc::kSignalCultRed; }, cv);
        auto* caption = new sc::ui::AttributeCaption(binding, [m] {
            return m ? string::f("%+.0f%%", m->params[1].getValue() * 100.f) : "";
        }, [m] { return m ? m->params[2].getValue() : 0.f; });
        caption->box.pos = {81, 100};
        addChild(caption);
        if (m && std::getenv("SC_ATTRIBUTE_PROBE"))
            log.open(asset::user("probe.txt"));
    }

    void draw(const DrawArgs& args) override {
        const auto palette = sc::surfacePalette(settings::preferDarkPanels);
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0, 0, box.size.x, box.size.y);
        nvgFillColor(args.vg, palette.panelTop);
        nvgFill(args.vg);
        ModuleWidget::draw(args);
    }
    void check(bool passed, const char* name) {
        failures += !passed;
        log << (passed ? "PASS " : "FAIL ") << name << std::endl;
    }
    std::array<float, 3> values() {
        // Native knobs enable smoothing on initialization. Check the target, not a racing audio sample.
        auto& q = probe->paramQuantities;
        return {q[0]->getValue(), q[1]->getValue(), q[2]->getValue()};
    }
    Widget* click(math::Vec pos) {
        widget::EventContext ctx;
        ButtonEvent e{};
        e.context = &ctx;
        e.pos = pos;
        e.action = GLFW_PRESS;
        e.button = GLFW_MOUSE_BUTTON_LEFT;
        onButton(e);
        return ctx.target;
    }
    void drag(int id) {
        auto before = values();
        auto* target = click({id ? 75.f : 62.f, 100.f});
        check(target == getParam(id), "native hit target");
        if (target != getParam(id))
            return;
        DragStartEvent start{};
        target->onDragStart(start);
        DragMoveEvent move{};
        move.mouseDelta = {0, -18};
        for (int i = 0; i < 3; ++i)
            target->onDragMove(move);
        target->onDragEnd(DragEndEvent{});
        auto after = values();
        log << "Param " << id << " " << before[id] << " -> " << after[id] << std::endl;
        check(after[id] > before[id] && after[(id+1)%3] == before[(id+1)%3] &&
              after[(id+2)%3] == before[(id+2)%3], "independent vertical drag");
        if (after != before) {
            APP->history->undo();
            check(values() == before, "parameter undo");
            APP->history->redo();
            check(values() == after, "parameter redo");
        }
        target->onDoubleClick(DoubleClickEvent{});
        check(values()[id] == probe->paramQuantities[id]->getDefaultValue(), "native reset");
    }
    void capture(int run) {
        auto* vg = APP->window->fbVg;
        auto* fb = nvgluCreateFramebuffer(vg, 360, 760, 0);
        check(fb != nullptr, "Rack framebuffer");
        if (!fb)
            return;
        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        nvgluBindFramebuffer(fb);
        glViewport(0, 0, 360, 760);
        glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        nvgBeginFrame(vg, 180, 380, 2);
        DrawArgs args{};
        args.vg = vg;
        args.clipBox = math::Rect({}, box.size);
        args.fb = fb;
        draw(args);
        drawLayer(args, 1);
        nvgEndFrame(vg);
        nvgluBindFramebuffer(fb);
        std::vector<char> pixels(360 * 760 * 4);
        glReadPixels(0, 0, 360, 760, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        std::ofstream(asset::user(std::to_string(run) + ".rgba"), std::ios::binary)
            .write(pixels.data(), pixels.size());
        nvgluBindFramebuffer(nullptr);
        nvgluDeleteFramebuffer(fb);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    }
    void step() override {
        ModuleWidget::step();
        if (!log.is_open() || ++frame < 20)
            return;
        const int run = (frame - 20) / 8;
        const int phase = (frame - 20) % 8;
        if (run == 8) {
            ui::Menu menu;
            binding.menu(&menu);
            for (auto* child : menu.children) {
                auto* item = dynamic_cast<ui::MenuItem*>(child);
                if (item && item->text == "Random")
                    item->onAction(ActionEvent{});
            }
            check(probe->mapping.source == "random", "source assignment");
            APP->history->undo();
            check(probe->mapping.source == "index", "mapping undo");
            APP->history->redo();
            check(probe->mapping.source == "random", "mapping redo");
            auto* data = probe->toJson();
            Probe copy;
            copy.model = probe->model;
            copy.fromJson(data);
            check(copy.mapping == probe->mapping, "mapping reload");
            binding.write({"unknown"});
            const auto* amount = static_cast<sc::ui::InfluenceRingKnob*>(getParam(2));
            check(!amount->stateFn().cvConnected && binding.read().source == "unknown",
                  "missing source retained with neutral span");
            json_decref(data);
            log << "Failures " << failures << std::endl;
            log.close();
            APP->window->close();
            return;
        }
        const bool attr = run & 1;
        const bool connected = run & 2;
        if (phase == 0) {
            settings::preferDarkPanels = run & 4;
            log << "dark=" << settings::preferDarkPanels << " CV=" << connected << " ATTR=" << attr << std::endl;
            if (connected) {
                cable = new engine::Cable;
                cable->inputModule = cable->outputModule = probe;
                cable->inputId = cable->outputId = 0;
                APP->engine->addCable(cable);
            }
            auto before = values();
            click({attr ? 140.f : 94.f, 60.f});
            check(toggle->layer->editing == attr && values() == before, "switch preserves all parameters");
        }
        if (phase == 4) {
            capture(run);
            auto* ring = static_cast<sc::ui::InfluenceRingKnob*>(getParam(attr ? 2 : 1));
            const auto s = ring->stateFn();
            if (connected)
                check(probe->inputs[0].getVoltage() == 2.5f, "engine cable carries 2.5 V");
            check(ring->visible && !getParam(attr ? 1 : 2)->visible, "one active ring");
            check(probe->inputs[0].isConnected() == connected && s.cvConnected == (attr || connected)
                && s.hideLiveDot == attr, "span and dot state");
            drag(0);
            drag(attr ? 2 : 1);
        }
        if (phase == 7 && cable) {
            APP->engine->removeCable(cable);
            delete cable;
            cable = nullptr;
        }
    }
};

void init(Plugin* p) {
    pluginInstance = p;
    p->addModel(createModel<Probe, ProbeWidget>("Probe"));
}
