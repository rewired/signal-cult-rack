#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/ampcone/plugin.cpp"
#include <cstdio>
#include <cstdlib>

using namespace ampcone;
static void check(bool passed, int line) {
    if (!passed) {
        std::fprintf(stderr, "AMP/CONE check failed at %d\n", line);
        std::exit(1);
    }
}
#define REQUIRE(expr) check(bool(expr), __LINE__)

int main() {
    random::init();
    Context ctx;
    ctx.engine = new engine::Engine;
    contextSet(&ctx);
    plugin::Model first, second;
    ampModel = &first;
    coneModel = &second;
    {
        Voice<true> a;
        Voice<false> c;
        a.model = ampModel;
        c.model = coneModel;
        auto* e = ctx.engine;
        e->addModule(&a);
        e->addModule(&c);
        a.inputs[0].channels = 1;
        c.inputs[0].channels = 1;
        double ampPeak = 0, prePeak = 0;
        auto run = [&](float av, float cv, int frames) {
            ampPeak = prePeak = 0;
            double peak = 0;
            for (int k = 0; k < frames; k++) {
                float u = std::sin(6.283185307 * 82 * k / e->getSampleRate());
                a.inputs[0].setVoltage(u * av);
                c.inputs[0].setVoltage(u * cv);
                e->stepBlock(1);
                ampPeak = std::max(ampPeak, double(std::abs(a.outputs[1].getVoltage())));
                prePeak = std::max(prePeak, double(std::abs(a.outputs[0].getVoltage())));
                for (auto* m : {static_cast<engine::Module*>(&a), static_cast<engine::Module*>(&c)})
                    for (auto& output : m->outputs)
                        REQUIRE(std::abs(output.getVoltage()) <= 10);
                if (k > frames / 2)
                    peak = std::max(peak, double(std::abs(c.outputs[7].getVoltage())));
            }
            return peak;
        };
        for (float rate : {44100.f, 48000.f, 96000.f}) {
            e->setSampleRate(rate);
            REQUIRE(run(5, 3, 2000) > .05);
            REQUIRE(a.rms > 1 && !a.linked && !c.linked);
            REQUIRE(ampPeak > .1 && prePeak > .1);
            a.rightExpander.moduleId = c.id;
            c.leftExpander.moduleId = a.id;
            REQUIRE(run(5, 0, int(rate / 2)) < .001);
            REQUIRE(!a.linked && !c.linked);
            c.inputs[0].channels = 0;
            REQUIRE(run(5, 0, 4000) > .1);
            REQUIRE(a.linked && c.linked && c.load > 0 && a.unit.supply < 24);
            a.params[6].setValue(0);
            REQUIRE(run(5, 0, int(rate / 2)) < .001);
            REQUIRE(prePeak > .1);
            a.params[6].setValue(1.25f);
            REQUIRE(run(5, 0, 4000) > .1);
            e->bypassModule(&a, true);
            run(5, 0, 30);
            REQUIRE(!a.linked && !c.linked);
            e->bypassModule(&a, false);
            run(5, 0, 30);
            REQUIRE(a.linked && c.linked);
            e->bypassModule(&c, true);
            run(5, 0, 30);
            REQUIRE(!a.linked && !c.linked);
            e->bypassModule(&c, false);
            run(5, 0, 30);
            REQUIRE(a.linked && c.linked);
            c.inputs[0].channels = 1;
            REQUIRE(run(5, 0, int(rate / 2)) < .001);
            REQUIRE(!a.linked && !c.linked);
            a.rightExpander.moduleId = -1;
            c.leftExpander.moduleId = -1;
            c.inputs[0].channels = 0;
            REQUIRE(run(5, 0, 500) < .001);
            REQUIRE(ampPeak > .1);
            c.inputs[0].channels = 1;
            REQUIRE(run(0, 5, 3000) > .05);
            REQUIRE(!a.linked && !c.linked);
        }
        c.inputs[1].channels = 1;
        c.inputs[1].setVoltage(10);
        c.params[8].setValue(-1);
        REQUIRE(c.mod(0).liveNorm == 0 && c.params[0].getValue() == 0);
        for (int i = 0; i < 8; i++) {
            c.params[8 + i].setValue(i % 2 ? -1 : 1);
            c.inputs[1 + i].channels = 1;
            c.inputs[1 + i].setVoltage(10);
        }
        run(0, 10, 12000);
        REQUIRE(c.fs > 0);
        e->removeModule(&a);
        e->removeModule(&c);
    }
    contextSet(nullptr);
    std::puts("AMP/CONE solo, dock, overrides, bypass, sample rates and CV passed");
}
