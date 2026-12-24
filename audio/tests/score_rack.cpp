// Test-only replacement for the Score registration unit. Use an isolated Rack profile.
#define registerScore registerUnprobedScore
#include "../src/score/plugin.cpp"
#undef registerScore
#include <fstream>
#include <filesystem>

namespace score {
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

void checkScore(std::ostream& log) {
    auto owner = std::make_unique<Score>();
    auto receiver = std::make_unique<Score>();
    auto& m = *owner;
    auto& b = *receiver;
    m.net = b.net = std::make_shared<Network>();
    m.net->modules[1] = &m;
    Edit follow;
    follow.mode = Follow;
    follow.source = 1;
    follow.tempo = 60;
    require(b.apply(follow), "Receive configuration");
    auto tick = [&](int f) {
        engine::Module::ProcessArgs args{48000, 1.f / 48000, f};
        m.process(args);
        b.process(args);
    };
    m.params[Score::Run].setValue(1);
    auto& phase = m.inputs[Score::PhaseIn];
    phase.channels = 1;
    phase.setVoltage(9.99f);
    tick(0);
    phase.setVoltage(10);
    tick(1);
    tick(2);
    for (auto* s : {&m, &b})
        require(s->outputs[Score::FormOut].getVoltage() > 9.999f &&
                s->outputs[Score::EopOut].getVoltage() == 0, "Early EOP at 10 V");
    phase.setVoltage(0);
    tick(3);
    require(m.outputs[Score::EopOut].getVoltage() == 10 &&
            b.outputs[Score::EopOut].getVoltage() == 0, "Receive latency");
    tick(4);
    require(b.outputs[Score::EopOut].getVoltage() == 10, "Missing received EOP");
    log << "PASS PHASE endpoint, EOP and Receive at half tempo\n";

    phase.channels = 0;
    auto& clk = m.inputs[Score::ClockIn];
    clk.channels = 1;
    Edit e;
    e.graph.nodes.fill(Node{});
    e.graph.nodes[0] = {Macro, -1, 8};
    e.graph.notes = -1;
    e.graph.cv = 1;
    require(m.apply(e), "Macro graph");
    clk.setVoltage(0);
    tick(5);
    clk.setVoltage(10);
    tick(6);
    clk.setVoltage(0);
    for (int f = 7; f <= 49024; ++f) {
        // Change just after the last meter update before the stall.
        if (f == 48002)
            m.params[Score::MacroBase + 7].setValue(.5f);
        tick(f);
    }
    require(m.frames[0].stalled && m.outputs[Score::CvOut].getVoltage() == 5 &&
            m.level.load() == .5f, "Clock hold or meter");
    clk.setVoltage(10);
    tick(49025);
    require(m.tick == 24001, "Clock resume");
    clk.channels = 0;
    tick(49026);
    clk.channels = 1;
    tick(49027);
    require(!m.frames[1].playing, "Reused old clock");
    clk.setVoltage(0);
    tick(49028);
    clk.setVoltage(10);
    tick(49029);
    require(m.clock.period == 0 && m.frames[1].playing, "Cable change period");
    m.setClock({24, 1, 0});
    tick(49030);
    require(!m.clock.seen && !m.frames[0].playing, "PPQN restart");
    log << "PASS clock hold, meter, resume, cable replacement and PPQN\n";

    Edit doc;
    doc.graph.nodes[6] = {Omn};
    doc.omn[7] = "-q\n-q";
    require(m.apply(doc), "Multiline import");
    Take take;
    take.size = 2;
    take.span = 20;
    take.events[0] = {0, 5, 0, 0, 3};
    take.events[1] = {5, 10, 0, 0, 7, true};
    m.store(take);
    auto j = m.dataToJson();
    b.dataFromJson(j);
    require(b.warning.empty() && b.edit.omn[7] == "-q -q" && b.kept.size == 2 &&
            !b.kept.events[0].slide && b.kept.events[1].slide, "Saved program or articulation");
    auto legacy = m.edit.print();
    legacy.replace(legacy.find("-q -q"), 5, "-q\n-q");
    json_object_set_new(j, "program", json_string(legacy.c_str()));
    b.dataFromJson(j);
    require(b.warning.empty() && b.edit.omn[7] == "-q -q", "Old multiline patch");
    const auto old = b.edit;
    b.pending = true;
    b.draft = "previous draft";
    json_object_set_new(j, "draft", json_string("new draft"));
    json_object_del(j, "take");
    b.dataFromJson(j);
    json_decref(j);
    require(b.warning == "Invalid take" && b.pending && b.draft == "previous draft" &&
            b.edit == old && b.kept.size == 2, "Partial document load");
    doc.comments = "//" + std::string(32600, 'x') + "\n";
    require(!m.apply(doc) && m.edit.comments.empty(), "Oversize graph accepted");
    log << "PASS OMN, size limit, saved gestures and atomic load\n";

    CodeField field;
    field.setText(u8"Aä音B");
    require(field.getTextPosition({53, 10}) == 3, "UTF-8 hit test");
    field.cursor = field.selection = 6;
    widget::Widget::SelectKeyEvent key{};
    key.key = GLFW_KEY_LEFT;
    key.action = GLFW_PRESS;
    field.onSelectKey(key);
    require(field.cursor == 3, "UTF-8 cursor");
    key.key = GLFW_KEY_BACKSPACE;
    field.onSelectKey(key);
    require(field.text == u8"A音B" && field.cursor == 1, "UTF-8 backspace");
    log << "PASS UTF-8 editor\n";
}

struct ScoreProbe : Panel {
    using Panel::Panel;
    void step() override {
        Panel::step();
        if (!module)
            return;
        static int frames = 0;
        if (++frames != 10)
            return;
        std::ofstream log(std::filesystem::u8path(asset::user("score-test.txt")));
        try {
            checkScore(log);
            log << "PASS\n";
        } catch (const std::exception& e) {
            log << "FAIL " << e.what() << "\n";
        }
        APP->window->close();
    }
};
}
}
void registerScore(rack::Plugin* p) {
    p->addModel(rack::createModel<score::Score, score::ScoreProbe>("Score"));
}
