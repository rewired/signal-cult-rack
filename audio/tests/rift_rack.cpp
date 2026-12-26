#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/rift/plugin.cpp"
#include <cassert>
int main() {
    rack::Context ctx;
    ctx.engine = new rack::engine::Engine;
    rack::contextSet(&ctx);
    {
        using M = rift::Rift;
        M m;
        M::ProcessArgs args{48000, 1.f / 48000, 0};
        for (auto& out : m.outputs)
            out.channels = 1;
        for (auto& in : m.inputs)
            in.channels = 1;
        m.process(args);
        for (int i = M::X; i <= M::Z; ++i) {
            assert(m.outputs[i].getChannels() == 2);
            assert(m.outputs[i].getVoltage(0) != m.outputs[i].getVoltage(1));
        }
        auto first = m.outputs[M::L].getVoltage();
        assert(first != 0);
        m.inputs[M::Hold].setVoltage(1);
        auto x = m.outputs[M::X].getVoltage();
        for (int i = 0; i < 200; ++i)
            m.process(args);
        assert(x == m.outputs[M::X].getVoltage() && m.outputs[M::L].getVoltage() == 0);
        m.inputs[M::Hold].setVoltage(0);
        m.inputs[M::Reset].setVoltage(10);
        m.process(args);
        m.process(args);
        assert(first == m.outputs[M::L].getVoltage());
        m.inputs[rift::Rate].setVoltage(5);
        m.params[M::Influence].setValue(-1);
        assert(std::abs(m.mod(rift::Rate).liveNorm - .12f) < 1e-5f);
        m.params[M::Influence].setValue(1);
        assert(m.mod(rift::Rate).liveNorm == 1);
        assert(m.params[rift::Rate].getValue() == rift::defaults[rift::Rate]);
    }
    rack::contextSet(nullptr);
}
