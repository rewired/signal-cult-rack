#include <engine/Engine.hpp>
#undef PRIVATE
// Link against Rack 2. Run with the Rack runtime on the library search path.
#include "../src/nixie/plugin.cpp"
#include <cstdlib>
#define REQUIRE(expr)                                                                                        \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            std::fprintf(stderr, "Nixie test failed at %d: %s\n", __LINE__, #expr);                          \
            std::exit(1);                                                                                    \
        }                                                                                                    \
    } while (0)
#include <cstdio>

using namespace nixie;

static void check(float rate) {
    Nixie a, b;
    for (int id : {Mesh, Room}) {
        REQUIRE(!a.getParamQuantity(id)->randomizeEnabled);
        REQUIRE(!a.getParamQuantity(Nixie::depth(id))->randomizeEnabled);
    }
    auto data = json_object();
    auto initial = a.seed;
    a.dataFromJson(data);
    REQUIRE(a.seed == initial);
    json_object_set_new(data, "tubeSeed", json_integer(-1));
    a.dataFromJson(data);
    REQUIRE(a.seed == initial);
    json_decref(data);
    a.onSampleRateChange({rate, 1.f / rate});
    a.onReset({});
    REQUIRE(a.params[Nixie::Five].getValue() == 0.f);
    a.params[Nixie::Five].setValue(1);
    a.params[Digit].setValue(5);
    a.params[Nixie::base(Character)].setValue(0);
    auto* saved = a.paramsToJson();
    b.paramsFromJson(saved);
    json_decref(saved);
    REQUIRE(b.params[Nixie::Five].getValue() == 1 && b.params[Digit].getValue() == 5);
    b.params[Nixie::Five].setValue(0);
    int strikes = 0, quenches = 0;
    double sum = 0, energy = 0, voltage = 0;
    for (int n = 0; n < int(rate); ++n) {
        float x = n < rate / 4 ? 0.f : 5.f * std::sin(6.28318530718f * 220 * n / rate);
        for (auto* m : {&a, &b}) {
            m->inputs[Nixie::AudioIn].setVoltage(x);
            m->process({rate, 1.f / rate, n});
        }
        for (int i = 0; i < Nixie::Outputs; ++i) {
            float y = a.outputs[i].getVoltage();
            REQUIRE(y == b.outputs[i].getVoltage() && std::isfinite(y) && std::abs(y) <= 10.001f);
        }
        REQUIRE(a.cell.surfaces[5].center == .5f);
        if (n == int(rate / 5)) {
            REQUIRE(std::abs(a.meter.load() - 3.f) < .04f);
            REQUIRE(std::abs(a.outputs[Nixie::Main].getVoltage()) < .01f);
        }
        if (n < rate / 2)
            continue;
        float y = a.outputs[Nixie::Main].getVoltage();
        REQUIRE(std::abs(y - a.outputs[Nixie::Amps].getVoltage()) < 1.e-5f);
        sum += y;
        energy += y * y;
        voltage += std::abs(a.outputs[Nixie::Volts].getVoltage());
        strikes += a.outputs[Nixie::Strike].getVoltage() > 0;
        quenches += a.outputs[Nixie::Quench].getVoltage() > 0;
    }
    std::printf("%.0f Hz: rms %.4f, mean %.4f, pulse samples %d/%d\n", rate, std::sqrt(2 * energy / rate),
                2 * sum / rate, strikes, quenches);
    REQUIRE(energy > rate && voltage > rate / 4);
    REQUIRE(strikes > .10f * rate && strikes < .12f * rate && std::abs(strikes - quenches) < .002f * rate);
    a.params[Nixie::base(Mix)].setValue(0.f);
    a.inputs[Nixie::AudioIn].setVoltage(3.f);
    for (int i = 0; i < 256; ++i)
        a.process({rate, 1.f / rate, i});
    REQUIRE(std::abs(a.outputs[Nixie::Main].getVoltage() - 3) < .005f);
    a.inputs[Digit].setVoltage(10.f);
    a.params[Nixie::depth(Digit)].setValue(-1.f);
    for (int i = 0; i < 256; ++i)
        a.process({rate, 1.f / rate, i});
    REQUIRE(a.live[Digit] == 0.f && a.params[Digit].getValue() == 5.f);
}

