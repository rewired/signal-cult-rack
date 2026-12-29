#include <engine/Engine.hpp>
#include <history.hpp>
#include <context.hpp>
#include <random.hpp>
#undef PRIVATE
#include "../../src/filtercult/plugin.cpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>

#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr, "%s:%d failed %s\n", __FILE__, __LINE__, #test); \
    std::exit(EXIT_FAILURE); \
} } while (false)

namespace {
struct Rig {
    std::unique_ptr<FilterRite> module = std::make_unique<FilterRite>();
    FilterRite& d = *module;
    int64_t frame = 0;
    float sr = 48000;

    Rig() {
        d.outputs[0].channels = d.outputs[1].channels = 1;
        d.inputs[LEFT].channels = 1;
    }
    void rate(float value) {
        sr = value;
        d.onSampleRateChange({sr, 1.f / sr});
    }
    float step(bool bypass = false) {
        const engine::Module::ProcessArgs args{sr, 1.f / sr, frame++};
        if (bypass) d.processBypass(args);
        else d.process(args);
        return d.outputs[0].getVoltage();
    }
    void set(int id, float value) { d.params[id].setValue(value); }
    void cable(int id, float volts) {
        d.inputs[id].channels = 1;
        d.inputs[id].setVoltage(volts);
    }
};

// A catalogue entry must change audio. Avoid mirror positions on the modal resonator.
void extendedControls() {
    int count=0;
    for(int mode=0;mode<ModeCount;mode++)for(int k=0;k<2;k++){
        if(auxName(mode,k+2).empty())continue;
        auto low=std::make_unique<Channel>(),high=std::make_unique<Channel>();
        Setting s;
        s.p.mode=mode;s.p.resonance=72;s.p.shape=s.p.detail=64;s.p.drive=0;
        s.patched=true;
        std::mt19937 rng(456);
        double delta=0;
        for(int i=0;i<62000;i++){
            s.held=i>9800&&i<53000;
            double x=(rng()/double(rng.max())-.5)*((i%7900<2000)?5:.002);
            double& value=k?s.d:s.c;
            value=.05;
            double a=low->tick(x,s);
            value=.78;
            double b=high->tick(x,s);
            CHECK(std::isfinite(a)&&std::isfinite(b));
            delta=std::max(delta,std::abs(a-b));
        }
        if(delta<1e-10)std::fprintf(stderr,"Model %d, %s unchanged\n",mode+1,auxName(mode,k+2).c_str());
        CHECK(delta>=1e-10);
        count++;
    }
    CHECK(count==37);
    std::printf("PASS %d C/D assignments change audio\n",count);
}

void classic() {
    Rig rig;
    auto& d = rig.d;
    for (int sr : {44100, 48000, 88200, 96000, 192000}) {
        rig.rate(sr);
        for (int mode : {kClassicLow12, kClassicHigh12, kClassicBand12}) {
            // Fixed controls must retain the measured two-pass response below the limiter knee.
            auto tables = FilterTables::ForSampleRate(sr);
            for (double cutoff : {25., 76., 119.}) {
                VoiceFilter filter;
                filter.Prepare(sr);
                filter.Reset();
                filter.SetModulatedResonance(mode, cutoff, 63.5);
                double low = 0, band = 0, high = 0;
                const double f = tables->SvfF(cutoff);
                for (int i = 0; i < 1024; ++i) {
                    const double x = i == 0 ? .001 : 0.;
                    for (int k = 0; k < 2; ++k) {
                        low += f * band;
                        high = .65 * x - low - .5 * band;
                        band += f * high;
                    }
                    const double expected = mode == kClassicLow12 ? low : mode == kClassicHigh12 ? high : band;
                    CHECK(std::abs(filter.Process(x) - expected) < 1e-10);
                }
            }
            rig.set(TYPE, mode);
            rig.set(CUT, .5f);
            for (float res : {.99f, 1.f}) {
                d.channels[0].reset();
                rig.set(RES, res);
                uint32_t state = 7;
                int rails = 0;
                double power = 0;
                for (int i = 0; i < 2 * sr; ++i) {
                    state = state * 1664525u + 1013904223u;
                    rig.cable(CUT, i < sr ? 10.f * (state >> 8) / 16777216.f - 5.f : 0.f);
                    rig.cable(LEFT, i < sr ? 2.5f * std::sin(i * .036f) : 0.f);
                    float y = rig.step();
                    CHECK(std::isfinite(y) && std::abs(y) <= 12 && d.channels[0].mode == mode);
                    if (i < sr) power += y * y;
                    if (i >= sr) rails += std::abs(y) >= 12;
                    if (res < 1.f && i > 2 * sr - 256) CHECK(std::abs(y) < .001f);
                }
                CHECK(power > 1 && rails < sr / 10);
            }
        }
    }
    std::puts("PASS Classic fixed response, fast cutoff CV and recovery at five rates");
}

void gates() {
    Rig rig;
    auto& d = rig.d;
    rig.set(TYPE, kModernLow6);
    rig.step();
    rig.cable(NOTE, 0);
    rig.cable(GATE, .5f);
    rig.cable(LEFT, 3);
    for (int i = 0; i < 2048; ++i) CHECK(rig.step() == 0);
    for (int type : std::array<int,4>{Freeze, kGateLow, kGateAmp, kGateCombined}) {
        rig.set(TYPE, type);
        rig.step();
        rig.set(TYPE, kModernLow6);
        for (int i = 0; i < 256; ++i) CHECK(rig.step() == 0);
    }
    rig.cable(GATE, 1);
    rig.step();
    rig.cable(GATE, .5f);
    for (int i = 0; i < 4096; ++i) rig.step();
    CHECK(rig.step() > 2.99f);
    rig.cable(GATE, .1f);
    for (int i = 0; i < 4096; ++i) rig.step();
    CHECK(std::abs(rig.step()) < .0001f);
    rig.set(MIX, 0);
    CHECK(rig.step() == 3.f);

    Rig pluck;
    pluck.set(TYPE, Pluck);
    pluck.cable(GATE, 10);
    float peak = 0;
    for (int i = 0; i < 16000; ++i) peak = std::max(peak, std::abs(pluck.step()));
    CHECK(peak > .1f);
    pluck.cable(RIGHT, 0);
    for (int i = 0; i < 2048; ++i) {
        pluck.step();
        CHECK(pluck.d.outputs[1].getVoltage() == 0);
    }
    pluck.set(TYPE, kModernLow6);
    pluck.step();
    pluck.set(TYPE, Pluck);
    for (int i = 0; i < 2048; ++i) CHECK(pluck.step() == 0);
    pluck.d.inputs[GATE].channels = 0;
    pluck.step();
    pluck.cable(GATE, 10);
    peak = 0;
    for (int i = 0; i < 2048; ++i) {
        float l = pluck.step();
        CHECK(l == pluck.d.outputs[1].getVoltage());
        peak = std::max(peak, std::abs(l));
    }
    CHECK(peak > .1f);
    std::puts("PASS physical gate edges, model changes and stereo pluck");
}

void bankReuse() {
    for (int mode : {kClassicLow12, kModernLow24}) {
        Rig r;
        Playlist list;
        list.steps = {{mode, Smooth}, {kClassicLow24, Hard}, {mode, Hard}};
        r.d.install(list);
        r.d.running = true;
        r.set(CUT, .12f);
        r.cable(LEFT, 4);
        for (int i = 0; i < 2000; ++i) r.step();
        CHECK(r.step() > 1);
        r.cable(LEFT, 0);
        r.d.jump = 1;
        for (int i = 0; i < 48000; ++i) r.step();
        CHECK(std::abs(r.step()) < 1e-6f);
        r.d.jump = 2;
        for (int i = 0; i < 512; ++i) CHECK(std::abs(r.step()) < 1e-6f);
    }
}

void orbitFade() {
    Rig r, mono, orbit;
    Playlist list;
    list.steps = {{kClassicLow12, Crossfade, 500}, {StereoOrbit, Crossfade, 500}};
    r.d.install(list);
    r.d.running = true;
    mono.set(TYPE, kClassicLow12);
    orbit.set(TYPE, StereoOrbit);
    for (int i = 0; i < 5000; ++i) {
        r.cable(LEFT, 4);
        mono.cable(LEFT, 4);
        r.step();
        mono.step();
    }
    for (int to : {1, 0}) {
        r.d.jump = to;
        if (!to) mono.d.onReset({});
        mono.set(TYPE, kClassicLow12);
        for (int i = 0; i < 24000; ++i) {
            float x = 3.f * std::sin(i * .05f);
            for (Rig* rig : {&r, &mono, &orbit}) {
                rig->cable(LEFT, x);
                rig->step();
            }
            float t = float(i) / 24000;
            for (int side : {0, 1}) {
                float a = mono.d.outputs[side].getVoltage(), b = orbit.d.outputs[side].getVoltage();
                CHECK(std::abs(r.d.outputs[side].getVoltage() - (to ? a+(b-a)*t : b+(a-b)*t)) < 2e-5f);
            }
        }
    }
}

void playlistFreeze() {
    for (bool spill : {false, true}) {
        Rig r;
        r.d.install(factoryLists().back());
        r.d.running = true;
        for (int i = 0; i < 48000; ++i) {
            r.cable(LEFT, 4.f * std::sin(i * .06f));
            r.step();
        }
        r.cable(LEFT, 0);
        auto peak = [&](int frames) {
            float result = 0;
            while (frames--) result = std::max(result, std::abs(r.step()));
            return result;
        };
        CHECK(peak(4096) > .1f);
        if (spill) {
            r.d.jump = 1;
            peak(48000);
            CHECK(peak(4096) > .1f);
            CHECK(r.d.tails[0].left == 240000 - 48000 - 4096);
            peak(240000 - 48000 - 4096 - 4800);
            CHECK(peak(4800) > .1f && !r.d.tails[0].left);
            CHECK(peak(1024) < 1e-5f);
        } else {
            r.step(true);
            CHECK(peak(4096) > .1f);
            // The expander can keep A high or release it during bypass.
            ControlModule ctl;
            ctl.rightExpander.module = &r.d;
            r.d.leftExpander.module = &ctl;
            r.set(auxParam(0, 0), .25f);
            r.set(auxParam(0, 0, true), -1);
            auto send = [&](float volts) {
                ctl.inputs[3].channels = 1;
                ctl.inputs[3].setVoltage(volts);
                ctl.process({48000, 1.f/48000, r.frame});
                std::swap(r.d.leftExpander.consumerMessage, r.d.leftExpander.producerMessage);
            };
            send(-7);
            r.step(true);
            CHECK(peak(4096) > .1f);
            send(0);
            r.step(true);
            send(-7);
            CHECK(peak(4096) < 1e-5f);
            r.d.leftExpander.module = nullptr;
            ctl.rightExpander.module = nullptr;
        }
    }
}

void bypass() {
    Rig rig;
    rig.cable(LEFT, NAN);
    rig.cable(RIGHT, INFINITY);
    CHECK(rig.step(true) == 0 && rig.d.outputs[1].getVoltage() == 0);
    rig.cable(LEFT, 16);
    rig.d.inputs[RIGHT].channels = 0;
    CHECK(rig.step(true) == 16 && rig.d.outputs[1].getVoltage() == 16);
    rig.set(TYPE, Freeze);
    for (int i = 0; i < 16000; ++i) {
        rig.cable(LEFT, i < 5000 ? std::sin(.15 * i) : 0.);
        rig.cable(GATE, i < 4000 ? 0 : 10);
        rig.step();
    }
    for (int i = 0; i < 1024; ++i) CHECK(rig.step(true) == 0);
    float peak = 0;
    for (int i = 0; i < 2048; ++i) peak = std::max(peak, std::abs(rig.step()));
    CHECK(peak > .1f);
    rig.cable(GATE, 0);
    rig.step(true);
    rig.cable(GATE, 10);
    rig.step(true);
    for (int i = 0; i < 4096; ++i) CHECK(rig.step() == 0);
    rig.d.inputs[LEFT].channels = 2;
    rig.step();
    rig.d.running = true;
    rig.step();
    rig.d.jump = 1;
    rig.step();
    CHECK(rig.d.tails[1].second && rig.d.tails[1].left > 0);
    rig.d.inputs[LEFT].channels = 1;
    rig.step(true);
    rig.d.inputs[LEFT].channels = 2;
    rig.step(true);
    CHECK(!rig.d.tails[1].second && !rig.d.tails[1].left);
    CHECK(rig.d.alternate[2].mode == -1 && rig.d.channels[2].mode == -1);
    std::puts("PASS finite transparent bypass and held/released spectrum");
}

// Recompute the original tree directly, without using the coefficient cache.
void fractalResponse() {
    double maxError = 0;
    for (double rate : {44100., 48000., 96000., 192000.}) {
        Channel channel;
        channel.prepare(rate);
        Setting s;
        s.p.mode = Fractal;
        Section bank[15]{};
        for (int i = 0; i < 16384; ++i) {
            s.cutoff = ((i / 5) * 17) % 128;
            s.p.shape = (i / 37) % 128;
            s.p.detail = (i / 23) % 128;
            s.p.resonance = (i / 3) % 128;
            const double x = ((i * 13) % 31 - 15) * .01;
            const double f = std::min(.43, 18 * std::exp2(s.cutoff / 12.7) / rate);
            const double damp = .04 + 1.1 * (1 - s.p.resonance / 127.);
            double sum = 0;
            for (int j = 0; j < 15; ++j) {
                double offset = 0, step = .3 + 1.7 * (s.p.shape / 127.), weight = 1;
                for (int node = j + 1; node > 1; node /= 2) {
                    offset += (node & 1) ? step : -step;
                    step *= .38;
                    weight *= .22 + .48 * (s.p.detail / 127.);
                }
                const double freq = f * std::exp2(offset);
                if (freq >= .435) continue;
                const double g = Section::coeffG(freq);
                sum += weight * bank[j].runBp(FilterModel::Drive(x, s.p.drive), g, 1 / (1 + g * (g + damp)));
            }
            const double error = std::abs(channel.tick(x, s) - fastTanh(sum * std::sqrt(damp)));
            CHECK(error < 1e-8);
            maxError = std::max(maxError, error);
        }
    }
    std::printf("PASS Fractal Bank reference tree (max error %.3g)\n", maxError);
}

void coefficients() {
    Rig rig;
    auto& d = rig.d;
    for (int model : std::array<int, 2>{Fractal, kClassicDiode}) {
        rig.set(TYPE, model);
        d.inputs[LEFT].channels = d.inputs[RIGHT].channels = d.inputs[CUT].channels = 16;
        auto ref = std::make_unique<Channel[]>(32);
        for (int i = 0; i < 2048; ++i) {
            rig.set(CUT, .5f);
            rig.set(SHAPE, float((i / 37) % 13) / 12);
            rig.set(DETAIL, float((i / 19) % 8) / 7);
            rig.set(RES, float((i / 23) % 10) / 9);
            for (int ch = 0; ch < 16; ++ch) {
                d.inputs[CUT].setVoltage(float(((i / 3 + (i % 7 ? ch / 4 : ch)) % 81) - 40) / 10, ch);
                d.inputs[LEFT].setVoltage(.25f * (ch + 1), ch);
                d.inputs[RIGHT].setVoltage(-.1f * (16 - ch), ch);
            }
            rig.step();
            for (int ch = 0; ch < 16; ++ch) {
                float v[COUNT];
                for (int j = 0; j < COUNT; ++j) v[j] = d.params[j].getValue();
                v[CUT] += .1f * d.inputs[CUT].getVoltage(ch);
                auto s = FilterRite::setting(v, true, d.tuning);
                for (int side : {0, 1}) {
                    double x = d.inputs[LEFT + side].getVoltage(ch) * .2;
                    double wet = ref[2 * ch + side].tick(x, s);
                    CHECK(std::abs(d.outputs[side].getVoltage(ch) - std::clamp(5 * wet, -12., 12.)) < 1e-5);
                }
            }
        }
    }
    std::puts("PASS 32 independent DSP references under shared and distinct polyphonic CV");
}

void resetAndCounters() {
    // Use the same compiled tick for both histories. With unsafe math, GCC can
    // reassociate one inlined call differently and defeat the bit-exact check.
    auto volatile tick = &Channel::tick;
    for (double rate : {44100., 48000., 88200., 96000., 192000.}) {
        Channel used, fresh;
        Setting s;
        s.p.mode = kSampleHold;
        s.p.detail = 90;
        for (int i = 0; i < 3000; ++i) used.tick(.2, s);
        used.prepare(rate);
        fresh.prepare(rate);
        for (int pass = 0; pass < 2; ++pass) {
            used.reset();
            fresh.reset();
            for (int i = 0; i < 5000; ++i) {
                double x = (i % 13) * .01;
                CHECK((used.*tick)(x, s) == (fresh.*tick)(x, s));
            }
            for (int i = 0; i < 700; ++i) used.tick(.2, s);
        }
        s.p.shape = 0;
        for (double cut : {0., 64., 127.}) {
            s.cutoff = cut;
            used.reset();
            int wait = FilterModel::HoldWait(cut, rate);
            for (int i = 0; i < wait; ++i) CHECK(used.tick(.1, s) == 0);
            CHECK(used.tick(.1, s) == .1);
        }
    }
    CHECK(FilterModel::HoldWait(0, INFINITY) == 0);
    CHECK(FilterModel::HoldWait(-1e9, 48000) == FilterModel::HoldWait(0, 48000));
    Quadrature iq;
    iq.normCount = 255;
    iq.oscRe = 2;
    iq.shift(0, .1, 1);
    CHECK(iq.normCount == 0 && std::abs(std::hypot(iq.oscRe, iq.oscIm) - 1.) < 1e-9);
    std::puts("PASS deterministic jitter, preview timing and bounded quadrature counter");
}

void analyzer() {
    Rig rig;
    auto& d = rig.d;
    auto display = std::make_unique<Display>();
    display->m = &d;
    rig.set(TYPE, kModernLow6);
    rig.set(MIX, 0);
    for (int i = 0; i < 48000; ++i) {
        rig.cable(LEFT, i < 16384 ? 4 : 0);
        rig.step();
    }
    display->update();
    for (auto sample : display->history) CHECK(sample.dry == 0 && sample.wet == 0);
    rig.cable(NOTE, 0);
    rig.cable(GATE, 0);
    rig.cable(LEFT, 3);
    auto refresh = [&] {
        for (int i = 0; i < 64; ++i) rig.step();
        display->last = -1;
        display->update();
    };
    refresh();
    CHECK(display->traces[2][10] > 70);
    rig.set(MIX, 1);
    refresh();
    for (auto value : display->traces[2]) CHECK(value == 0);
    d.inputs[NOTE].channels = d.inputs[GATE].channels = 0;
    d.inputs[CUT].channels = 16;
    rig.set(CUT, .5f);
    for (int pass = 0; pass < 2; ++pass) {
        for (int ch = 0; ch < 16; ++ch)
            d.inputs[CUT].setVoltage((pass ? 1.f : -4.f) + ch * .1f, ch);
        refresh();
        CHECK(display->summed);
        for (int ch = 0; ch < 16; ++ch) {
            const auto& voice = display->live[ch];
            CHECK(voice.visible);
            CHECK(std::abs(voice.values[CUT] - (.5f + d.inputs[CUT].getVoltage(ch) * .1f)) < .00001f);
        }
    }
    d.hidden = 0xaaaa;
    d.notes = true;
    auto json = d.dataToJson();
    d.onReset({});
    CHECK(!d.hidden && !d.notes && d.selected == -1 && d.voices == 1);
    display->update();
    for (auto sample : display->history) CHECK(sample.dry == 0 && sample.wet == 0);
    CHECK(!display->live[0].visible);
    d.dataFromJson(json);
    json_decref(json);
    CHECK(d.hidden == 0xaaaa && d.notes && d.selected == -1);
    std::puts("PASS latest analyzer window, gate/dry preview, SUM, reset and patch restore");
}

void snapshots() {
    FilterRite::VoiceView view;
    FilterRite::Snapshot last;
    last.values.fill(.25f);
    view.seq = 1;
    CHECK(!view.snapshot(last) && last.values[CUT] == .25f && last.gate);
    view.seq = 0;
    auto scope = std::make_unique<AnalyzerHistory>();
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for (int i = 1; i <= 100000; ++i) {
            float v[COUNT];
            std::fill_n(v, COUNT, float(i));
            view.publish(v, i & 1, true, false, float(i));
            scope->push({float(i), -float(i), i});
        }
        done.store(true);
    });
    do {
        if (view.snapshot(last) && last.visible) {
            for (float v : last.values) CHECK(v == last.gain);
            CHECK(last.gate == bool(int(last.gain) & 1));
        }
        auto end = scope->end.load();
        Sample sample;
        if (end && scope->read(end - 1, sample))
            CHECK(sample.dry == end && sample.wet == -float(end) && sample.channel == int(end));
    } while (!done.load());
    writer.join();
    CHECK(view.snapshot(last) && last.gain == 100000);
    std::puts("PASS contended snapshots and concurrent analyzer reads");
}
}

