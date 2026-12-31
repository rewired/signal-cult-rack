#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/tension/plugin.cpp"
#include "../src/revenant/plugin.cpp"
#include <cassert>

template<class M>
void exercise(M& m, int left, int out, int param) {
    for (auto& o : m.outputs) o.channels = 1;
    for (auto& i : m.inputs) i.channels = 1;
    m.params[param].setValue(1);
    auto* saved = m.paramsToJson();
    m.params[param].setValue(0);
    m.paramsFromJson(saved);
    json_decref(saved);
    assert(m.params[param].getValue() == 1);
    for (float sr : {44100.f, 96000.f, 192000.f}) {
        m.onSampleRateChange({sr, 1.f / sr});
        for (int n = 0; n < 128; ++n) {
            for (auto& i : m.inputs) i.setVoltage(n == 0 ? NAN : n == 1 ? INFINITY : 0.f);
            m.process({sr, 1.f / sr, n});
            for (auto& o : m.outputs) assert(std::isfinite(o.getVoltage()));
        }
        m.inputs[left].setVoltage(3.f);
        m.processBypass({sr, 1.f / sr, 128});
        assert(m.outputs[out].getVoltage() == 3.f);
        m.onReset({});
        assert(m.params[param].getValue() == 0);
    }
}

int main() {
    rack::Context ctx;
    ctx.engine = new rack::engine::Engine;
    rack::contextSet(&ctx);
    {
        tension::Tension t;
        exercise(t, tension::Left, 0, t.Quality);
        assert(t.tank.rate == 192000);
        t.process({192000, 1.f / 192000, -1});
        t.inputs[tension::Ping].setVoltage(1);
        t.process({192000, 1.f / 192000, 0});
        assert(t.lit && t.ping.isHigh());
        t.inputs[tension::Ping].setVoltage(0);
        t.process({192000, 1.f / 192000, 1});
        assert(!t.ping.isHigh());
        revenant::Revenant r;
        exercise(r, revenant::Left, revenant::MainL, revenant::Playback);
        assert(r.engine.sr == 192000 && !r.engine.held);
        r.params[revenant::Playback].setValue(1.6f);
        assert(r.playback() == 2);
        r.process({192000, 1.f / 192000, -1});
        r.inputs[revenant::Take].setVoltage(5);
        r.process({192000, 1.f / 192000, 0});
        assert(r.engine.held);
        r.onReset({});
        assert(!r.engine.held);
    }
    rack::contextSet(nullptr);
}
