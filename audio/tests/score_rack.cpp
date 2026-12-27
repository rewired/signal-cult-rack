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

void checkInitialize() {
    auto owner = std::make_unique<Score>();
    auto& m = *owner;
    auto inserted = m.dataToJson();
    require(!m.active.plan.length && !m.params[Score::Run].getValue(), "New Score is empty and stopped");
    require(m.apply(Edit{}), "Load populated graph");
    auto factory = m.dataToJson();
    Edit changed;
    changed.mode = Demo;
    changed.tempo = 75;
    require(m.apply(changed), "Prepare queued edit");
    m.params[Score::Run].setValue(1);
    m.params[Score::MacroBase].setValue(.2f);
    m.params[Score::Influence].setValue(-1.f);
    m.setClock({24, 12, 1});
    m.setAccentIndex(0);
    m.pending = m.saveGesture = m.transport = m.delayedValid = true;
    m.draft = m.warning = "unfinished";
    m.clock.period = .4;
    m.position = m.tick = 123;
    m.kept.size = m.latest.size = m.loop.size = 1;
    m.playback.send(m.kept);
    m.captured.send(m.latest);
    m.frames[1].playing = true;
    m.onReset({});
    auto after = m.dataToJson();
    require(json_equal(inserted, after), "New Score matches Initialize");
    json_decref(inserted);
    auto checkBlank = [](Score& host) {
        for (int i = 0; i < blocks; ++i)
            require(!host.edit.present(i), "Unexpected block after Initialize");
        require(!host.active.plan.length, "Empty playback graph");
        for (int i = 0; i < endpoints; ++i)
            require(host.active.plan.graph.route(i) == -1, "Unexpected output assignment");
    };
    checkBlank(m);
    auto restored = std::make_unique<Score>();
    restored->dataFromJson(after);
    restored->process({48000, 1.f / 48000, 0});
    require(restored->warning.empty(), "Reload empty score");
    checkBlank(*restored);
    restored->params[Score::Run].setValue(1);
    restored->inputs[Score::Gate].channels = 1;
    restored->inputs[Score::Gate].setVoltage(10.f);
    restored->inputs[Score::Pitch].channels = 1;
    for (int frame = 1; frame <= 128; ++frame) {
        restored->process({48000, 1.f / 48000, frame});
        require(!restored->outputs[Score::GateOut].getVoltage() &&
                !restored->outputs[Score::CvOut].getVoltage(), "Empty graph passes input");
    }
    restored->dataFromJson(factory);
    restored->process({48000, 1.f / 48000, 129});
    require(restored->active.plan.length && restored->edit.present(1), "Restore previous graph");
    json_decref(factory);
    json_decref(after);
    for (auto* q : m.paramQuantities)
        require(m.params[q->paramId].getValue() == q->defaultValue, "Initialize parameters");
    require(!m.pending && !m.saveGesture && m.warning.empty() && m.draft.empty(), "Initialize editor");
    require(!m.transport && !m.position && !m.tick && !m.clock.period && !m.delayedValid &&
            !m.frames[1].playing, "Initialize transport");
    require(!m.latest.size && !m.loop.size && !m.captured.receive(), "Initialize takes");
    m.process({48000, 1.f / 48000, 0});
    require(!m.loop.size && m.active.edit.mode == Live && !m.running, "No stale updates after Initialize");
}