static void checkRecovery(float rate) {
    Discharge cell;
    Discharge::Controls c{0, 199, 18, .1f, 500, 5};
    for (int n = 0; n < rate / 50; ++n)
        cell.step(0, 1.f / rate, c);
    REQUIRE(cell.paths[c.digit].burning && cell.gas > .8f);
    c.digit = 2;
    REQUIRE(cell.step(0, 1.f / rate, c).quench);
    c.bias = 80;
    for (int n = 0; n < rate / 50; ++n)
        cell.step(0, 1.f / rate, c);
    REQUIRE(!cell.paths[c.digit].burning && cell.gas < .001f);
    c = {0, 176, 86, 2, 50, 5};
    int count = 0;
    for (int n = 0; n < rate / 10; ++n)
        count += cell.step(0, 1.f / rate, c).strike;
    REQUIRE(count > 3);
    std::printf("Relaxation: %d strikes in 100 ms\n", count);
    for (int n = 0; n < 10000; ++n) {
        c = {32.f,
             n % 2 ? 79.f : 269.f,
             n % 3 ? 6.f : 86.f,
             n % 5 ? .05f : 50.f,
             n % 7 ? 50.f : 50000.f,
             (n / 17) % 10};
        auto b = cell.step(n % 11 ? 12.f : NAN, 1.f / rate, c);
        REQUIRE(b.mean >= 0.f && b.mean <= 91.f && cell.gas >= 0 && cell.gas <= 1);
        REQUIRE(cell.node >= 0.f && cell.node <= 320.01f);
    }
}

static void checkCharacter(float rate) {
    Nixie m;
    static_assert(Nixie::AudioIn == 11 && Nixie::cv(Character) == 12);
    m.params[Nixie::base(Character)].setValue(.5f);
    m.params[Nixie::depth(Character)].setValue(-.75f);
    m.inputs[Nixie::cv(Character)].setVoltage(5.f);
    REQUIRE(std::abs(m.mod(Character).liveNorm - .125f) < 1.e-6f);
    REQUIRE(m.params[Nixie::base(Character)].getValue() == .5f);
    m.params[Digit].setValue(0);
    m.params[Nixie::depth(Digit)].setValue(1);
    m.inputs[Digit].channels = 3;
    m.inputs[Digit].setVoltage(1.11f, 0);
    m.inputs[Digit].setVoltage(4.44f, 1);
    m.inputs[Digit].setVoltage(7.78f, 2);
    m.params[Nixie::depth(Character)].setValue(0);
    m.params[Nixie::base(Character)].setValue(0);
    for (int i = 0; i < rate / 8; ++i)
        m.process({rate, 1.f / rate, i});
    REQUIRE(m.cell.active == ((1 << 1) | (1 << 4) | (1 << 7)));
    for (int i : {1, 4, 7})
        REQUIRE(m.brightness[i].load() > .25f && m.brightness[i].load() < .35f);
    m.inputs[Digit].setVoltage(1.11f, 1);
    m.process({rate, 1.f / rate, 0});
    REQUIRE(m.cell.active == ((1 << 1) | (1 << 7)));
    REQUIRE(!m.cell.paths[4].burning && m.cell.paths[1].burning && m.cell.paths[7].burning);
    for (float character : {0.f, .4f, 1.f}) {
        Nixie voices[5];
        for (int j = 0; j < 5; ++j) {
            auto& v = voices[j];
            v.cell.noise = 0x7d13ac91u;
            v.params[Nixie::base(Character)].setValue(character);
            if (j < 3) {
                v.params[Digit].setValue(0);
                v.params[Nixie::depth(Digit)].setValue(1);
                v.inputs[Digit].channels = j + 1;
                for (int k = 0; k <= j; ++k)
                    v.inputs[Digit].setVoltage((1 + 3 * k) * 10.f / 9, k);
            } else {
                v.params[Digit].setValue(5);
                v.params[Nixie::Five].setValue(j - 3);
            }
        }
        double energy[5]{}, delta[5]{};
        int samples = int(rate / 10);
        for (int n = 0; n < 2 * samples; ++n) {
            float y[5];
            for (int j = 0; j < 5; ++j) {
                auto& v = voices[j];
                v.inputs[Nixie::AudioIn].setVoltage(5.f * std::sin(6.28318530718f * 220 * n / rate));
                v.process({rate, 1.f / rate, n});
                y[j] = v.outputs[Nixie::Main].getVoltage();
                REQUIRE(std::isfinite(y[j]) && std::abs(y[j]) <= 10.01f);
                if (n >= samples) {
                    energy[j] += y[j] * y[j];
                    float diff = y[j] - y[j == 4 ? 3 : 0];
                    delta[j] += diff * diff;
                }
            }
        }
        REQUIRE(delta[1] > .01 * samples && delta[2] > .01 * samples);
        REQUIRE(character == 0 ? delta[4] == 0 : delta[4] > .00001 * samples);
        std::printf("Character %.1f rms 1/14/147 %.3f %.3f %.3f, diff vs 1 %.3f %.3f, five diff %.4f V\n",
                    character, std::sqrt(energy[0] / samples), std::sqrt(energy[1] / samples),
                    std::sqrt(energy[2] / samples), std::sqrt(delta[1] / samples),
                    std::sqrt(delta[2] / samples), std::sqrt(delta[4] / samples));
    }
}

