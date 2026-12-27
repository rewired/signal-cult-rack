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
        auto probe = std::make_unique<M>();
        probe->inputs[M::VideoIn].channels = 1;
        rift::LumaField f;
        f.revision = probe->revision.load();
        for (int y = 0; y < f.side; ++y)
            for (int x = 0; x < f.side; ++x)
                f.pixels[y * f.side + x] = (x + 2 * y) / (3.f * (f.side - 1));
        assert(std::abs(f.sample({0, 0, 0})) < 1e-6f);
        assert(f.sample({0, 1, 0}) > f.sample({1, 0, 0}));
        probe->fields.publish(f);
        probe->core.voice[0].pos = {-1, 0, 0};
        probe->core.voice[1].pos = {0, 1, 0};
        rift::Settings fieldSettings;
        probe->applyField(fieldSettings);
        assert(fieldSettings.in[0] < 0 && fieldSettings.in[1] > 0);
        probe->params[M::LightA].setValue(0);
        fieldSettings = {};
        probe->applyField(fieldSettings);
        assert(fieldSettings.in[0] == 0 && fieldSettings.in[1] > 0);
        probe->invalidateField();
        fieldSettings = {};
        probe->applyField(fieldSettings);
        assert(fieldSettings.in[0] == 0 && fieldSettings.in[1] == 0);
        probe->inputs[M::Run].channels = 1;
        probe->process(args);
        assert(probe->core.voice[0].pos.x == -1);
        probe->inputs[M::Run].setVoltage(10);
        probe->process(args);
        assert(probe->core.voice[0].pos.x != -1 && !probe->tracing);
        for (auto& out : m.outputs)
            out.channels = 1;
        for (auto& in : m.inputs)
            in.channels = 1;
        m.inputs[M::Run].channels = m.inputs[M::VideoIn].channels = 0;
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
        static_assert(M::EventOut == 8 && M::Image == 9 && M::MaskB == 11 && M::Interaction == 44 &&
                      M::Reset == 28);
        m.inputs[M::Reset].setVoltage(0);
        for (int i = 0; i < 20000; ++i)
            m.process(args);
        std::vector<sc::ui::TracePath> paths;
        auto sample = [&]() { m.trajectory.project(paths, m.settingsForFrame(), 2); };
        sample();
        assert(paths.size() == 2 && paths[0].points.size() > 1000);
        auto before = paths[0].points.back();
        auto audio = m.outputs[M::L].getVoltage();
        m.params[M::Freeze].setValue(1.f);
        for (int i = 0; i < 5000; ++i)
            m.process(args);
        sample();
        assert(paths[0].points.back().x == before.x && paths[0].points.back().y == before.y);
        assert(audio != m.outputs[M::L].getVoltage() && m.outputs[M::X].getVoltage() != 0);
        for (int view = 0; view < 3; ++view)
            for (int plane = 0; plane < 3; ++plane) {
                m.params[M::ViewMode].setValue(view);
                m.params[M::Projection].setValue(plane);
                sample();
                assert(paths[0].right == (view ? 1 : 0));
                for (auto& line : paths)
                    for (auto pt : line.points)
                        assert(std::isfinite(pt.x) && std::isfinite(pt.y) && pt.brightness >= 0 &&
                               pt.brightness <= 1);
            }
        auto yBeforeTilt = paths[1].points.back().y;
        m.params[M::Visual + rift::Tilt].setValue(.15f);
        sample();
        assert(paths[1].points.back().y != yBeforeTilt);
        m.params[M::VisualInfluence + rift::Zoom].setValue(-.5f);
        m.inputs[M::VisualCv + rift::Zoom].setVoltage(5.f);
        assert(m.settingsForFrame().control[rift::Zoom] == .25f);
        m.inputs[M::Reset].setVoltage(10);
        m.process(args);
        sample();
        assert(paths[0].points.empty() && paths[1].points.empty());
        m.params[M::Freeze].setValue(0);
        m.process(args);
        sample();
        assert(paths[0].points.size() == 1 && m.outputs[M::L].getVoltage() == first);
        for (int i = M::Image; i <= M::MaskB; ++i)
            m.outputs[i].channels = 0;
        for (int i = 0; i < 20000; ++i)
            m.process(args);
        sample();
        assert(!m.tracing && paths[0].points.size() == 1);
        m.previewRequest.store(true);
        for (int i = 0; i < 400; ++i)
            m.process(args);
        sample();
        assert(m.tracing && paths[0].points.size() == 400);
        for (int i = 0; i < 5000; ++i)
            m.process(args);
        assert(!m.tracing);
        m.outputs[M::MaskB].channels = 1;
        m.process(args);
        sample();
        assert(m.tracing && paths[0].points.size() == 1);
        m.inputs[rift::Rate].setVoltage(5);
        m.params[M::Influence].setValue(-1);
        assert(std::abs(m.mod(rift::Rate).liveNorm - .12f) < 1e-5f);
        m.params[M::Influence].setValue(1);
        assert(m.mod(rift::Rate).liveNorm == 1);
        assert(m.params[rift::Rate].getValue() == rift::defaults[rift::Rate]);
    }
    {
        // Video demand, preview reads and freeze must never affect the sound or motion CV.
        using M = rift::Rift;
        auto audio = std::make_unique<M>();
        auto hybrid = std::make_unique<M>();
        M::ProcessArgs args{48000, 1.f / 48000, 0};
        std::vector<sc::ui::TracePath> lines;
        for (int i = 0; i < M::Image; ++i)
            audio->outputs[i].channels = hybrid->outputs[i].channels = 1;
        hybrid->outputs[M::MaskA].channels = 1;
        // A pending frame must stay unread when only the outputs are patched.
        rift::LumaField pending;
        pending.revision = hybrid->revision.load();
        pending.pixels.fill(1);
        hybrid->fields.publish(pending);
        for (int n = 0; n < 48000; ++n) {
            args.frame = n;
            if (n == 11000 || n == 19000)
                hybrid->params[M::Freeze].setValue(n == 11000);
            audio->process(args);
            hybrid->process(args);
            if (n % 800 == 0)
                hybrid->trajectory.project(lines, hybrid->settingsForFrame(), 2.f);
            for (int port = 0; port < M::Image; ++port)
                for (int c = 0; c < audio->outputs[port].getChannels(); ++c)
                    assert(audio->outputs[port].getVoltage(c) == hybrid->outputs[port].getVoltage(c));
        }
        assert(!hybrid->field && hybrid->fields.consume());
        assert(!audio->tracing && hybrid->tracing && !lines[0].points.empty());
    }
    rack::contextSet(nullptr);
}
