// Link against the installed Rack runtime. Exercise the exact DSP methods
// in isolation, without depending on the GUI clock or network scheduling.
#include <engine/Engine.hpp>
#include <context.hpp>
#undef PRIVATE
#include "../src/plugin.cpp"
#include <cassert>
#include <cstdio>

static void testRouteMenuLifetime() {
    auto bank = bridge.source(std::string(32, '1'), std::string(32, '2'));
    assert(bank);
    bank->online = true;
    auto receiver = std::make_unique<Receive>();
    APP->engine->addModule(receiver.get());
    Menu root;
    selectSource(&root, receiver->id, 0);
    auto item = [](widget::Widget* child) {
        auto* menuItem = dynamic_cast<ui::MenuItem*>(child);
        assert(menuItem);
        return menuItem;
    };
    std::unique_ptr<Menu> artist(item(root.children.back())->createChildMenu());
    std::unique_ptr<Menu> channels(item(artist->children.front())->createChildMenu());
    auto* select = item(channels->children.back());
    auto* disconnect = item(root.children.front());
    select->onAction({});
    assert(receiver->selected(0).get() == &bank->channels[lanes - 1]);
    disconnect->onAction({});
    assert(!receiver->selected(0));
    APP->engine->removeModule(receiver.get());
    select->onAction({});
    assert(!receiver->selected(0));
    receiver.reset();
    disconnect->onAction({});
    select->onAction({});
    bank->online = false;
    puts("Rack route menu reroute, disconnect and removed receiver passed");
}

int main() {
    Context context;
    contextSet(&context);
    random::init();
    APP->engine = new rack::engine::Engine;
    APP->event = new widget::EventState;
    testRouteMenuLifetime();
    delete APP->event;
    APP->event = nullptr;
    {
        Send tx;
        Receive rx;
        tx.bank->online = true;
        rx.assign(tx.bank);
        Module::ProcessArgs args{48000, 1.f / 48000, 0};
        auto step = [&] {
            tx.process(args);
            rx.process(args);
            ++args.frame;
        };
        for (int i = 0; i < lanes; ++i) {
            tx.inputs[i].channels = maxVoices;
            rx.outputs[i].channels = 1;
            tx.bank->configure(i, "Modulation", CV);
            for (int v = 0; v < maxVoices; ++v)
                tx.inputs[i].setVoltage((i * 16 + v - 64) / 8.f, v);
        }
        step();
        for (int i = 0; i < lanes; ++i) {
            assert(rx.outputs[i].getChannels() == maxVoices);
            for (int v = 0; v < maxVoices; ++v)
                assert(rx.outputs[i].getVoltage(v) == tx.inputs[i].getVoltage(v));
        }
        tx.bank->configure(3, "Chord", Pitch);
        tx.inputs[3].setVoltage(21.f, 15);
        tx.inputs[3].setVoltage(-18.f, 14);
        tx.inputs[3].setVoltage(NAN, 13);
        step();
        assert(rx.outputs[3].getVoltage(15) == 10 && rx.outputs[3].getVoltage(14) == -10);
        assert(rx.outputs[3].getVoltage(13) == 0 && rx.outputs[3].getVoltage(5) == -1.375f);
        tx.bank->configure(1, "Hits", Trigger);
        tx.bank->configure(2, "Keys", Gate);
        tx.inputs[1].clearVoltages();
        tx.inputs[2].clearVoltages();
        step();
        for (int v = 0; v < maxVoices; ++v) {
            tx.inputs[1].setVoltage(10.f, v);
            tx.inputs[2].setVoltage((v % 2) * 10.f, v);
        }
        int samples[maxVoices]{};
        for (int t = 0; t < 120; ++t) {
            step();
            for (int v = 0; v < maxVoices; ++v) {
                samples[v] += rx.outputs[1].getVoltage(v) == 10;
                assert(rx.outputs[2].getVoltage(v) == (v % 2) * 10.f);
            }
        }
        for (int n : samples) assert(n >= 48 && n <= 49);
        rx.muted[1] = rx.muted[2] = true;
        tx.inputs[1].clearVoltages();
        step();
        tx.inputs[1].setVoltage(10.f, 15);
        step();
        assert(rx.outputs[2].getChannels() == 16 && !rx.outputs[2].getVoltage(15));
        rx.muted[1] = rx.muted[2] = false;
        step();
        assert(!rx.outputs[1].getVoltage(15) && rx.outputs[2].getVoltage(15) == 10);
        tx.bank->signal[1].events[15] += 1000;
        int pulses = 0;
        bool last = false;
        for (int t = 0; t < 960; ++t) {
            step();
            bool high = rx.outputs[1].getVoltage(15) > 0;
            pulses += high && !last;
            last = high;
            assert(!rx.outputs[1].getVoltage(0));
        }
        assert(pulses == 4);
        for (int n : {8, 2, 1, 0, 16}) {
            tx.inputs[0].channels = n;
            tx.inputs[2].channels = n;
            step();
            assert(rx.outputs[0].getChannels() == std::max(n, 1));
            for (int v = n; v < maxVoices; ++v)
                assert(!rx.outputs[0].getVoltage(v) && !rx.outputs[2].getVoltage(v));
        }
        rx.setRoute(0, tx.bank, 3);
        step();
        assert(rx.outputs[0].getVoltage(15) == 10);
        tx.bank->disconnect();
        rx.process(args);
        for (auto& out : rx.outputs) {
            assert(out.getChannels() == 1);
            for (int v = 0; v < maxVoices; ++v) assert(!out.getVoltage(v));
        }
    }
    delete APP->engine;
    APP->engine = nullptr;
    contextSet(nullptr);
    puts("Rack DSP passed: 128 CV, pitch, 16 triggers, gates, mute, backlog, resize, reroute, offline");
}