void browserPreview(){
    Rig rig;
    auto& m=rig.d;
    APP->engine->addModule(&m);
    rig.set(TYPE,kClassicHigh12);
    const auto saved=BrowserState::from(&m);
    widget::Widget scene;
    scene.box.size={880,576};
    auto b=new FilterBrowser(&m,false);
    scene.addChild(b);
    scene.step();
    auto click=[&](Vec p){
        widget::Widget::ButtonEvent e{};
        e.pos=b->origin.plus(p.mult(b->scale));
        e.action=GLFW_PRESS;e.button=GLFW_MOUSE_BUTTON_LEFT;
        b->onButton(e);
    };
    auto level=[&](){
        scene.step();
        double energy=0;
        for(int i=0;i<4096;i++){
            rig.cable(LEFT,2.f*std::sin(i*.125f));
            float out=rig.step();
            if(i>=2048)energy+=out*out;
        }
        return energy;
    };
    const double original=level();
    b->offset=int(std::find(b->matches.begin(),b->matches.end(),kClassicLow12)-b->matches.begin());
    click({320,135});
    const double low=level();
    CHECK(m.tails[0].now.p.mode==kClassicLow12);
    CHECK(std::abs(low-original)>1.);
    click(b->center(0));
    widget::EventContext ctx;
    widget::Widget::DragStartEvent start{};start.context=&ctx;
    b->onDragStart(start);
    CHECK(ctx.target==b);
    widget::Widget::DragMoveEvent move{};move.mouseDelta={0,65};
    b->onDragMove(move);b->onDragEnd({});
    CHECK(level()<low*.1);
    CHECK(BrowserState::from(&m)==saved);
    widget::Widget::HoverKeyEvent esc{};esc.action=GLFW_PRESS;esc.key=GLFW_KEY_ESCAPE;
    b->onHoverKey(esc);
    CHECK(std::abs(level()-original)<.01);
    CHECK(BrowserState::from(&m)==saved);
    b=new FilterBrowser(&m,false);
    scene.addChild(b);
    scene.step();
    b->model=Modal;
    for(int i=0;i<8;i++){
        for(bool ring:{false,true}){
            float before=b->value(i,ring);
            Vec p=b->center(i);
            if(ring)p.x+=b->geom(i).size*.48f;
            click(p);
            CHECK(b->drag==i&&b->ring==ring);
            move.mouseDelta.y=before>.5f?15.f:-15.f;
            b->onDragMove(move);b->onDragEnd({});
            CHECK(b->value(i,ring)!=before);
        }
    }
    scene.step();rig.step();
    CHECK(m.tails[0].now.p.mode==Modal);
    CHECK(m.tails[0].now.c==b->value(6,false)&&m.tails[0].now.d==b->value(7,false));
    const auto selected=*b->item();
    const auto controls=b->state.main;
    click({990,682});
    scene.step();rig.step();
    CHECK(m.readStep(-1)==selected&&BrowserState::from(&m).main==controls);
    CHECK(!m.preview.read().active);
    APP->history->undo();
    CHECK(BrowserState::from(&m)==saved);
    APP->engine->removeModule(&m);
    std::puts("PASS Filter Rite browser live audio, knob and ring drags, cancel, apply and undo");
}

