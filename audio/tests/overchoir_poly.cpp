#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/overchoir/plugin.cpp"
#include <cassert>
#include <cstdio>

int main() {
    using M = overchoir::Overchoir;
    auto module = std::make_unique<M>();
    auto& m = *module;
    static_assert(M::CvDisplay == 26);
    auto* display = m.getParamQuantity(M::CvDisplay);
    assert(display && m.params[M::CvDisplay].getValue() == 0 && !display->randomizeEnabled);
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
    m.params[M::depthId(M::Bend)].setValue(1);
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
    static_assert(M::Pitch == 5 && M::Source == 6 && M::Hold == 7);
    static_assert(M::baseId(M::Beat) == 4 && M::depthId(M::Tune) == 5 && M::depthId(M::Beat) == 9);
    pitch.setChannels(1);
    pitch.setVoltage(0);
    for (int id : {M::Body, M::Material, M::Weave, M::Decay, M::Damp, M::Memory, M::Morph, M::Flow}) {
        auto& in = m.inputs[M::cvId(id)];
        in.channels = 16;
        m.params[M::baseId(id)].setValue(.5f);
        m.params[M::depthId(id)].setValue(id == M::Material ? -1.f : 1.f);
        for (int ch = 0; ch < 16; ch++)
            in.setVoltage(ch - 8, ch);
        step(32);
        assert(m.outputs[0].getChannels() == 16);
        for (int ch = 0; ch < 16; ch++) {
            auto expected = std::clamp(.5f + (ch - 8) * (id == M::Material ? -.1f : .1f), 0.f, 1.f);
            assert(std::abs(m.channels[ch].controls[id] - expected) < 1e-5f);
            assert(std::isfinite(m.outputs[1].getVoltage(ch)));
        }
        in.channels = 0;
        m.params[M::baseId(id)].setValue(0);
        step(32);
        assert(m.outputs[0].getChannels() == 1);
    }
    pitch.setChannels(4);
    for (int i = 0; i < 4; i++)
        pitch.setVoltage(0, i);
    m.params[M::baseId(M::Weave)].setValue(1);
    step(32);
    assert(a.target[1] > 2 * b.target[1]);
    float power = 0;
    for (int i = 0; i < 4; i++) {
        auto& e = m.channels[i].voice;
        assert(e.target[0] == e.dry[0]);
        power += e.target[1] * e.target[1];
    }
    assert(std::abs(power - 4 * a.dry[1] * a.dry[1]) < .0001f);
    m.params[M::Scan].setValue(.25f);
    step(32);
    assert(b.target[1] > 2 * a.target[1]);
    m.params[M::baseId(M::Weave)].setValue(0);
    step(32);
    assert(a.target == a.dry && b.target == b.dry);
    auto neutral = a.target;
    m.params[M::baseId(M::Body)].setValue(1);
    step(32);
    auto body = a.target;
    m.params[M::Scan].setValue(.65f);
    step(32);
    assert(a.target != body && body != neutral);
    auto root = a.increment[0];
    for (int i = 0; i <= 100; i++) {
        m.params[M::baseId(M::Material)].setValue(i * .01f);
        step(16);
        assert(a.increment[0] == root);
        for (int k = 1; k < 24; k++)
            assert(a.increment[k] >= a.increment[k - 1] && a.increment[k] <= .48f);
    }
    m.params[M::baseId(M::Material)].setValue(0);
    m.params[M::baseId(M::Body)].setValue(0);
    step(32);
    assert(a.target == neutral);

    static_assert(M::baseId(M::Body) == 10 && M::depthId(M::Weave) == 15);
    pitch.setChannels(1);
    auto& capA = m.inputs[M::CapA];
    auto& capB = m.inputs[M::CapB];
    auto& hit = m.inputs[M::Excite];
    auto set = [&](int i, float x) { m.params[M::baseId(i)].setValue(x); };
    set(M::Flow, .5f);
    set(M::Memory, 1);
    step(32);
    assert(a.target == neutral);
    capA.channels = 1;
    capA.setVoltage(10);
    step(1);
    capA.setVoltage(0);
    step(32);
    assert(a.memoryAB.valid[0] && a.memoryAB.serial[0] == 1);
    auto first = a.memoryAB.slot[0];
    set(M::Body, 1);
    set(M::Morph, 1);
    step(32);
    assert(a.target == neutral);
    pitch.setChannels(16);
    capB.channels = 16;
    capB.setVoltage(10, 1);
    step(32);
    assert(!a.memoryAB.valid[1] && b.memoryAB.valid[1] && b.memoryAB.slot[0] == first);
    for (int ch = 0; ch < 16; ch++)
        capB.setVoltage(10, ch);
    step(64);
    for (auto& lane : m.channels) {
        auto& mem = lane.voice.memoryAB;
        assert(mem.serial[1] == 1 && mem.slot[0] == first && mem.slot[1] != first);
    }
    auto second = a.target;
    assert(second != neutral);
    set(M::Body, 0);
    step(32);
    assert(second == a.target);
    set(M::Flow, 1);
    set(M::Morph, 0);
    step(32);
    assert(a.memoryAB.position.front() == 0 && a.memoryAB.position.back() > .99f);
    set(M::Flow, .5f);
    step(32);
    assert(a.target == neutral);
    set(M::Flow, 0);
    set(M::Morph, 1);
    step(32);
    assert(a.memoryAB.position.front() < .01f && a.memoryAB.position.back() == 1);
    step(48000 * 7);
    assert(!a.memoryAB.moving && !a.memoryAB.changed && a.target == second);
    set(M::Memory, 0);
    step(32);
    assert(a.target == neutral);
    hit.channels = 16;
    set(M::Damp, 1);
    step(512);
    assert(a.excite.patched && std::abs(m.outputs[0].getVoltage()) < 1.e-5f);
    hit.setVoltage(10, 0);
    hit.setVoltage(5, 1);
    step(1);
    assert(a.excite.envelope[0] > .99f && b.excite.envelope[0] == a.excite.envelope[0] * .5f);
    assert(m.channels[2].voice.excite.envelope[0] == 0);
    step(2879);
    assert(a.excite.serial == 1 && std::abs(a.excite.envelope[0] - .001f) < .00001f);
    assert(a.excite.envelope.back() < .000001f);
    hit.setVoltage(0);
    step(1);
    hit.setVoltage(10);
    step(1);
    assert(a.excite.serial == 2 && a.excite.envelope[0] > .99f);
    hit.channels = 0;
    step(32);
    assert(!a.excite.patched);
    // Display selection must never collapse the polyphonic signal.
    for (float mode : {1.f, 0.f}) {
        m.params[M::CvDisplay].setValue(mode);
        step(32);
        assert(m.outputs[0].getChannels() == 16 && m.outputs[1].getChannels() == 16);
    }
    std::puts("Overchoir polyphony, modulation, excitation and spectral memory passed");
}