static void checkExpander() {
    using namespace nixie;
    mainModel = rack::createModel<Nixie, Panel>("Nixie");
    gateModel = rack::createModel<Overdrive, OverdrivePanel>("NixieOverdrive");
    {
        Overdrive ext;
        Nixie host;
        host.model = mainModel;
        ext.model = gateModel;
        ext.id = 38;
        host.id = 39;
        ext.rightExpander.module = &host;
        host.leftExpander.module = &ext;
        auto& sink = host.leftExpander;
        int64_t frame = 0;
        auto tick = [&](int samples = 2) {
            for (int i = 0; i < samples; ++i) {
                rack::engine::Module::ProcessArgs args{48000, 1.f / 48000, frame++};
                ext.process(args);
                host.process(args);
                if (sink.messageFlipRequested) {
                    std::swap(sink.producerMessage, sink.consumerMessage);
                    sink.messageFlipRequested = false;
                }
                REQUIRE(std::isfinite(host.outputs[Nixie::Main].getVoltage()));
                REQUIRE(host.cell.gas >= 0 && host.cell.gas <= 1);
            }
        };
        tick();
        REQUIRE(ext.linked && host.linked && host.cell.active == (1u << 8));
        ext.inputs[0].channels = 1;
        for (float v : {NAN, INFINITY, -INFINITY}) {
            ext.inputs[0].setVoltage(v);
            host.inputs[Current].channels = 1;
            host.inputs[Current].setVoltage(v);
            tick(8);
            REQUIRE(host.cell.active == 0);
        }
        host.inputs[Current].setVoltage(0);
        host.inputs[Current].channels = 0;
        ext.inputs[0].setVoltage(0);
        tick();
        REQUIRE(host.cell.active == 0);
        for (int i = 0; i < 11; ++i) {
            auto& in = ext.inputs[i];
            in.channels = 1;
            in.setVoltage(1.f);
            tick(1);
            REQUIRE(host.cell.active == 0);
            tick(512);
            REQUIRE(host.cell.active == (1u << i));
            REQUIRE(host.brightness[i].load() > .02f);
            in.setVoltage(.4f);
            tick();
            REQUIRE(host.cell.active == (1u << i));
            in.setVoltage(.1f);
            tick();
            REQUIRE(host.cell.active == 0);
        }
        for (auto& in : ext.inputs)
            in.setVoltage(10);
        tick(5000);
        REQUIRE(host.cell.active == 0x7ff);
        for (int i = 0; i < 11; ++i) {
            ext.inputs[i].setVoltage(0);
            ext.inputs[i].channels = 0;
        }
        tick();
        REQUIRE(host.cell.active == (1u << 8));
        ext.inputs[10].channels = 1;
        ext.inputs[10].setVoltage(10);
        tick();
        REQUIRE(host.cell.active == ((1u << 8) | 1024u));
        ext.onBypass({});
        REQUIRE(!ext.linked);
        host.onBypass({});
        REQUIRE(!host.linked);
        frame += 200;
        tick(1);
        REQUIRE(host.cell.active == 0);
        REQUIRE(host.outputs[Nixie::Strike].getVoltage() == 0);
        host.leftExpander.module = nullptr;
        ext.rightExpander.module = nullptr;
        tick();
        REQUIRE(!ext.linked && !host.linked && host.cell.active == (1u << 8));
    }
    delete mainModel;
    delete gateModel;
    mainModel = gateModel = nullptr;
    std::puts("Expander: 11 gates, thresholds, clocked packet exchange and disconnect OK");
}

