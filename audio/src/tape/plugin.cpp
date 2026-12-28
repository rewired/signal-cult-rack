#include "../shared/plugin.hpp"
#include "engine.hpp"
#include <sc/transport.hpp>
#include <sc/ui.hpp>

namespace tape {
using namespace rack;
enum Param { Play = 2 * Count, Record, Dub, Reverse, Home, Clear, Params };
enum In { Left, Right, RunGate, RecGate, RevGate, Reset, CV, DubGate = CV + Count, EraseGate, Inputs };
enum Out { MixL, MixR, LoopL, LoopR, EchoL, EchoR, End, Outputs };
constexpr const char *inputsText[] = {"L", "R", "RUN", "REC", "REV", "RST"};
constexpr const char *outputsText[] = {"L", "R", "LOOP L", "LOOP R", "ECHO L", "ECHO R", "END"};
struct Tape : sc::ui::CvBankModule {
    Deck deck;
    sc::SchmittGate run, rec, rev, rst, dub, clear;
    dsp::PulseGenerator end;
    sc::ui::CvModResult mod(int i) {
        float v = inputs[CV + i].getVoltage();
        return sc::ui::evaluateCvModulation(params[i].getValue(), params[i + Count].getValue(),
                                            std::isfinite(v) ? v : 0.f, -10, 10, false);
    }
    std::atomic<float> position{0}, angle{0}, duration{4}, speed{1}, spacing{.05f}, left{0}, right{0},
        clearing{0};
    std::atomic<int> state{0};
    std::atomic<bool> armed{false}, dubbing{false}, homing{false}, waiting{false};
    float hold = 0, turn = 0, peakL = 0, peakR = 0;
    int divider = 0;
    bool lastHome = false;
    Tape() {
        setDefaultAccent(sc::ProductId::Audio);
        hasSelectableAccent = true;
        config(Params, Inputs, Outputs, 0);
        for (int i = 0; i < Count; i++) {

            std::string name = names[i];
            if (i == Length)
                configParam(i, 0, 1, defaults[i], name, " s", 0, 11, 1);
            else if (i == Speed)
                configParam(i, 0, 1, defaults[i], name, "x", 16, .25);
            else if (i == Spacing)
                configParam(i, 0, 1, defaults[i], name, " ms", 0, 800, 20);
            else
                configParam(i, 0, 1, defaults[i], name, "%", 0, 100);
            configParam(Count + i, -1, 1, 0, name + " influence", "%", 0, 100);
            configInput(CV + i, name + " CV");
        }
        configSwitch(Play, 0, 1, 0, "Play / pause (RUN gate enables playback)", {"Paused", "Enabled"});
        configSwitch(Record, 0, 1, 0, "Write tape", {"Off", "Recording"});
        configSwitch(Dub, 0, 1, 0, "Write mode", {"Replace", "Overdub"});
        configSwitch(Reverse, 0, 1, 0, "Direction", {"Forward", "Reverse"});
        configButton(Home, "Rewind to loop start");
        configButton(Clear, "Hold one second to erase tape");
        for (int i = Play; i < Params; i++)
            getParamQuantity(i)->randomizeEnabled = false;
        for (int i = 0; i < CV; i++)
            configInput(i, inputsText[i]);
        configInput(DubGate, "Overdub gate (inverts write mode)");
        configInput(EraseGate, "Erase gate (hold high for one second)");
        for (int i = 0; i < Outputs; i++)
            configOutput(i, outputsText[i]);
        configBypass(Left, MixL);
        configBypass(Right, MixR);
    }
    void onReset(const ResetEvent &e) override {
        Module::onReset(e);
        deck.reset();
        run.reset();
        rec.reset();
        rev.reset();
        rst.reset();
        dub.reset();
        clear.reset();
        end.reset();
        hold = turn = peakL = peakR = 0;
        lastHome = false;
    }
    void process(const ProcessArgs &a) override {
        Controls c;
        for (int i = 0; i < Count; i++)
            c[i] = mod(i).liveNorm;
        auto flag = [&](int i) { return params[i].getValue() > .5f; };
        run.process(inputs[RunGate].getVoltage());
        rec.process(inputs[RecGate].getVoltage());
        rev.process(inputs[RevGate].getVoltage());
        dub.process(inputs[DubGate].getVoltage());
        clear.process(inputs[EraseGate].getVoltage());
        bool home = rst.process(inputs[Reset].getVoltage()) || (flag(Home) && !lastHome);
        lastHome = flag(Home);
        bool erase = false;
        if (!flag(Clear) && !clear.isHigh())
            hold = 0;
        else if (hold < 1) {
            hold += a.sampleTime;
            erase = hold >= 1;
        }
        Transport t{flag(Play) && (!inputs[RunGate].isConnected() || run.isHigh()),
                    (inputs[RecGate].isConnected() ? rec.isHigh() : flag(Record)) && hold < 1,
                    flag(Dub) != dub.isHigh(),
                    flag(Reverse) != rev.isHigh(),
                    home,
                    erase};
        float l = inputs[Left].getVoltage();
        auto v = deck.process(a.sampleRate, {l * .2f, inputs[Right].getNormalVoltage(l) * .2f}, c, t);
        auto send = [&](int i, Stereo s) {
            outputs[i].setVoltage(5 * s.l);
            outputs[i + 1].setVoltage(5 * s.r);
        };
        send(MixL, v.mix);
        send(LoopL, v.loop);
        send(EchoL, v.echo);
        if (home || !t.play)
            end.reset();
        if (v.end)
            end.trigger(.001f);
        outputs[End].setVoltage(end.process(a.sampleTime) ? 10 : 0);
        float sign = t.reverse ? -1 : 1;
        if (home)
            turn = 0;
        if (t.play)
            turn = std::remainder(turn + sign * deck.ratio() * a.sampleTime * 3.6f, 6.2831853f);
        float decay = 1 - 7 * a.sampleTime;
        peakL = std::max(std::abs(v.mix.l), peakL * decay);
        peakR = std::max(std::abs(v.mix.r), peakR * decay);
        if (++divider == 64) {
            divider = 0;

            position = float(deck.position());
            angle = turn;
            duration = deck.seconds();
            speed = sign * deck.ratio();
            spacing = deck.distance();
            left = peakL;
            right = peakR;
            clearing = hold;
            armed = t.record;
            dubbing = t.dub;
            homing = flag(Home) || rst.isHigh();
            waiting = flag(Play) && !t.play;
            state = !t.play ? 0 : !t.record ? 1 : t.dub ? 3 : 2;
        }
    }
};

struct Panel : sc::ui::CvBankPanel {
    Tape *source;
    explicit Panel(Tape *m) : source(m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Tape.svg"),
                             asset::plugin(pluginInstance, "res/Tape-dark.svg")));
        auto *chrome =
            sc::ui::addPanelBrand(*this, pluginInstance, "tape", 13, 524, true, "SIGNAL CULT AUDIO");
        sc::ui::addPanelScrews(*this, m);
        constexpr auto grid = sc::ui::PanelGrid::Standard;
        auto accent = [m]() -> const sc::AccentSpec & {
            return m ? m->getAccentSpec() : sc::productAccent(sc::ProductId::Audio);
        };
        using Card = sc::ui::SectionCard;
        constexpr int banks[2][6] = {{Length, Speed, Spacing, Wow, Drive, Wear},
                                     {Head1, Head2, Head3, Feedback, Loop, Mix}};
        for (int b = 0; b < 2; b++) {
            float x = 258 + 116 * b;
            auto *bank = new Card({x, 47}, {112, 228}, Card::Kind::Cv, 6);
            bank->rowStep = sc::ui::rowPitch(grid);
            bank->firstDividerY = sc::ui::rowY(0, grid) + bank->rowStep / 2 - bank->box.pos.y;
            chrome->addChild(bank);
            for (int row = 0; row < 6; row++) {
                int i = banks[b][row];
                float y = sc::ui::rowY(row, grid);
                auto *jack = createInputCentered<sc::ui::InputPort>({x + 18, y}, m, CV + i);
                addInput(jack);
                auto pair = sc::ui::addCvKnobPair(
                    *this, {x + 94, y}, m, i, Count + i,
                    [m, i] {
                        sc::ui::CvKnobVisualState st;
                        st.baseNorm = m ? m->params[i].getValue() : defaults[i];
                        if (m) {
                            auto v = m->mod(i);
                            st.cvConnected = m->inputs[CV + i].isConnected();
                            st.liveNorm = v.liveNorm;
                            st.spanLow = v.spanLow;
                            st.spanHigh = v.spanHigh;
                        }
                        return st;
                    },
                    accent);
                registerCvRow(jack, x + 94, pair);
                chrome->addChild(
                    new sc::ui::Caption({x + 32, y - 8}, {48, 16}, string::uppercase(names[i]), 8.2f));
            }
        }
        const char *icons[] = {"play_arrow", "", "add", "arrow_forward", "restart_alt", "delete"};
        for (int i = 0; i < 6; ++i) {
            int id = Play + i;
            auto *p = createParam<sc::ui::TransportPad>({56.f + 73 * i, 287}, m, id);
            p->plugin = pluginInstance;
            p->momentary = id == Home || id == Clear;
            p->record = id == Record;
            p->accent = [accent, id] {
                return sc::displayAccent(id == Record || id == Clear ? sc::kSignalCultRed : accent());
            };
            if (!p->record)
                p->offIcon = sc::ui::PanelIcon(pluginInstance, icons[i]);
            if (id == Play) {
                p->onIcon = sc::ui::PanelIcon(pluginInstance, "pause");
                p->waiting = [m] {
                    return m && m->params[Play].getValue() > .5f && m->inputs[RunGate].isConnected() &&
                           m->state.load() == 0;
                };
            }
            if (id == Reverse) {
                p->onIcon = sc::ui::PanelIcon(pluginInstance, "arrow_back");
                p->effective = [m] { return m && m->speed.load() < 0; };
            }
            if (id == Dub)
                p->effective = [m] { return m && m->dubbing.load(); };
            if (id == Home)
                p->effective = [m] { return m && m->homing.load(); };
            if (id == Clear)
                p->effective = [m] { return m && m->clearing.load() > 0; };
            if (id == Record)
                p->effective = [m] { return m && m->armed.load(); };
            addParam(p);
        }
        // Preserve the original IDs even though the gate column follows the pad order.
        constexpr int sends[] = {LoopL, LoopR, EchoL, EchoR, End, -1, MixL, MixR};
        constexpr int jacks[] = {Left, Right, RunGate, RecGate, DubGate, RevGate, Reset, EraseGate};
        constexpr const char *labels[] = {"L", "R", "RUN", "REC", "DUB", "REV", "RST", "ERASE"};
        chrome->addChild(new Card({12, 47}, {38, 304}, Card::Kind::Input));
        chrome->addChild(new Card({490, 47}, {38, 304}, Card::Kind::Output));
        for (int row = 0; row < 8; ++row) {
            float y = sc::ui::rowY(row, grid);
            addInput(createInputCentered<sc::ui::InputPort>({31, y}, m, jacks[row]));
            chrome->addChild(new sc::ui::Caption({12, y + 11}, {38, 11}, labels[row], 8.2f));
            int port = sends[row];
            if (port < 0)
                continue;
            addOutput(createOutputCentered<sc::ui::OutputPort>({509, y}, m, port));
            chrome->addChild(new sc::ui::Caption({490, y + (row >= 6 ? -22.f : 11.f)}, {38, 11},
                                                 outputsText[port], 7.8f, true));
        }
    }
    void appendContextMenu(ui::Menu *menu) override {
        CvBankPanel::appendContextMenu(menu);
        sc::addAccentMenu(menu, source);
    }
    void draw(const DrawArgs &args) override;
};
} // namespace tape
void registerTape(rack::Plugin *plugin) {
    plugin->addModel(rack::createModel<tape::Tape, tape::Panel>("Tape"));
}
void tape::Panel::draw(const DrawArgs &args) {
    CvBankPanel::draw(args);
    auto *vg = args.vg;
    nvgSave(vg);
    nvgTranslate(vg, 42, 16);
    const auto paper = sc::surfacePalette().inputArea, ink = sc::surfacePalette().panelInk;
    const auto mint =
        sc::displayAccent(source ? source->getAccentSpec() : sc::productAccent(sc::ProductId::Audio));
    float pos = source ? source->position.load() : 0;
    float turn = source ? source->angle.load() : 0;
    float speed = source ? source->speed.load() : 1;
    float sec = source ? source->duration.load() : 4;
    int state = source ? source->state.load() : 0;
    auto line = [&](float x, float y, float a, float b, float w, NVGcolor color) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, x, y);
        nvgLineTo(vg, a, b);
        nvgStrokeWidth(vg, w);
        nvgStrokeColor(vg, color);
        nvgStroke(vg);
    };
    auto disc = [&](float x, float y, float r, NVGcolor color) {
        nvgBeginPath(vg);
        nvgCircle(vg, x, y, r);
        nvgFillColor(vg, color);
        nvgFill(vg);
    };
    auto rect = [&](float x, float y, float w, float h, float r, NVGcolor color) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, r);
        nvgFillColor(vg, color);
        nvgFill(vg);
    };
    auto text = [&](float x, float y, float size, const std::string &str, NVGcolor color) {
        auto font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if (!font)
            return;
        nvgFontFaceId(vg, font->handle);
        nvgFontSize(vg, size);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, color);
        nvgText(vg, x, y, str.c_str(), nullptr);
    };
    // Two three-window flanges, tape guides, head block and twin VU meters.
    rect(12, 31, 200, 228, sc::ui::kCardRadius, paper);
    rect(31, 166, 162, 73, 5, ink);
    for (int i = 0; i < 2; i++) {
        float x = i ? 160 : 64;
        disc(x, 99, 48, paper);
        disc(x, 99, 45, ink);
        nvgSave(vg);
        nvgTranslate(vg, x, 99);
        nvgRotate(vg, -turn);
        for (int j = 0; j < 3; j++) {
            nvgBeginPath(vg);
            nvgArc(vg, 0, 0, 40, 1.26f, 1.88f, NVG_CW);
            nvgArc(vg, 0, 0, 22, 1.88f, 1.26f, NVG_CCW);
            nvgClosePath(vg);
            nvgFillColor(vg, paper);
            nvgFill(vg);
            nvgRotate(vg, 2.0943951f);
        }
        nvgRestore(vg);
        disc(x, 99, 14, paper);
        disc(x, 99, 6, ink);
        disc(x, 99, 2.5f, paper);
        float side = i ? 1 : -1;
        // Common external tangent from the winding to the guide. Mirror
        // the complete path so the two guides meet the same head plane.
        nvgSave(vg);
        nvgTranslate(vg, 112, 0);
        nvgScale(vg, -side, 1);
        constexpr float guideX = -70, guideY = 150, radius = 6, reel = 44;
        float angle = std::atan2(guideY - 99, guideX + 48) +
                      std::acos((reel - radius) / std::hypot(guideX + 48, guideY - 99));
        constexpr float exitAngle = 1.75f;
        nvgBeginPath(vg);
        nvgMoveTo(vg, -48 + reel * std::cos(angle), 99 + reel * std::sin(angle));
        nvgArc(vg, guideX, guideY, radius, angle, exitAngle, NVG_CCW);
        nvgLineTo(vg, -36, 162.2f);
        nvgLineTo(vg, 0, 162.2f);
        nvgStrokeWidth(vg, 2);
        nvgStrokeColor(vg, ink);
        nvgStroke(vg);
        disc(guideX, guideY, 5, ink);
        disc(guideX, guideY, 2, paper);
        nvgRestore(vg);
        nvgSave(vg);
        nvgTranslate(vg, 0, -12);
        rect(112 + side * 38 - 34, 180, 68, 28, 2, paper);
        float level = source ? (i ? source->right.load() : source->left.load()) : 0;
        for (int j = 0; j < 13; j++) {
            float a = (j - 6) * .15f;
            line(112 + side * 38 + 24 * std::sin(a), 211 - 24 * std::cos(a),
                 112 + side * 38 + 27 * std::sin(a), 211 - 27 * std::cos(a), 1, ink);
        }
        float a = 1.8f * unit(std::sqrt(level)) - .9f;
        line(112 + side * 38, 207, 112 + side * 38 + 22 * std::sin(a), 207 - 22 * std::cos(a), 1.6f, ink);
        text(112 + side * 38 + 25, 201, 7, i ? "R" : "L", ink);
        nvgRestore(vg);
    }
    rect(79, 146, 66, 11, 3, ink);
    for (int j = 0; j < 3; j++)
        rect(90 + 18 * j, 150, 8, 11, 1, paper);
    for (int j = 0; j < 3; j++)
        rect(91 + 18 * j, 152, 6, 9, 1, ink);
    nvgSave(vg);
    nvgTranslate(vg, 0, -12);
    sc::ui::drawDisplayGlass(vg, 37, 213, 150, 30);
    const char *status[] = {"STOP", "PLAY", "REC", "DUB"};
    float clearing = source ? source->clearing.load() : 0;
    auto lamp = state > 1 ? sc::displayAccent(sc::kSignalCultRed) : mint;
    disc(45, 223, 2.5f, lamp);
    text(66, 223, 11,
         clearing > 0                       ? (clearing >= 1 ? "EMPTY" : "HOLD")
         : source && source->waiting.load() ? "WAIT"
                                            : status[state],
         lamp);
    text(106, 223, 11, string::f("%+.2fx", speed), mint);
    text(155, 223, 11, string::f("%.2f s", sec), sc::gray(235));
    line(43, 236, 181, 236, 2, sc::gray(80));
    float spacing = source ? source->spacing.load() : .05f;
    for (int i = 1; i <= 3; i++) {
        float p = pos - (speed < 0 ? -1 : 1) * spacing * i;
        float x = 43 + (p - std::floor(p)) * 138;
        line(x, 233, x, 239, 1.5f, mint);
    }
    float x = 43 + 138 * (clearing > 0 ? unit(clearing) : pos);
    line(x, 231, x, 241, 2, sc::gray(250));
    nvgRestore(vg);
    nvgRestore(vg);
}