void checkScore(std::ostream& log) {
    checkInitialize();
    {
        auto source = std::make_unique<Score>();
        require(source->apply(Edit{}), "Prepare freeze test");
        source->params[Score::Run].setValue(1);
        auto& frz = source->inputs[Score::FreezeIn];
        frz.channels = 1;
        auto step = [&](int frame) { source->process({48000, 1.f / 48000, frame}); };
        step(0);
        step(1);
        const auto before = source->tick;
        frz.setVoltage(10.f);
        step(2);
        require(source->tick == before && source->freezeGate.isHigh(), "FRZ holds");
        frz.channels = 0;
        step(3);
        step(4);
        require(!source->freezeGate.isHigh() && source->tick > before, "Unplug FRZ resumes playback");
        log << "PASS FRZ unplug\n";
    }
    log << "PASS Score Initialize\n";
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

    auto unit = std::make_unique<Score>();
    auto& host = *unit;
    ScoreIn ins;
    ScoreOut outs;
    host.model = mainModel; ins.model = inputModel; outs.model = outputModel;
    host.id = 11; ins.id = 10; outs.id = 12;
    ins.rightExpander.module = outs.leftExpander.module = &host;
    host.leftExpander.module = &ins;
    host.rightExpander.module = &outs;
    Edit banks;
    static_cast<Document&>(banks) = Reader(banks).read(R"((score "Banks"
        (let chord (poly-in 3)) (let ctl (cv-in 12)) (let hit (gate-in 8))
        (out poly A chord) (out poly H chord) (out cv 4 ctl) (out cv 12 ctl)
        (out trig 1 hit) (out trig 12 hit)))");
    require(host.apply(banks), "Routing");
    host.params[Score::Run].setValue(1);
    for (auto& port : ins.inputs) port.channels = 1;
    ins.inputs[3].setVoltage(1.5f);
    ins.inputs[4].setVoltage(10);
    ins.inputs[13].setVoltage(5);
    ins.inputs[21].setVoltage(10);
    auto step = [&](int f) {
        engine::Module::ProcessArgs args{48000, 1.f / 48000, f};
        ins.process(args); host.process(args); outs.process(args);
        for (auto* sink : {&host.leftExpander, &outs.leftExpander})
            std::swap(sink->consumerMessage, sink->producerMessage);
        require(host.outputs[Score::Cv2+2].getVoltage() == outs.outputs[19].getVoltage(), "CV alignment");
        require(host.outputs[Score::Trig1].getVoltage() == outs.outputs[27].getVoltage(), "Trigger alignment");
    };
    step(0); step(1); step(2);
    require(outs.outputs[9].getVoltage() == 1.5f && outs.outputs[10].getVoltage() == 10 &&
            outs.outputs[19].getVoltage() == 5 && outs.outputs[27].getVoltage() == 10, "Bank signals");
    for (int i = 3; i < 60; ++i) step(i);
    require(!outs.outputs[27].getVoltage(), "Trigger width");
    require(host.hasIn && host.hasOut, "Both links active");
    host.leftExpander.module = nullptr;
    step(60); step(61);
    require(!host.hasIn && host.hasOut, "Only right link active");
    require(!outs.outputs[10].getVoltage() && !outs.outputs[19].getVoltage(), "Unplug input");
    outs.leftExpander.module = nullptr;
    host.rightExpander.module = nullptr;
    step(62);
    require(!outs.connected && !host.hasOut && !host.hasIn, "Unplug output");
    log << "PASS bank signals, alignment, trigger width and detach\n";

    host.leftExpander.module = &ins;
    host.process({48000, 1.f / 48000, 63});
    require(host.hasIn && !host.hasOut, "Only left link active");
    ins.inputs[0].setVoltage(-.5f);
    ins.inputs[1].setVoltage(10);
    host.inputs[Score::Pitch].channels = host.inputs[Score::Gate].channels = 1;
    host.inputs[Score::Pitch].setVoltage(.75f);
    host.inputs[Score::Gate].setVoltage(10);
    int frame = 64;
    for (int mode : {Live, Demo, Loop, InputA, InputB}) {
        Edit selected;
        static_cast<Document&>(selected) = Reader(selected).read(R"((score "Input" (out poly A in)
            (out poly B (poly-in 1)) (out poly C (poly-in 2)) (out poly D (poly-in 3))))");
        selected.mode = mode;
        auto before = host.tick;
        require(host.apply(selected), "Select expander");
        auto saved = host.dataToJson();
        b.dataFromJson(saved);
        json_decref(saved);
        require(b.edit.mode == mode, "Restore source");
        for (int n = 0; n < 4; ++n) {
            engine::Module::ProcessArgs args{48000, 1.f / 48000, frame++};
            ins.process(args);
            host.process(args);
            std::swap(host.leftExpander.consumerMessage, host.leftExpander.producerMessage);
        }
        require(host.tick == before + 4, "Source reset transport");
        require(host.outputs[Score::PolyB].getVoltage() == .75f &&
                host.outputs[Score::PolyB+3].getVoltage() == -.5f &&
                host.outputs[Score::PolyB+6].getVoltage() == 1.5f, "Independent physical inputs");
        if (mode == InputA || mode == InputB)
            require(host.outputs[Score::PitchOut].getVoltage() == (mode == InputA ? -.5f : 1.5f)
                    && host.outputs[Score::GateOut].getVoltage() == 10, "Selected poly bank");
    }
    host.leftExpander.module = nullptr;
    host.process({48000, 1.f / 48000, frame});
    require(!host.outputs[Score::GateOut].getVoltage(), "Disconnected source");
    require(host.outputs[Score::PolyB+1].getVoltage() == 10, "Local input lost after detach");
    log << "PASS input source 1/2/3, restore and detach\n";

    auto path = std::filesystem::u8path(asset::user(u8"Überprüfung.score"));
    writeScoreFile(path, host.edit);
    auto restored = readScoreFile(path);
    require(restored.graph == host.edit.graph && restored.textCode == host.edit.textCode, "File round trip");
    writeScoreFile(path, banks);
    require(readScoreFile(path).graph == banks.graph, "Replace saved score");
    auto broken = banks;
    broken.textCode = "(score";
    bool rejected = false;
    try { writeScoreFile(path, broken); } catch (const std::exception&) { rejected = true; }
    require(rejected && readScoreFile(path).graph == banks.graph, "Failed write preserves score");
    writeScoreText(path, broken.textCode);
    require(readScoreText(path) == broken.textCode, "Invalid draft round trip");
    Score draftHost;
    auto beforeDraft = draftHost.edit;
    loadDraft(draftHost, readScoreText(path));
    require(draftHost.pending && draftHost.draft == broken.textCode && draftHost.edit.graph == beforeDraft.graph,
            "Draft leaves live graph intact");
    for (auto bad : {std::string("(score"), std::string(32769,'x'), std::string(1,char(255))}) {
        std::ofstream(path, std::ios::binary) << bad;
        bool refused = false;
        try { readScoreFile(path); } catch (const std::exception&) { refused = true; }
        require(refused, "Invalid score file");
    }
    log << "PASS source independence, file round trip, overwrite and validation\n";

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
    using namespace score;
    p->addModel(mainModel = rack::createModel<Score, ScoreProbe>("Score"));
    p->addModel(inputModel = rack::createModel<ScoreIn, InPanel>("ScoreIn"));
    p->addModel(outputModel = rack::createModel<ScoreOut, OutPanel>("ScoreOut"));
}