static void checkSurfaces(float rate) {
    Discharge cell;
    Discharge::Controls c{0, 177, 18, .1f, 500, 3, 1};
    float dt = 1.f / rate;
    for (int i = 0; i < rate * .02f; i++)
        cell.step(0, dt, c);
    auto& local = cell.surfaces[3];
    REQUIRE(local.coverage > .2f && local.coverage < .95f);
    REQUIRE(local.ions > .5f && cell.surfaces[1].ions == 0);
    float stored = local.ions;
    c.gateMask = 0;
    cell.step(0, dt, c);
    REQUIRE(!cell.paths[3].burning && local.ions > 0 && local.ions < stored);
    for (int i = 0; i < rate * .02f; i++)
        cell.step(0, dt, c);
    REQUIRE(local.ions < .001f && local.coverage < .001f);
    c.gateMask = 146;
    c.drive = 14.4f;
    c.bias = 199;
    double charge[10]{};
    float shortest = 3, longest = 0;
    for (int i = 0; i < rate; i++) {
        auto b = cell.step(5 * std::sin(6.28318530718f * 261.626f * i / rate), dt, c);
        REQUIRE(std::abs(b.light[1] + b.light[4] + b.light[7] - b.mean) < .0001f);
        for (int d : {1, 4, 7}) {
            auto& surface = cell.surfaces[d];
            REQUIRE(surface.coverage >= 0 && surface.coverage <= 1);
            REQUIRE(surface.ions >= 0 && surface.ions <= 1);
            charge[d] += b.light[d] * dt;
            shortest = std::min(shortest, cell.paths[d].delay);
            longest = std::max(longest, cell.paths[d].delay);
        }
    }
    REQUIRE(shortest < .5f && longest > 2);
    std::printf("1/4/7 average mA: %.4f %.4f %.4f\n", charge[1], charge[4], charge[7]);
    REQUIRE(charge[1] > 0 && charge[4] > 0 && charge[7] > 0);
}

// Exercise Rack's own port bookkeeping, bypass hooks and message flips.
struct CableSource : engine::Module {
    float voltage = 5;
    CableSource() { config(0, 0, 1, 0); }
    void process(const ProcessArgs&) override { outputs[0].setVoltage(voltage); }
};
static void checkRackCables(engine::Engine* e) {
    e->setSampleRate(48000);
    mainModel = createModel<Nixie, Panel>("Nixie");
    gateModel = createModel<Overdrive, OverdrivePanel>("NixieOverdrive");
    {
        Nixie m;
        Overdrive g;
        CableSource s;
        m.model = mainModel;
        g.model = gateModel;
        m.id = 10;
        g.id = 11;
        s.id = 12;
        e->addModule(&m);
        e->addModule(&g);
        e->addModule(&s);
        m.leftExpander.moduleId = g.id;
        g.rightExpander.moduleId = m.id;
        engine::Cable a;
        a.outputModule = &s;
        a.outputId = 0;
        a.inputModule = &m;
        a.inputId = Nixie::AudioIn;
        engine::Cable b = a;
        b.inputId = Current;
        engine::Cable c = a;
        c.inputModule = &g;
        c.inputId = 1;
        engine::Cable d = c;
        d.inputId = 4;
        a.id = 1;
        b.id = 2;
        c.id = 3;
        d.id = 4;
        m.params[Nixie::depth(Current)].setValue(-1);
        m.params[Nixie::base(Mix)].setValue(0);
        for (auto* cable : {&a, &b, &c, &d})
            e->addCable(cable);
        e->stepBlock(4096);
        REQUIRE(m.cell.active == 18 && m.mod(Current).liveNorm < .4f);
        REQUIRE(std::abs(m.outputs[0].getVoltage() - 5) < .01f);
        e->bypassModule(&m, true);
        e->removeCable(&a);
        e->removeCable(&b);
        e->stepBlock(48000);
        e->bypassModule(&m, false);
        for (int i = 0; i < 32; ++i) {
            e->stepBlock(1);
            REQUIRE(std::abs(m.outputs[0].getVoltage()) < .001f);
        }
        REQUIRE(m.mod(Current).liveNorm == defaults[Current]);
        e->removeCable(&c);
        e->stepBlock(2);
        REQUIRE(m.cell.active == 16);
        s.voltage = 0;
        m.params[Nixie::base(Mix)].setValue(1);
        e->stepBlock(8192);
        e->bypassModule(&m, true);
        e->stepBlock(128);
        e->bypassModule(&m, false);
        auto quiet = [&]() {
            for (int i = 0; i < 256; ++i) {
                e->stepBlock(1);
                REQUIRE(m.outputs[Nixie::Strike].getVoltage() == 0);
                REQUIRE(m.outputs[Nixie::Quench].getVoltage() == 0);
                REQUIRE(std::abs(m.outputs[0].getVoltage()) < .05f);
            }
        };
        quiet();
        REQUIRE(m.cell.active == 0);
        e->bypassModule(&g, true);
        quiet();
        REQUIRE(m.cell.active == 256);
        e->bypassModule(&g, false);
        quiet();
        e->removeCable(&d);
        quiet();
        REQUIRE(m.cell.active == 256);
        e->addCable(&d);
        quiet();
        s.voltage = 5;
        e->stepBlock(10);
        REQUIRE(m.outputs[Nixie::Strike].getVoltage() == 10);
        s.voltage = 0;
        e->stepBlock(8192);
        e->removeCable(&d);
        e->removeModule(&g);
        quiet();
        REQUIRE(!m.linked && !m.leftExpander.module && m.cell.active == 256);
        e->removeModule(&s);
        e->removeModule(&m);
    }
    delete mainModel;
    delete gateModel;
    mainModel = gateModel = nullptr;
}

