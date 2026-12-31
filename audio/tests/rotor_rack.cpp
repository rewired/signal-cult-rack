#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/rotor/plugin.cpp"
#include <cassert>
#include <limits>
using namespace rotor;
int main() {
    Context ctx;
    ctx.engine = new engine::Engine;
    contextSet(&ctx);
    {
        static_assert(MotorType == 30 && Angle == 38 && Scan == 40 && AngleCV == 21 && Key == 14);
        for (int i = -180000; i <= 180000; ++i) {
            double octaves = i * .0001;
            double expected = std::max(.01, 261.625565 * std::exp2(octaves));
            assert(std::abs(pitchHz(octaves) / expected - 1.) < 4e-9);
        }
        Rotor m;
        for (auto& o : m.outputs)
            o.channels = 1;
        int frame = 0;
        auto run = [&](int count) {
            for (int i = 0; i < count; i++) {
                m.process({48000, 1.f / 48000, frame++});
                for (auto& o : m.outputs)
                    for (int c = 0; c < o.getChannels(); c++)
                        assert(std::isfinite(o.getVoltage(c)) && std::abs(o.getVoltage(c)) <= 10);
            }
        };
        m.params[Angle].setValue(175);
        m.params[AngleDepth].setValue(.1f);
        auto arc = m.sensorMod(Angle, 0);
        assert(arc.spanLow > arc.spanHigh && std::abs(1 - arc.spanLow + arc.spanHigh - .2f) < 1e-5f);
        m.params[AngleDepth].setValue(-.5f);
        arc = m.sensorMod(Angle, 0);
        assert(arc.spanLow == 0 && arc.spanHigh == 1);
        m.inputs[Key].channels = 7;
        m.inputs[AngleCV].channels = 7;
        for (int i = 0; i < 7; i++)
            m.inputs[AngleCV].setVoltage(i - 3, i);
        m.inputs[AngleCV].setVoltage(std::numeric_limits<float>::quiet_NaN(), 6);
        m.inputs[Run].channels = 3;
        for (int i = 0; i < 3; i++)
            m.inputs[Run].setVoltage(10, i);
        run(12000);
        for (int c = 0; c < 7; c++) {
            assert((m.outputs[Rpm].getVoltage(c) > 0) == (c < 3));
            assert(std::abs(m.voices[c].motor.receiver + .5 - m.sensorMod(Angle, c).liveNorm) < 1e-6);
        }
        m.inputs[Run].channels = 1;
        run(12000);
        assert(m.outputs[Rpm].getVoltage(6) > 0);
        m.inputs[Key].channels = 1;
        m.params[Load].setValue(87.2f);
        m.params[Inertia].setValue(.35f);
        m.params[Drag].setValue(0);
        for (int k = 1; k < 6; k++) {
            m.params[MotorType].setValue(0);
            run(12000);
            m.params[MotorType].setValue(k);
            run(5000);
            assert(m.previousType == 0 && m.switched.model == k && m.switched.rpm > 0);
        }
        m.params[Torque].setValue(.5f);
        run(24000);
        assert(m.state == 4 && m.live.drive < m.live.resistance);
        m.params[Torque].setValue(0);
        run(128);
        assert(m.state == 9);
        m.inputs[Run].setVoltage(0);
        run(128);
        assert(m.state == 8);
        static_assert(Turns == 41 && Cycles == 42);
        assert(m.turns() == 128 && m.cycles() == 1);
        m.params[Turns].setValue(2);
        m.params[Cycles].setValue(3);
        run(1);
        assert(m.gearRatio == 1.5 && m.ratioLabel() == "3:2");
        Gearbox box;
        box.id = 5;
        box.leftExpander.module = &m;
        m.rightExpander.module = &box;
        box.params[0].setValue(16);
        box.params[1].setValue(2);
        auto send = [&] {
            box.process({48000, 1.f / 48000, frame - 1});
            assert(m.rightExpander.messageFlipRequested);
            m.rightExpander.messageFlipRequested = false;
            std::swap(m.rightExpander.producerMessage, m.rightExpander.consumerMessage);
            run(1);
        };
        send();
        assert(m.gearRatio == .125 && m.ratioLabel() == "2:16");
        for (int i = 0; i < 2; ++i) {
            box.inputs[i].channels = 1;
            box.inputs[i].setVoltage(10);
            box.params[i + 2].setValue(i ? 1 : -1);
        }
        send();
        assert(m.gearRatio == 16);
        for (auto& input : box.inputs)
            input.setVoltage(-10);
        send();
        assert(m.gearRatio == 1. / 128);
        for (auto& input : box.inputs)
            input.setVoltage(std::numeric_limits<float>::quiet_NaN());
        send();
        assert(m.gearRatio == .125);
        run(1); // stale message
        assert(m.gearRatio == 1.5);
        send();
        box.outputs[0].channels = 1;
        box.outputs[1].channels = 1;
        box.outputs[2].channels = 1;
        m.inputs[Key].channels = 2;
        m.inputs[BarsCV].channels = 2;
        m.inputs[BarsCV].setVoltage(10, 1);
        m.params[BarsDepth].setValue(1);
        m.params[Monitor].setValue(1);
        m.params[Bars].setValue(2);
        m.params[Angle].setValue(-90);
        m.params[AngleDepth].setValue(0);
        m.params[Gap].setValue(5);
        m.params[GapDepth].setValue(0);
        m.params[Width].setValue(33);
        m.params[WidthDepth].setValue(0);
        send();
        assert(box.leftExpander.messageFlipRequested);
        auto& v = m.voices[1].motor;
        float expected[] = {float(v.gear * 10), float(5 + v.out[Rpm] * .5), float(v.out[Energy]), 10.f,
                            3.3f, 2.5f, 10.f, m.poles() * (10.f / 64)};
        std::swap(box.leftExpander.producerMessage, box.leftExpander.consumerMessage);
        box.process({48000, 1.f / 48000, frame});
        assert(box.outputs[0].channels == 8);
        for (int i = 0; i < 8; ++i)
            assert(std::abs(box.outputs[0].getVoltage(i) - expected[i]) < 1e-4);
        assert(box.outputs[1].channels == 2);
        assert(box.outputs[2].channels == 2);
        box.outputs[0].channels = 0;
        m.params[MotorType].setValue(0);
        m.params[Load].setValue(0);
        m.params[Torque].setValue(80);
        m.inputs[Run].setVoltage(10);
        m.inputs[Reverse].channels = 1;
        m.inputs[Reverse].setVoltage(0);
        m.inputs[Key].channels = 16;
        run(1); // Initialize new voices before staggering the shafts.
        for (int c = 0; c < 16; ++c)
            m.voices[c].motor.gear = c / 16.;
        for (int step = 0; step < 24000; ++step) {
            if (step == 512)
                box.params[1].setValue(16);
            if (step == 1024) {
                assert(m.voices[0].motor.rps > 0);
                m.inputs[Reverse].setVoltage(10);
            }
            if (step == 16000) {
                assert(m.voices[0].motor.rps < 0);
                m.inputs[Run].setVoltage(0);
                m.params[Brake].setValue(100);
            }
            if (step == 23000)
                box.outputs[1].channels = 0; // COS alone must still request the shaft phase.
            send();
            std::swap(box.leftExpander.producerMessage, box.leftExpander.consumerMessage);
            box.process({48000, 1.f / 48000, frame});
            assert(box.outputs[2].channels == 16);
            assert(box.outputs[1].channels == (step < 23000 ? 16 : 0));
            for (int c = 0; c < 16; ++c) {
                float y = box.outputs[2].getVoltage(c);
                assert(std::abs(y) <= 5.f);
                assert(std::abs(y - 5 * std::cos(tau * m.voices[c].motor.gear)) < 3e-6);
                if (step >= 23000)
                    continue;
                float x = box.outputs[1].getVoltage(c);
                assert(std::abs(x * x + y * y - 25.f) < 3e-5f);
                assert(std::abs(x) <= 5.f);
                assert(std::abs(x - 5 * std::sin(tau * m.voices[c].motor.gear)) < 3e-6);
            }
        }
        assert(m.voices[0].motor.rps == 0.);
        box.outputs[1].channels = 1;
        box.process({48000, 1.f / 48000, frame + 1});
        assert(box.outputs[2].channels == 1 && box.outputs[2].getVoltage() == 0);
        assert(box.outputs[1].channels == 1 && box.outputs[1].getVoltage() == 0);
        box.outputs[0].channels = 8;
        box.linked = true;
        for (auto& o : box.outputs) o.setVoltage(5.f);
        box.processBypass({48000, 1.f / 48000, frame});
        assert(!box.linked);
        for (auto& o : box.outputs) assert(o.getVoltage() == 0);
        box.leftExpander.module = nullptr;
        box.process({48000, 1.f / 48000, frame + 1});
        assert(box.outputs[1].getVoltage() == 0);
        assert(box.outputs[2].getVoltage() == 0);
        for (int i = 0; i < 8; ++i)
            assert(box.outputs[0].getVoltage(i) == 0);
        m.rightExpander.module = nullptr;
        run(1);
        assert(m.gearRatio == 1.5 && m.ratioLabel() == "3:2");
        m.params[Scan].setValue(1);
        auto saved = m.paramsToJson();
        Rotor restored;
        restored.paramsFromJson(saved);
        json_decref(saved);
        for (int k = 0; k < Params; ++k)
            assert(m.params[k].getValue() == restored.params[k].getValue());
        m.onReset({});
        assert(!m.linked && m.live.voice == 1 && m.speed == 0 && m.skip == 0);
        m.inputs[Key].channels = m.inputs[Torque].channels = 4;
        m.params[Torque].setValue(NAN);
        m.params[Count + Torque].setValue(INFINITY);
        m.params[Angle].setValue(-INFINITY);
        m.params[AngleDepth].setValue(NAN);
        assert(m.base(Torque) == 0 && m.sensorNorm(Angle) == 0);
        run(64);
        m.process({96000, 1.f / 96000, frame++});
        for (int c = 0; c < 4; ++c) assert(std::isfinite(m.voices[c].motor.shaft));
    }
    contextSet(nullptr);
    std::puts("rotor Rack PASS");
}
