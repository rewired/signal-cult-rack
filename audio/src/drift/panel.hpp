#pragma once
#include <cstring>
namespace panel {
constexpr float headerLabelSize = 8.5f;
constexpr float parameterLabelSize = 9.5f;
using signalcult::circle;
using signalcult::ink;
using signalcult::rgb;
inline Drift* findDrift(int64_t id) {
    return id >= 0 ? dynamic_cast<Drift*>(APP->engine->getModule(id)) : nullptr;
}
NVGcolor accent(Drift* m, bool glass = false) {
    return signalcult::paletteColor(m ? m->val(Color) : 4, glass);
}
void rect(NVGcontext* g, float x, float y, float w, float h, NVGcolor c, float r = 0) {
    nvgBeginPath(g);
    nvgRoundedRect(g, x, y, w, h, r);
    nvgFillColor(g, c);
    nvgFill(g);
}
void label(NVGcontext* g, float x, float y, std::string_view s, NVGcolor color, float size = 11,
           int align = NVG_ALIGN_CENTER, bool mono = false) {
    static const std::string monoPath = asset::system("res/fonts/ShareTechMono-Regular.ttf");
    auto f = mono ? APP->window->loadFont(monoPath) : APP->window->uiFont;
    if (!f)
        return;
    nvgFontFaceId(g, f->handle);
    nvgFontSize(g, size);
    nvgTextAlign(g, align | NVG_ALIGN_MIDDLE);
    nvgFillColor(g, color);
    nvgText(g, x, y, s.data(), s.data() + s.size());
}
inline void openRhythm(int64_t owner,int t) {
    auto host=findDrift(owner);
    if(!host) return;
    auto r=host->rhythms[t].load();
    if(!r.form) {
        r.size=host->val(trackParamId(t,Length));
        r.follow=true;
        double rate=rates[host->val(trackParamId(t,Rate))];
        for(int b=0;b<6;++b) if(std::abs(rate*(32>>b)-8)<1e-8) r.base=b;
    }
    sc::rhythmEditor("drift   /   Track "+std::to_string(t+1),
        {r,host->rhythmBeat.load(),host->swingGrid.load()},true,
        [owner,t](sc::RhythmPosition& pos) {
            auto d=findDrift(owner);
            if(!d) return false;
            pos.length=d->val(trackParamId(t,Length));
            int local=d->meters[9+t].load();
            pos.meter=sc::Meter::unpack(local?local:(d->val(Run)?d->activeMeter.load():d->meters[0].load()));
            pos.head=d->val(Run)?d->view[t].head.load():-1;
            return true;
        },
        [owner,t](const sc::RhythmEdit& after) {
            auto d=findDrift(owner);
            if(!d) return false;
            sc::RhythmEdit before{d->rhythms[t].load(),d->rhythmBeat.load(),d->swingGrid.load()};
            auto set=[t](Drift* target,const sc::RhythmEdit& value) {
                target->rhythms[t].store(value.pattern);
                target->rhythmBeat=value.beat;
                target->swingGrid=value.swing;
            };
            set(d,after);
            sc::pushPropertyAction<Drift,sc::RhythmEdit>(d,"Change rhythm",before,after,set);
            return true;
        });
}
struct Field : app::Knob {
    sc::ui::PanelIcon arrow{pluginInstance, "expand_more"};
    int control = -1;
    std::string title;
    Field() {
        smooth = false;
        forceLinear = true;
    }
    void step() override {
        if (module && control >= 0)
            paramId = trackParamId(static_cast<Drift*>(module)->val(Selected), control);
        Knob::step();
    }
    void onAction(const ActionEvent&) override {
        if (!module)
            return;
        std::vector<std::string> options;
        if (control == Rate)
        {
            options.assign(ratios, ratios + 29);
            for(int k=0;k<29;++k)
                for(int b=0;b<6;++b) for(int f=1;f<=7;++f) {
                    sc::Rhythm r{b,f};
                    if(std::abs(rates[k]*r.units(0)-8)<1e-8)
                        options[k]=std::string(sc::Rhythm::bases[b])+sc::Rhythm::forms[f]+"   /   "+ratios[k];
                }
        }
        if (control == Direction)
            options.assign(walks, walks + 15);
        if (paramId == Root)
            options.assign(keys, keys + 12);
        if (paramId == Scale)
            options.assign(modes, modes + 14);
        if (control == Follow || paramId == Target) {
            options.push_back(control == Follow ? "Off" : "Poly");
            for (int i = 1; i <= 8; i++)
                options.push_back("Track " + std::to_string(i));
        }
        if (options.empty())
            return;
        auto menu = createMenu();
        auto m = static_cast<Drift*>(module);
        int64_t id = m->id;
        int param = paramId;
        int sel = m->val(Selected);
        if(control==Rate)
            menu->addChild(createMenuItem("Rhythm editor","",[id,sel]{openRhythm(id,sel);}));
        for (int i = 0; i < int(options.size()); i++)
            menu->addChild(createCheckMenuItem(
                options[i], "",
                [id, param, i]() {
                    auto* d = findDrift(id);
                    return d && d->val(param) == i;
                },
                [id, param, i]() {
                    auto* d = findDrift(id);
                    if (!d)
                        return;
                    auto h = new history::ParamChange;
                    h->name = "change setting";
                    h->moduleId = d->id;
                    h->paramId = param;
                    h->oldValue = d->val(param);
                    h->newValue = i;
                    d->params[param].setValue(i);
                    APP->history->push(h);
                },
                control == Follow && i == sel + 1));
    }
    void draw(const DrawArgs& args) override {
        auto g = args.vg;
        auto m = static_cast<Drift*>(module);
        int t = m ? m->val(Selected) : 0;
        int x = m                   ? m->val(paramId)
                : control >= 0      ? spec[control].initial
                : paramId == Bpm    ? 120
                : paramId == Target ? 1
                                    : 0;
        std::string s = std::to_string(x);
        if (control == Direction)
            s = walks[x];
        if (control == Rate)
            s = ratios[x];
        if (m && (control==Length || control==Rate)) {
            auto r=m->rhythms[t].load();
            if (r.form && !m->takes[t].playing)
                s=control==Length ? std::to_string(m->editLength(t)) : r.code().substr(1,r.code().find(':')-1);
        }
        if (control == Follow)
            s = x ? "TRACK " + s : "Off";
        if (control == Seed) {
            if (!m)
                s = "73";
            else if (int next = m->view[t].pending.load(); next >= 0)
                s = ">" + std::to_string(next);
        }
        if (paramId == Root)
            s = keys[m ? m->liveRoot.load() : x];
        if (paramId == Weight && m)
            s = std::to_string(m->liveWeight.load());
        if (control == Humanize && m)
            s = std::to_string(m->view[t].humanize.load());
        if (control == Octave && m)
            s = std::to_string(m->view[t].oct.load());
        if (paramId == Scale)
            s = modes[x];
        if (paramId == Target && !x)
            s = "Poly";
        if (paramId == Bpm && m && m->patched(0))
            s = "EXT";
        float w = box.size.x;
        if (control >= 0) {
            rect(g, 0, 0, w - 1, 28, rgb(0x222224), 2);
            label(g, w / 2, 7, title, rgb(0xefefee), 8.5f);
            if (control == Follow && x)
                s = "T" + std::to_string(x);
            float font = std::min(11.f, (w - 3.f) * 1.8f / std::max<size_t>(1, s.size()));
            label(g, w / 2, 20, s, accent(m, true), font, NVG_ALIGN_CENTER, true);
        } else if (paramId == Target || paramId == Root || paramId == Scale) {
            sc::ui::drawPanelControl(g, {w, 20.f}, s, {}, arrow, accent(m), true,
                                     APP->event->getHoveredWidget() == this,
                                     APP->event->getDraggedWidget() == this);
        } else {
            rect(g, 0, 0, w, 20, rgb(0x10100e), 3);
            label(g, w / 2, 10, s + (paramId == Weight ? " %" : ""), accent(m, true), 13, NVG_ALIGN_CENTER,
                  true);
        }
    }
};
struct RegisterField : app::Knob {
    bool upper = false;
    RegisterField() {
        smooth = false;
        forceLinear = true;
    }
    void step() override {
        if (module)
            paramId = (upper ? RangeHigh : RangeLow) + static_cast<Drift*>(module)->val(Selected);
        Knob::step();
    }
    void draw(const DrawArgs& args) override {
        auto m = static_cast<Drift*>(module);
        auto g = args.vg;
        int t = m ? m->val(Selected) : 0;
        int lo = m ? m->val(RangeLow + t) : -120, hi = m ? m->val(RangeHigh + t) : 120;
        bool open = upper ? hi == 120 : lo == -120;
        label(g, 21, 7, upper ? "HIGH" : "LOW", rgb(0xefefee), headerLabelSize);
        rect(g, 0, 14, 41, 14, rgb(0x10100e), 3);
        auto color = lo > hi ? rgb(0xff5b53) : open ? rgb(0xb9b9ba) : accent(m, true);
        label(g, 21, 20, open ? "Open" : registerName(upper ? hi : lo), color, 12, NVG_ALIGN_CENTER, true);
    }
};
struct DialCenter : sc::ui::BaseCenterKnob {
    int c = 0;
    DialCenter() { smooth = false; }
    void step() override {
        if (module)
            paramId = trackParamId(static_cast<Drift*>(module)->val(Selected), c);
        BaseCenterKnob::step();
    }
    // Preserve the circular split on the original Drift control.
    void onHover(const HoverEvent& e) override {
        if (e.pos.minus(Vec(10, 10)).norm() <= 10)
            BaseCenterKnob::onHover(e);
    }
    void onButton(const ButtonEvent& e) override {
        if (e.pos.minus(Vec(10, 10)).norm() <= 10)
            BaseCenterKnob::onButton(e);
    }
};

struct Dial : sc::ui::InfluenceRingKnob {
    int c = 0;
    Dial() { smooth = false; }
    void step() override {
        if (module)
            paramId = trackParamId(static_cast<Drift*>(module)->val(Selected), Count + c);
        InfluenceRingKnob::step();
    }
    void draw(const DrawArgs& args) override {
        auto g = args.vg;
        auto m = static_cast<Drift*>(module);
        int t = m ? m->val(Selected) : 0;
        bool active = m && m->patched(5 + c) && (!m->val(Target) || m->val(Target) == t + 1);
        auto s = spec[c];
        int x = m ? m->val(trackParamId(t, c)) : s.initial;
        int d = m ? m->val(trackParamId(t, Count + c)) : 100;
        int live = active ? m->view[t].live[c].load() : x;
        float base = float(x - s.lo) / (s.hi - s.lo);
        const bool depth = APP->event->getHoveredWidget() == this || APP->event->getDraggedWidget() == this;
        const auto color = accent(m);
        const float amount = d * .01f;
        const float lo = s.lo < 0 ? -std::abs(amount) * .5f : std::min(amount, 0.f);
        const float hi = s.lo < 0 ? std::abs(amount) * .5f : std::max(amount, 0.f);
        sc::ui::CvKnobVisualState state;
        state.baseNorm = base;
        state.liveNorm = float(live - s.lo) / (s.hi - s.lo);
        state.cvConnected = active;
        state.spanLow = std::max(0.f, base + lo);
        state.spanHigh = std::min(1.f, base + hi);
        sc::ui::drawCvKnob(g, geom, state, settings::preferDarkPanels, sc::kAccentColors[m ? m->val(Color) : 4]);
        const float textX = 238.f - box.pos.x;
        label(g, textX, 10, panelNames[c], ink(), 8.5f, NVG_ALIGN_LEFT);
        label(g, textX, 23, depth ? "CV " + std::to_string(d) : std::to_string(live),
              active || depth ? color : ink(), 11, NVG_ALIGN_LEFT, true);
    }
};
#include "editor.hpp"
struct Lane : widget::OpaqueWidget {
    Drift* m = nullptr;
    int t = 0;
    void onButton(const ButtonEvent& e) override {
        if (m && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
            int i = e.pos.x >= 355 ? Solo : e.pos.x >= 328 ? trackParamId(t, Mute) : Selected;
            if (i == Selected && m->val(Selected) == t) {
                setValue(m, Page, 1);
                e.consume(this);
                return;
            }
            int x = i == Solo ? (m->val(i) == t + 1 ? 0 : t + 1) : i == Selected ? t : !m->val(i);
            auto h = new history::ParamChange;
            h->name = "edit lane";
            h->moduleId = m->id;
            h->paramId = i;
            h->oldValue = m->val(i);
            h->newValue = x;
            m->params[i].setValue(x);
            APP->history->push(h);
            e.consume(this);
        } else
            OpaqueWidget::onButton(e);
    }
    void draw(const DrawArgs& args) override {
        if (m && m->val(Page) > 0)
            return;
        auto g = args.vg;
        auto col = accent(m, true);
        auto white = rgb(0xf3f3f0);
        bool focus = m ? m->val(Selected) == t : t == 0;
        bool muted = m && m->val(trackParamId(t, Mute)), solo = m && m->val(Solo) == t + 1;
        bool dim = muted || (m && (m->view[t].sleeping || (m->val(Solo) && !solo)));
        if (focus) {
            rect(g, 1, 0, 393, 30, nvgTransRGBA(col, 29), 4);
            rect(g, 1, 1, 3, 28, col, 1);
        }
        if (t)
            rect(g, 7, 0, 381, .5, rgb(0x363638));
        label(g, 16, 15, "0" + std::to_string(t + 1), focus ? col : white, 15, NVG_ALIGN_CENTER, true);
        int follow = m ? m->val(trackParamId(t, Follow)) : 0;
        if (m && m->val(extra(t, Protect)))
            rect(g, 10, 5, 10, 2, col);
        if (follow)
            label(g, 15, 25, "<" + std::to_string(follow), col, 9, NVG_ALIGN_CENTER, true);
        int n = std::clamp(m ? m->view[t].n.load() : 16, 1, 64), head = m ? m->view[t].head.load() : t + 2;
        int job = m ? m->val(Ensemble + t) : 0;
        if (job)
            label(g, 46, 9, jobs[job], dim ? rgb(0x909095) : white, 9, NVG_ALIGN_CENTER, true);
        const bool empty = m && std::all_of(m->view[t].notes, m->view[t].notes + n,
                                            [](int pitch) { return pitch == 999; });
        float dx = (job ? 249.f : 288.f) / n;
        for (int j = 0; j < n; j++) {
            int semi = m ? m->view[t].notes[j].load() : int(mix(j + t * 101) % 25) - 12;
            float x = (job ? 73 : 34) + j * dx, w = dx * .8f;
            if (m && Cell::unpack(m->pattern[t].cell[j]).pitch)
                rect(g, x, 27, w, 2, white);
            if (j == head)
                rect(g, x, 2, w, 26, nvgTransRGBA(col, 64), 1);
            if (empty)
                continue;
            float y = semi == 999 ? 25 : 14 - std::tanh(semi / 15.f) * 10;
            auto color = j == head ? white : nvgTransRGBA(col, dim ? 43 : focus ? 240 : 162);
            rect(g, x, y, w, semi == 999 ? 1 : 3, color, 1);
            if (semi != 999)
                rect(g, x, y + 3, w, std::max(0.f, 23 - y), nvgTransRGBA(col, dim ? 10 : 38));
        }
        for (int j = 0; j < 2; j++) {
            bool on = j ? solo : muted;
            circle(g, 341 + j * 27, 15, 11, on ? col : rgb(0x303032));
            label(g, 341 + j * 27, 15, j ? "S" : "M", on ? rgb(0x10100e) : white, 10);
        }
        if (m && m->view[t].pending >= 0)
            circle(g, 22, 6, 2, col);
        if ((m && m->view[t].gate) || (!m && t % 2 == 0))
            circle(g, 387, 15, 2, col);
    }
};
struct KeyButton : app::Switch {
    std::string name;
    void draw(const DrawArgs& args) override {
        auto m = static_cast<Drift*>(module);
        auto g = args.vg;
        bool on = m ? m->val(paramId) : paramId == Run;
        if (m && paramId == Run)
            on = m->running;
        if (m && paramId == FillButton)
            on = m->filling;
        if (m && paramId == Hold)
            on = m->frozen;
        if (m && paramId == Roll)
            on = m->view[m->val(Selected)].pending >= 0;
        circle(g, 10, 10, 10, rgb(0x080808));
        circle(g, 10, 10, 8.5, on ? accent(m, true) : rgb(0x48484a));
        circle(g, 10, 10, 5.5, on ? accent(m, true) : rgb(0x343436));
        label(g, 10, (paramId == Hold || paramId == FillButton) ? 29 : -9, name, ink(), headerLabelSize);
    }
};
// Keep physical grouping independent of port IDs for patch compatibility.
struct InputPlace {
    int id;
    float x, y;
    const char* label;
};
constexpr float row(int t) {
    return 90.f + 30.5f * t;
}
constexpr InputPlace inputPlaces[] = {{0, 21, 62, "CLK"},
                                      {ExternalRun, 146, row(0), "RUN"},
                                      {1, 177, row(0), "RST"},
                                      {3, 146, row(1), "HOLD"},
                                      {FillIn, 177, row(1), "FILL"},
                                      {2, 146, row(3), "ALL"},
                                      {4, 177, row(3), "SEED"},
                                      {RootIn, 146, row(4), "ROOT"},
                                      {ChordIn, 177, row(4), "CHRD"},
                                      {WeightIn, 146, row(6), "WT"},
                                      {OctaveIn, 177, row(6), "OCT"},
                                      {HumanizeIn, 146, row(7), "HMNZ"}};
struct ButtonPlace {
    int id;
    float x, y;
    const char* label;
    bool momentary;
};
constexpr ButtonPlace buttons[] = {
    {Run, 364, row(0), "RUN", false},   {Reset, 399, row(0), "RST", true},
    {Hold, 364, row(1), "HOLD", false}, {FillButton, 399, row(1), "FILL", true},
    {Roll, 364, row(3), "ROLL", true},  {All, 399, row(3), "ALL", true}};
constexpr float outputX(int c) {
    return 905.625f + 31.25f * c;
}
constexpr float clockOutX = 854;
struct Print : widget::TransparentWidget {
    Drift* m = nullptr;
    void draw(const DrawArgs& args) override {
        auto g = args.vg;
        auto out = settings::preferDarkPanels ? rgb(0x252525) : rgb(0xefefed);
        auto fg = ink();
        for (auto p : inputPlaces) {
            const char* names[] = {"WT", "NRG", "TNS", "MTF", "SCN"};
            if (!p.id)
                label(g, 46, 62, "CLK", fg, 9);
            else
                label(g, p.x, p.y + (p.y == row(0) || p.y == row(3) || p.y == row(6) ? -19 : 19),
                      m && p.id == WeightIn ? names[m->val(MacroInput)] : p.label, fg, 8.5f);
        }
        label(g, 73.25, 62, "ROLL", fg, 9);
        label(g, 105.75, 62, "MUTE", fg, 9);
        label(g, 878, 62, "CLK", out, 8.5);
        label(g, 63, 334, "TRACK INPUTS", fg, 9);
        label(g, 267, 62, "MODULATION", fg, 9);
        label(g, 237, 335, "CV TARGET", fg, 9);
        label(g, 864, 334, "POLY 8", out, 9);
        const char* cols[] = {"V/OCT", "GATE", "DRIFT", "VEL"};
        const char* globals[] = {"BPM", "ROOT", "SCALE", "WEIGHT"};
        for (int i = 0; i < 4; i++) {
            label(g, outputX(i), 62, cols[i], out, 8.5f);
            label(g, 381.5, 206 + 37 * i, globals[i], fg, 9);
        }
        for (int i = 0; i < 8; i++) {
            for (bool o : {false, true}) {
                float x = o ? 838 : 5, w = o ? 177 : 117;
                if ((m ? m->val(Selected) : 0) == i) {
                    auto c = accent(m, o ? !settings::preferDarkPanels : settings::preferDarkPanels);
                    rect(g, x + 2, row(i) - 15, w - 4, 30, nvgTransRGBA(c, 43), 3);
                    rect(g, x + 2, row(i) - 14, 3, 28, c, 1);
                }
                label(g, x + 26, row(i), "0" + std::to_string(i + 1), o ? out : fg, 11);
                rect(g, x + 6, row(i) - 15.5f, w - 12, .6, nvgTransRGBA(o ? out : fg, 40));
            }
        }
    }
};
} // namespace panel
struct DriftWidget : sc::ui::CvBankPanel {
    DriftWidget(Drift* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Drift.svg"),
                             asset::plugin(pluginInstance, "res/Drift-dark.svg")));
        sc::ui::addPanelBrand(*this, pluginInstance, "drift", 21, 135, true, "SIGNAL CULT AUDIO");
        sc::ui::addPanelScrews(*this, m);
        sc::ui::addDockLight(*this, m ? &m->hasIn : nullptr, true);
        sc::ui::addDockLight(*this, m ? &m->hasOut : nullptr, false);
        auto print = new panel::Print;
        print->m = m;
        print->box.size = box.size;
        addChild(print);
        for (auto p : panel::inputPlaces)
            addInput(createInputCentered<sc::ui::InputPort>({p.x, p.y}, m, p.id));
        for (auto p : panel::buttons) {
            auto b = createParamCentered<panel::KeyButton>({p.x, p.y}, m, p.id);
            b->box = Rect(p.x - 10, p.y - 10, 20, 20);
            b->momentary = p.momentary;
            b->name = p.label;
            addParam(b);
        }
        addOutput(createOutputCentered<sc::ui::OutputPort>({panel::clockOutX, 62}, m, 32));
        constexpr int widths[] = {36, 32, 36, 61, 30, 47, 30, 35};
        constexpr const char* names[] = {"SEED", "LEN", "RATE", "DIRECTION", "OCT", "FOLLOW", "TIE", "HUM"};
        float x = 433;
        for (int t = 0; t < 8; t++) {
            float y = panel::row(t);
            addInput(createInputCentered<sc::ui::InputPort>({73.25f, y}, m, RollIn + t));
            addInput(createInputCentered<sc::ui::InputPort>({105.75f, y}, m, MuteIn + t));
            addInput(createInputCentered<sc::ui::InputPort>({220, y}, m, 5 + t));
            constexpr sc::ui::CvKnobGeometry geometry{30, 13, 10, 2, 2.8f, 2, 5, -4.08f, 5.02f, 10};
            auto pair = sc::ui::addCvKnobPair<panel::Dial, panel::DialCenter>(
                *this, {315, y}, m, trackParamId(0, t), trackParamId(0, Count + t), {}, {}, geometry);
            registerCvRow(getInput(5 + t), 315.f, pair);
            static_cast<panel::Dial*>(pair.ring)->c = t;
            static_cast<panel::DialCenter*>(pair.center)->c = t;
            auto lane = new panel::Lane;
            lane->m = m;
            lane->t = t;
            lane->box = Rect(431, y - 15, 395, 30);
            addChild(lane);
            auto field = createParam<panel::Field>({x, 320}, m, trackParamId(0, Seed + t));
            field->box.size = {float(widths[t]), 28};
            field->control = Seed + t;
            field->title = names[t];
            addParam(field);
            x += widths[t];
            for (int c = 0; c < 4; c++)
                addOutput(createOutputCentered<sc::ui::OutputPort>({panel::outputX(c), y}, m,
                                                                   c == 3 ? VelOut + t : t * 4 + c));
        }
        for (int c = 0; c < 4; c++)
            addOutput(createOutputCentered<sc::ui::OutputPort>({panel::outputX(c), 334}, m, BusOut + c));
        for (int i = 0; i < 2; i++) {
            auto bound = createParam<panel::RegisterField>({x + 42 * i, 320}, m, i ? RangeHigh : RangeLow);
            bound->upper = i;
            bound->box.size = {42, 28};
            addParam(bound);
        }
        auto field = [&](int i, float x, float y, float w) {
            auto f = createParam<panel::Field>({x, y}, m, i);
            f->box.size = {w, 20};
            addParam(f);
        };
        field(Target, 277.5f, 325, 51);
        field(Bpm, 349, 212, 65);
        field(Root, 349, 249, 65);
        field(Scale, 349, 286, 65);
        field(Weight, 349, 323, 65);
        auto tabs = new panel::Tabs;
        tabs->m = m;
        tabs->box = Rect(434, 51, 389, 21);
        addChild(tabs);
        auto editor = new panel::Editor;
        editor->m = m;
        editor->box = Rect(430, 75, 397, 276);
        editor->setVisible(false);
        addChild(editor);
    }
    void appendContextMenu(Menu* menu) override {
        CvBankPanel::appendContextMenu(menu);
        auto m = static_cast<Drift*>(module);
        if (!m)
            return;
        int64_t modId = m->id;
        menu->addChild(createSubmenuItem("Initialize Drift", "", [modId](Menu* sub) {
            sub->addChild(createMenuLabel("Clears all tracks, scenes, motifs and takes"));
            sub->addChild(createMenuItem("Reset everything and stop", "", [modId]() {
                if (auto* widget = APP->scene->rack->getModule(modId))
                    widget->resetAction();
            }));
        }));
        int track=m->val(Selected);
        menu->addChild(createMenuItem("Rhythm editor","Track "+std::to_string(track+1),
            [modId,track]{panel::openRhythm(modId,track);}));
        auto choice = [&](int i, std::string name, std::vector<std::string> labels) {
            menu->addChild(createIndexSubmenuItem(
                name, labels,
                [modId, i]() {
                    auto* d = panel::findDrift(modId);
                    return d ? d->val(i) : 0;
                },
                [modId, i, name](size_t x) {
                    auto* d = panel::findDrift(modId);
                    if (!d)
                        return;
                    int before = d->val(i);
                    if (before == int(x))
                        return;
                    auto h = new history::ParamChange;
                    h->name = "change " + name;
                    h->moduleId = d->id;
                    h->paramId = i;
                    h->oldValue = before;
                    h->newValue = x;
                    d->params[i].setValue(x);
                    APP->history->push(h);
                }));
        };
        menu->addChild(new MenuSeparator);
        menu->addChild(createMenuItem("Open visual manual", "",
                                      [url = m->model->getManualUrl()] { rack::system::openBrowser(url); }));
        menu->addChild(new MenuSeparator);
        auto chooseMeter = [modId](Menu* dest,int index,std::string name) {
            auto host = panel::findDrift(modId);
            if (!host) return;
            int value = host->meters[index].load();
            auto sig = sc::Meter::unpack(value);
            dest->addChild(createSubmenuItem(name, index && !value ? "Global" : sig.name()+"  "+sig.groups(),
                [modId,index,value](Menu* list) {
                    sc::meterMenu(list,value,[modId,index](int code) {
                        auto d = panel::findDrift(modId);
                        if (!d) return;
                        int old = d->meters[index].exchange(code);
                        sc::pushPropertyAction<Drift,int>(d,"Change meter",old,code,
                            [index](Drift* target,const int& x) { target->meters[index] = x; });
                    },index!=0);
                }));
        };
        auto current = sc::Meter::unpack(m->val(Run) ? m->activeMeter.load() : m->meters[0].load());
        menu->addChild(createMenuLabel("Current bar  "+current.name()+"   "+current.groups()));
        chooseMeter(menu,0,"Meter");
        chooseMeter(menu,9+m->val(Selected),"Track "+std::to_string(m->val(Selected)+1)+" meter");
        menu->addChild(createSubmenuItem("FORM meters","",[chooseMeter](Menu* list) {
            for (int i=0;i<8;++i) chooseMeter(list,1+i,"Part "+std::to_string(i+1));
        }));
        choice(Color, "Accent color", {"Red", "Yellow", "Green", "Blue", "Turquoise", "Purple"});
        choice(Poly, "Output grouping", {"Mono", "Pairs", "Groups of four", "All on 8"});
        choice(Bipolar, "Drift range", {"0 to 10 V", "-5 to 5 V"});
        choice(StopClock, "Clock during freeze", {"Run", "Stop"});
        choice(VoiceLeading, "Chord voice leading", {"Direct", "Smooth"});
        choice(ChordTiming, "Chord input timing", {"Note", "Beat", "Bar"});
        choice(Scale, "Scale", {modes, modes + 14});
        int t = m->val(Selected);
        menu->addChild(
            createMenuLabel("Track " + std::to_string(t + 1) + " / " + jobs[m->val(Ensemble + t)]));
        auto pick = [modId](Menu* sub, int id, std::string name, std::vector<std::string> items) {
            sub->addChild(createIndexSubmenuItem(
                name, items,
                [modId, id]() {
                    auto* d = panel::findDrift(modId);
                    return d ? d->val(id) : 0;
                },
                [modId, id](size_t i) {
                    if (auto* d = panel::findDrift(modId))
                        panel::setValue(d, id, int(i));
                }));
        };
        auto slider = [modId](Menu* sub, int id) {
            auto* d = panel::findDrift(modId);
            if (!d)
                return;
            auto s = new ui::Slider;
            s->quantity = d->getParamQuantity(id);
            s->box.size.x = 290;
            sub->addChild(s);
        };
        menu->addChild(createSubmenuItem("Start from", "", [modId, t](Menu* sub) {
            auto* dm = panel::findDrift(modId);
            if (!dm)
                return;
            sub->addChild(createMenuLabel("Keeps written steps. Undo with Ctrl+Z."));
            bool locked = dm->val(extra(t, Protect));
            auto start = [=](std::string title, int job, int rate, int gate, int air, int memory, int arp) {
                sub->addChild(createMenuItem(
                    title, "",
                    [modId, t, job, rate, gate, air, memory, arp]() {
                        auto* d = panel::findDrift(modId);
                        if (!d)
                            return;
                        auto h = new history::ComplexAction;
                        h->name = "set Drift starting point";
                        auto change = [&](int id, int value) {
                            auto c = new history::ParamChange;
                            c->moduleId = d->id;
                            c->paramId = id;
                            c->oldValue = d->val(id);
                            c->newValue = value;
                            h->push(c);
                            d->params[id].setValue(value);
                        };
                        change(Ensemble + t, job);
                        change(trackParamId(t, Rate), rate);
                        change(trackParamId(t, Gate), gate);
                        change(Breath + t, air);
                        change(Memory + t, memory);
                        change(ArpMode + t, arp);
                        change(Dialogue + t, 0);
                        change(Journey + t, 0);
                        change(Colour + t, 0);
                        APP->history->push(h);
                    },
                    locked));
            };
            start("Steady bass", 1, 17, 60, 0, 0, 0);
            start("Returning lead", 2, 17, 72, 20, 65, 0);
            start("Sparse counter melody", 3, 17, 48, 55, 0, 0);
            start("Slow pad", 4, 11, 96, 0, 0, 0);
            start("Climbing arp", 5, 20, 40, 0, 0, 8);
            start("Syncopated pulse", 6, 19, 32, 28, 0, 0);
            start("Airy ornaments", 7, 20, 24, 44, 30, 0);
        }));
        menu->addChild(createSubmenuItem("Ensemble", jobs[m->val(Ensemble + t)], [modId, t, pick, slider](Menu* sub) {
            auto* dm = panel::findDrift(modId);
            if (!dm)
                return;
            sub->addChild(createMenuLabel("Role shapes generated notes. Free restores them."));
            pick(sub, Ensemble + t, "Role", {jobs, jobs + 8});
            sub->addChild(createSubmenuItem("Arp pattern", arpNames[dm->val(ArpMode + t)], [modId, t](Menu* arp) {
                auto* d = panel::findDrift(modId);
                if (!d)
                    return;
                arp->addChild(createMenuLabel("Choose Arp as the track role to hear these"));
                int curArp = d->val(ArpMode + t);
                int seed = d->val(trackParamId(t, Seed));
                for (int i = 0; i < 16; i++) {
                    if (i == 0 || i == 5 || i == 10)
                        arp->addChild(createMenuLabel(i == 0   ? "Directions"
                                                      : i == 5 ? "Anchors & climbs"
                                                               : "Alternating notes"));
                    std::string path;
                    for (int j = 0; j < 8; j++)
                        path += char('1' + arpIndex(i, j, 4, seed));
                    arp->addChild(
                        createMenuItem(std::string(curArp == i ? "* " : "") + arpNames[i], path,
                                       [modId, t, i]() {
                                           if (auto* x = panel::findDrift(modId))
                                               panel::setValue(x, ArpMode + t, i);
                                       }));
                }
            }));
            slider(sub, ArpSpan + t);
            slider(sub, ArpOffset + t);
            sub->addChild(new ui::MenuSeparator);
            sub->addChild(createMenuLabel("Breath leaves gaps near phrase endings"));
            slider(sub, Breath + t);
            sub->addChild(createMenuLabel("Memory recalls notes from four bars ago"));
            slider(sub, Memory + t);
            pick(sub, Colour + t, "Borrow", {colours, colours + 6});
            pick(sub, Journey + t, "Journey", {journeys, journeys + 8});
            sub->addChild(createMenuLabel("Conversation listens to the last bar of Follow"));
            pick(sub, trackParamId(t, Follow), "Follow", {"Off", "1", "2", "3", "4", "5", "6", "7", "8"});
            pick(sub, Dialogue + t, "Conversation", {dialogues, dialogues + 6});
        }));
        menu->addChild(createSubmenuItem("Melody & harmony", "", [t, pick, slider](Menu* sub) {
            pick(sub, Landing + t, "Land on", {"Off", "Root", "Third", "Rest"});
            pick(sub, PhraseAt + t, "Phrase length", {"2 steps", "4 steps", "8 steps", "16 steps"});
            pick(sub, SpaceFrom + t, "Leave space for",
                 {"Off", "Track 1", "Track 2", "Track 3", "Track 4", "Track 5", "Track 6", "Track 7",
                  "Track 8"});
            slider(sub, SpaceDepth + t);
            sub->addChild(new ui::MenuSeparator);
            pick(sub, music(t, Contour), "Contour", {contours, contours + 5});
            slider(sub, music(t, Gravity));
            slider(sub, music(t, Tension));
            pick(sub, RoleAt + t, "Chord voice", {roles, roles + 7});
            slider(sub, music(t, VoiceShift));
            slider(sub, music(t, Spacing));
            sub->addChild(createMenuLabel("Relate uses the source set in Follow"));
            pick(sub, trackParamId(t, Follow), "Follow", {"Off", "1", "2", "3", "4", "5", "6", "7", "8"});
            pick(sub, music(t, Relation), "Relate", {relations, relations + 5});
            slider(sub, music(t, Interaction));
        }));
        menu->addChild(createSubmenuItem("Motif & evolution", "", [modId, t, pick, slider](Menu* sub) {
            auto* dm = panel::findDrift(modId);
            if (!dm)
                return;
            int n = dm->motifs[t].length;
            sub->addChild(createMenuItem(n ? "Replace motif" : "Remember current phrase",
                                         string::f("%d steps", n), [modId, t]() {
                                             if (auto* d = panel::findDrift(modId))
                                                 d->send(SaveIdea, t);
                                         }));
            pick(sub, music(t, Idea), "Transform", {transformations, transformations + 7});
            slider(sub, music(t, Fragment));
            slider(sub, music(t, TransposeIdea));
            for (int i = Distance; i <= ReturnAfter; i++)
                slider(sub, music(t, i));
            sub->addChild(createMenuLabel("Store a BANK scene to keep a variation"));
            sub->addChild(createMenuItem(
                "Pin this version over current steps", "",
                [modId, t]() {
                    if (auto* d = panel::findDrift(modId))
                        d->send(PrintIdea, t);
                },
                dm->val(extra(t, Protect))));
            sub->addChild(createMenuItem(
                "Clear motif", "",
                [modId, t]() {
                    if (auto* d = panel::findDrift(modId))
                        d->send(EraseIdea, t);
                },
                !n));
        }));
        menu->addChild(createSubmenuItem("Capture", "", [modId, t, pick, slider](Menu* sub) {
            auto* dm = panel::findDrift(modId);
            if (!dm)
                return;
            auto& a = dm->takes[t];
            if (a.undo) {
                sub->addChild(createMenuItem(
                    "Undo Keep Take", "",
                    [modId, t]() {
                        if (auto* d = panel::findDrift(modId))
                            d->send(TakeAction, t, UndoTake);
                    },
                    dm->val(extra(t, Protect))));
                sub->addChild(createMenuItem("Forget undo point", "", [modId, t]() {
                    if (auto* d = panel::findDrift(modId))
                        d->send(TakeAction, t, Discard);
                }));
            } else if (!a.ready) {
                sub->addChild(createMenuItem(
                    "Keep Take", "Last 2 bars > EDIT",
                    [modId, t]() {
                        if (auto* d = panel::findDrift(modId)) {
                            panel::setValue(d, Page, 1);
                            d->send(TakeAction, t, Grab);
                        }
                    },
                    dm->recordedBars < 2));
                for (int i = 0; i < 3; i++) {
                    int end = dm->finds[t][i].end, back = dm->barNumber - end;
                    if (end < 2 || back < 0 || back > 62 || end > 8000000)
                        continue;
                    sub->addChild(createMenuItem(i == 0   ? "Motif return"
                                                 : i == 1 ? "Rhythm change"
                                                          : "Root landing",
                                                 string::f("Bars %d-%d", end - 1, end), [modId, t, end]() {
                                                     if (auto* d = panel::findDrift(modId)) {
                                                         panel::setValue(d, Page, 1);
                                                         d->send(TakeAction, t, 6 + end);
                                                     }
                                                 }));
                }
            } else
                sub->addChild(createMenuItem("Compare take in EDIT", "", [modId]() {
                    if (auto* d = panel::findDrift(modId))
                        panel::setValue(d, Page, 1);
                }));
            sub->addChild(new ui::MenuSeparator);
            pick(sub, RecordExternal, "Record", {"Drift outputs", "CHRD pitch + FILL IN gate"});
            sub->addChild(createMenuLabel(string::f("%d complete bars / 64", dm->recordedBars.load())));
            slider(sub, CaptureBack);
            slider(sub, CaptureBars);
            sub->addChild(createMenuLabel("Store a BANK scene first to keep the original"));
            sub->addChild(createMenuItem(
                "Replace track with captured bars", "",
                [modId, t]() {
                    if (auto* d = panel::findDrift(modId))
                        d->send(RecallBars, t);
                },
                a.ready || dm->val(extra(t, Protect))));
        }));
        menu->addChild(createSubmenuItem("Arrangement", "", [modId, pick, slider](Menu* sub) {
            auto* dm = panel::findDrift(modId);
            if (!dm)
                return;
            slider(sub, LoopFrom);
            slider(sub, LoopThrough);
            pick(sub, Ending, "End of chain", {"Keep playing", "Stop transport"});
            sub->addChild(createMenuItem("Exit loop into outro", "", [modId]() {
                if (auto* d = panel::findDrift(modId))
                    d->send(FinishLoop, 0);
            }));
            for (int i = 0; i < 8; i++) {
                sub->addChild(createSubmenuItem(
                    "Part " + std::to_string(i + 1), partNames[dm->val(TitleAt + i)],
                    [modId, i, pick, slider](Menu* part) {
                        pick(part, TitleAt + i, "Part name", {partNames, partNames + 12});
                        pick(part, SceneName + i, "BANK " + std::to_string(i + 1) + " name",
                             {partNames, partNames + 12});
                        slider(part, RepeatsAt + i);
                        slider(part, JumpAt + i);
                        pick(part, TransitionAt + i, "Transition", {transitions, transitions + 4});
                        part->addChild(createMenuItem("Jump on next bar", "", [modId, i]() {
                            if (auto* d = panel::findDrift(modId)) {
                                panel::setValue(d, FormOn, 1);
                                d->send(QueuePart, i);
                            }
                        }));
                    }));
            }
        }));
        menu->addChild(createSubmenuItem("CV & link", "", [t, pick, slider](Menu* sub) {
            pick(sub, MacroInput, "WT input", {macros, macros + 5});
            slider(sub, music(t, Energy));
            pick(sub, WideSeed, "Seed CV", {"0-999", "0-999999"});
            pick(sub, LinkLeft, "Transport & scenes", {"Independent", "Follow Drift on left"});
        }));
        menu->addChild(createMenuItem("Clear step edits on this track", "", [modId, t]() {
            if (auto* d = panel::findDrift(modId))
                d->send(ClearEdits, t);
        }));
        choice(trackParamId(t, Direction), "Direction", {walks, walks + 15});
        choice(trackParamId(t, Follow), "Follow", {"Off", "1", "2", "3", "4", "5", "6", "7", "8"});
        for (int c = drift::Level; c <= Offset; c++) {
            auto s = new ui::Slider;
            s->quantity = m->getParamQuantity(trackParamId(t, c));
            s->box.size.x = 240;
            menu->addChild(s);
        }
    }
};