template <int N> static void checkKernel() {
    FilterBank<N> bank;
    dsp::Decimator<N, 12> reference;
    for (int j = 0; j < 256; ++j) {
        float x[N];
        for (int i = 0; i < N; ++i)
            x[i] = std::sin(.217f * (j * N + i));
        bank.dry.push(x);
        float y = reference.process(x);
        if (j % 19 == 0 || j > 200)
            REQUIRE(std::abs(y - bank.read(bank.dry)) < 2.e-6f);
    }
}
static void checkModel() {
    checkKernel<2>();
    checkKernel<4>();
    checkKernel<8>();
    Nixie switching;
    switching.params[Nixie::base(Mix)].setValue(0);
    switching.inputs[Nixie::AudioIn].setVoltage(3);
    for (int n = 0; n < 512; ++n) {
        bool fixed = (n / 128) % 2;
        switching.params[Nixie::Quality].setValue(fixed);
        switching.process({192000, 1.f / 192000, n});
        REQUIRE(switching.lastFactor == (fixed ? 8 : 2));
        if (n > 24)
            REQUIRE(std::abs(switching.outputs[0].getVoltage() - 3) < .005f);
    }
    Nixie pulses;
    pulses.params[Nixie::PulseWidth].setValue(2);
    int edges = 0;
    for (int n = 0; n < 512; ++n) {
        pulses.process({48000, 1.f / 48000, n});
        if (pulses.outputs[Nixie::Strike].getVoltage() > 0)
            ++edges;
    }
    REQUIRE(edges == 1);
    pulses.onReset({});
    pulses.params[Nixie::PulseWidth].setValue(1);
    edges = 0;
    for (int n = 0; n < 512; ++n) {
        pulses.process({48000, 1.f / 48000, n});
        edges += pulses.outputs[Nixie::Strike].getVoltage() > 0;
    }
    REQUIRE(edges == 5);
    Nixie a, b;
    REQUIRE(a.seed != b.seed && a.seed && b.seed);
    auto* data = a.dataToJson();
    b.dataFromJson(data);
    json_decref(data);
    REQUIRE(a.seed == b.seed && a.cell.noise == b.cell.noise);
    a.params[Point].setValue(1);
    for (int n = 0; n < 8192; ++n) {
        a.process({48000, 1.f / 48000, n});
        b.process({48000, 1.f / 48000, n});
    }
    REQUIRE(a.brightness[10] > .95f && a.meter - b.meter > .65f);
    Discharge::Surface s;
    s.center = .14f;
    for (int i = 0; i < 100; ++i) {
        s.energy = .5f;
        s.area = .2f;
        s.spread(500, 5000, 1, .85f);
    }
    REQUIRE(s.visible[2] > .25f && s.visible[13] > .25f && s.visible[8] < .05f);
    for (int i = 0; i < 500; ++i)
        s.spread(500, 5000, 1, .85f);
    REQUIRE(!s.fading);
}

int main() {
    Context ctx;
    ctx.engine = new engine::Engine;
    contextSet(&ctx);
    measureCathodes("res/Nixie-cathodes.svg");
    REQUIRE(geometry[5].neighbors[4].strength != geometry[10].neighbors[4].strength);
    REQUIRE(geometry[1].neighbors[1].strength == 0 && geometry[1].neighbors[7].strength > 0);
    REQUIRE(geometry[10].wire[0].x == 192 - geometry[2].wire[0].x);
    REQUIRE(geometry[5].length > geometry[10].length);
    REQUIRE(geometry[10].length == geometry[2].length);
    REQUIRE(geometry[10].depth == geometry[5].depth);
    REQUIRE(geometry[10].vertical == -geometry[2].vertical);
    for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
        checkSurfaces(rate);
        check(rate);
        checkRecovery(rate);
        checkCharacter(rate);
    }
    checkExpander();
    checkModel();
    checkRackCables(ctx.engine);
    contextSet(nullptr);
    return 0;
}
