#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/overchoir/plugin.cpp"
#include <cassert>
#include <cstdio>

int main() {
    using M = overchoir::Overchoir;
    auto module = std::make_unique<M>();
    auto& m = *module;
    auto& pitch = m.inputs[M::Pitch];
    auto& source = m.inputs[M::Source];
    auto& hold = m.inputs[M::Hold];
    auto& bend = m.inputs[M::Bend];
    auto& a = m.channels[0].voice;
    auto& b = m.channels[1].voice;
    M::ProcessArgs args{};
    args.sampleRate = 48000;
    args.sampleTime = 1.f / args.sampleRate;
    auto step = [&](int n) {
        while (n--) {
            ++args.frame;
            m.process(args);
        }
    };
    for (auto& output : m.outputs)
        output.channels = 1;
    step(32);
    assert(m.outputs[0].getChannels() == 1);
    source.channels = 1;
    for (int i = 0; i < 24000; ++i) {
        source.setVoltage(4 * std::sin(6.283185307 * 130.81278 * i / 48000));
        step(1);
    }
    hold.channels = 1;
    hold.setVoltage(10);
    auto frozen = a.head;
    pitch.channels = 16;
    for (int i = 0; i < 16; ++i)
        pitch.setVoltage(i / 12.f, i);
    step(512);
    assert(m.shared && a.head == frozen && b.available == 0);
    for (auto& output : m.outputs) {
        assert(output.getChannels() == 16);
        for (int ch = 0; ch < 16; ++ch) {
            assert(std::isfinite(output.getVoltage(ch)));
            auto& v = m.channels[ch].voice;
            assert(std::abs(v.increment[0] / a.increment[0] - std::exp2(ch / 12.f)) < 1e-5);
            assert(v.target[4] > 1.f);
        }
    }
    // A poly gate can release one channel without overwriting the others.
    hold.channels = 16;
    hold.setVoltage(0, 1);
    source.setVoltage(0);
    step(12000);
    assert(!m.shared && a.head == frozen && b.head != frozen);
    assert(a.read(4, 0) > 1 && b.read(4, 0) < .01f);
    hold.setVoltage(0);
    hold.channels = 1;
    pitch.channels = 1;
    pitch.setVoltage(1);
    bend.channels = 2;
    m.params[M::Count + M::Bend].setValue(1);
    bend.setVoltage(-10, 0);
    bend.setVoltage(10, 1);
    step(32);
    assert(m.outputs[1].getChannels() == 2 && m.shared);
    assert(a.increment[0] == b.increment[0] && b.increment[8] > a.increment[8]);
    bend.channels = 0;
    source.channels = 2;
    for (int i = 0; i < 24000; ++i) {
        source.setVoltage(4 * std::sin(6.283185307 * 130.81278 * i / 48000), 0);
        source.setVoltage(4 * std::sin(6.283185307 * 1046.502 * i / 48000), 1);
        step(1);
    }
    assert(a.read(4, 0) > 10 * b.read(4, 0) && b.read(16, 0) > 10 * a.read(16, 0));
    hold.setVoltage(10);
    step(1);
    source.channels = 0;
    step(512);
    assert(m.outputs[0].getChannels() == 2 && !b.seeded);
    hold.setVoltage(0);
    step(32);
    assert(m.outputs[0].getChannels() == 1 && a.seeded);
    pitch.channels = 16;
    step(32);
    assert(b.available == 0 && b.seeded);
    std::puts("Overchoir polyphony passed");
}