int main() {
    rack::random::init();
    Context context;
    contextSet(&context);
    context.engine = new engine::Engine;
    context.event = new widget::EventState;
    context.history = new history::State;
    context.engine->setSampleRate(48000);
    browserPreview();
    {
        Rig rig;
        auto& m=rig.d;
        ControlModule ctl;
        m.leftExpander.module=&ctl;
        ctl.rightExpander.module=&m;
        m.install(factoryLists().back());
        m.running=true;
        auto tick=[&](float step,float reset,float address=-1.f){
            ctl.inputs[0].channels=address>=0;
            ctl.inputs[0].setVoltage(address);
            ctl.inputs[1].channels=ctl.inputs[2].channels=1;
            ctl.inputs[1].setVoltage(step);ctl.inputs[2].setVoltage(reset);
            ctl.process({48000,1.f/48000,0});
            std::swap(m.leftExpander.consumerMessage,m.leftExpander.producerMessage);
            CHECK(std::isfinite(rig.step()));
        };
        tick(0,0);tick(5,0);CHECK(m.cursor==1 && m.tails[0].spill && m.tails[0].left>200000);
        tick(5,0);CHECK(m.cursor==1);
        tick(0,0);tick(5,5);CHECK(m.cursor==0);
        tick(0,0,10);CHECK(m.cursor==5);
        tick(0,0,4);CHECK(m.cursor==2);
        auto j=m.dataToJson();Rig other;other.d.dataFromJson(j);json_decref(j);
        CHECK(other.d.cursor==2);
        CHECK(other.d.running);
        CHECK(other.d.snapshot()==m.snapshot());
        m.leftExpander.module=nullptr;ctl.rightExpander.module=nullptr;
        std::puts("PASS Filter Rite CV inputs, STEP, RST, spillover and list persistence");
    }
    bankReuse();
    orbitFade();
    playlistFreeze();
    std::puts("PASS bank reuse, bidirectional Orbit fades, playlist Freeze bypass and five-second spillover");
    extendedControls();
    classic();
    gates();
    bypass();
    fractalResponse();
    coefficients();
    resetAndCounters();
    analyzer();
    snapshots();
    contextSet(nullptr);
}
