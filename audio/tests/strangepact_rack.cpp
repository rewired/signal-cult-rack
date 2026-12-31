#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/strangepact/plugin.cpp"
#include <cassert>
int main() {
    {
        using R = strangepact::Relationship;
        for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
            R edges;
            auto place = [&](float x) {
                edges.advance({x, 0, 0}, {0, 0, 0}, 1.f / rate, R::Collide | R::Escape, .1f);
            };
            place(1);
            place(.1f);
            for (bool entering : {true, false}) {
                if (!entering)
                    place(1);
                int ticks = 0;
                while ((entering ? edges.enter : edges.leave) > 0 && ticks < 256) {
                    place(entering ? .1f : 1.f);
                    ++ticks;
                }
                assert(std::abs(ticks - rate * .001f) <= 1.01f);
            }
            assert(!edges.distance && !edges.sync && !edges.orbit);
            R orbit;
            orbit.advance({1, 0, 0}, {0, 0, 0}, 1.f / rate, R::Orbit, 0);
            float angle = 6.2831853f * 2 / rate;
            orbit.advance({std::cos(angle), std::sin(angle), 0}, {0, 0, 0}, 1.f / rate, R::Orbit, 0);
            assert(std::abs(orbit.orbit - 1) < .001f);
        }
        for (int mode = strangepact::Sync; mode <= strangepact::Mutate; ++mode) {
            strangepact::Settings s;
            s.mode = mode;
            auto core = std::make_unique<strangepact::Engine>();
            float tension = -1;
            s.p[strangepact::Couple] = 0;
            core->tick(s, 1.f / 48000, false, &tension);
            assert(tension == 0);
            s.p[strangepact::Couple] = 1;
            s.p[strangepact::AtoB] = s.p[strangepact::BtoA] = 1;
            for (int i = 0; i < 1000; ++i) {
                core->tick(s, 1.f / 48000, false, &tension);
                assert(tension >= 0 && tension <= 10);
            }
        }
        R r;
        constexpr float dt = 1.f / 48000;
        auto move = [&](float x, float y = 0.f) { r.advance({x, y, 0}, {0, 0, 0}, dt, 63, .15f); };
        move(.8f);
        assert(!r.enter && !r.leave && !r.orbit);
        move(.45f);
        assert(r.enter && !r.leave && r.inside);
        int ticks = 0;
        while (r.enter && ticks < 60) {
            move(.55f);
            ++ticks;
        }
        assert(ticks >= 47 && ticks <= 49 && r.inside);
        move(.75f);
        assert(!r.enter && r.leave && !r.inside);
        r.silence();
        move(.5f);
        assert(!r.enter && !r.leave);
        move(.5f, .001f);
        assert(r.orbit > 0 && r.orbit <= 5);
        move(.5f, 0);
        assert(r.orbit < 0 && r.orbit >= -5);
        for (int i = 0; i < 12000; ++i) {
            float x = std::sin(i * .001f);
            r.advance({x, 0, 0}, {x, 0, 0}, dt, 63, .15f);
        }
        assert(!r.distance && r.sync > 9.9f && r.orbit == 0);
        for (int i = 0; i < 12000; ++i) {
            float x = std::sin(i * .001f);
            r.advance({x, 0, 0}, {-x, 0, 0}, dt, 63, .15f);
        }
        assert(r.sync < .1f);
    }
    rack::Context ctx;
    ctx.engine = new rack::engine::Engine;
    rack::contextSet(&ctx);
    {
        using M = strangepact::StrangePact;
        M m;
        M::ProcessArgs args{48000, 1.f / 48000, 0};
        auto probe = std::make_unique<M>();
        probe->inputs[M::VideoIn].channels = 1;
        strangepact::LumaField f;
        f.revision = probe->revision.load();
        for (int y = 0; y < f.side; ++y)
            for (int x = 0; x < f.side; ++x)
                f.pixels[y * f.side + x] = (x + 2 * y) / (3.f * (f.side - 1));
        assert(std::abs(f.sample({0, 0, 0})) < 1e-6f);
        assert(f.sample({0, 1, 0}) > f.sample({1, 0, 0}));
        probe->fields.publish(f);
        probe->core.voice[0].pos = {-1, 0, 0};
        probe->core.voice[1].pos = {0, 1, 0};
        strangepact::Settings fieldSettings;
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
        m.params[M::Visual + strangepact::Tilt].setValue(.15f);
        sample();
        assert(paths[1].points.back().y != yBeforeTilt);
        m.params[M::VisualInfluence + strangepact::Zoom].setValue(-.5f);
        m.inputs[M::VisualCv + strangepact::Zoom].setVoltage(5.f);
        assert(m.settingsForFrame().control[strangepact::Zoom] == .25f);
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
        m.inputs[strangepact::Rate].setVoltage(5);
        m.params[M::Influence].setValue(-1);
        assert(std::abs(m.mod(strangepact::Rate).liveNorm - .12f) < 1e-5f);
        m.params[M::Influence].setValue(1);
        assert(m.mod(strangepact::Rate).liveNorm == 1);
        assert(m.params[strangepact::Rate].getValue() == strangepact::defaults[strangepact::Rate]);
    }
    {
        // Video demand, preview reads and freeze must never affect the sound or motion CV.
        using M = strangepact::StrangePact;
        auto audio = std::make_unique<M>();
        auto hybrid = std::make_unique<M>();
        M::ProcessArgs args{48000, 1.f / 48000, 0};
        std::vector<sc::ui::TracePath> lines;
        for (int i = 0; i < M::Image; ++i)
            audio->outputs[i].channels = hybrid->outputs[i].channels = 1;
        hybrid->outputs[M::MaskA].channels = 1;
        static_assert(M::Dist == 12 && M::Orbit == 17 && M::Map == 62);
        for (int i = M::Dist; i <= M::Orbit; ++i) {
            hybrid->outputs[i].channels = 1;
            hybrid->onPortChange({true, rack::engine::Port::OUTPUT, i});
        }
        assert(hybrid->demand == 63 && !audio->demand);
        float peaks[6]{};
        // A pending frame must stay unread when only the outputs are patched.
        strangepact::LumaField pending;
        pending.revision = hybrid->revision.load();
        pending.pixels.fill(1);
        hybrid->fields.publish(pending);
        for (int n = 0; n < 48000; ++n) {
            args.frame = n;
            if (n == 11000 || n == 19000)
                hybrid->params[M::Freeze].setValue(n == 11000);
            audio->process(args);
            hybrid->process(args);
            for (int i = M::Dist; i <= M::Orbit; ++i) {
                float v = hybrid->outputs[i].getVoltage();
                assert(v >= (i == M::Orbit ? -5 : 0) && v <= (i == M::Orbit ? 5 : 10));
                peaks[i - M::Dist] = std::max(peaks[i - M::Dist], std::abs(v));
            }
            if (n % 800 == 0)
                hybrid->trajectory.project(lines, hybrid->settingsForFrame(), 2.f);
            for (int port = 0; port < M::Image; ++port)
                for (int c = 0; c < audio->outputs[port].getChannels(); ++c)
                    assert(audio->outputs[port].getVoltage(c) == hybrid->outputs[port].getVoltage(c));
        }
        for (float peak : peaks)
            assert(peak > 0);
        hybrid->inputs[M::Hold].setVoltage(10);
        hybrid->process(args);
        assert(!hybrid->outputs[M::Collide].getVoltage() && !hybrid->outputs[M::Escape].getVoltage());
        for (int i = M::Dist; i <= M::Orbit; ++i)
            hybrid->onPortChange({false, rack::engine::Port::OUTPUT, i});
        assert(!hybrid->demand && !audio->relation.prior);
        assert(!hybrid->field && hybrid->fields.consume());
        assert(!audio->tracing && hybrid->tracing && !lines[0].points.empty());
    }
    {
        using M = strangepact::StrangePact;
        using F = strangepact::ScarField;
        static_assert(M::Scars == 65 && M::Orbit == 17);
        auto field = std::make_unique<F>();
        F::Brush origin({0, 0, 0});
        field->write(origin, 0, 0);
        float start = field->sample(origin, 0);
        assert(start > 0 && std::abs(field->sample(origin, F::unit) - start * .5f) < 1e-6f);
        field->write(origin, F::unit, 1);
        assert(field->sample(origin, F::unit) < 0);
        assert(!field->sample(origin, F::unit + F::lifetime));
        for (int rate : {44100, 48000, 96000, 192000}) {
            M::ProcessArgs args{float(rate), 1.f / rate, 0};
            auto dry = std::make_unique<M>(), wet = std::make_unique<M>();
            wet->params[M::Scars].setValue(1);
            wet->params[M::ScarDepth].setValue(0);
            for (int i = 0; i < 2000; ++i) {
                dry->process(args);
                wet->process(args);
                assert(dry->core.left == wet->core.left);
            }
            assert(!dry->scars.active && !dry->scars.published.load());
            assert(wet->scars.active && !wet->tracing);
            wet->params[M::ScarDepth].setValue(3);
            wet->params[M::Freeze].setValue(1);
            wet->process(args);
            dry->process(args);
            assert(dry->core.left != wet->core.left);
            wet->inputs[M::Hold].setVoltage(10);
            auto time = wet->scars.published.load();
            for (int i = 0; i < 100; ++i)
                wet->process(args);
            assert(wet->scars.published.load() == time);
            wet->inputs[M::Hold].setVoltage(0);
            std::vector<float> recording;
            for (int pass = 0; pass < 2; ++pass) {
                wet->inputs[M::Reset].setVoltage(10);
                wet->process(args);
                assert(!wet->scars.active);
                wet->inputs[M::Reset].setVoltage(0);
                for (int i = 0; i < 12001; ++i) {
                    wet->process(args);
                    if (!pass)
                        recording.push_back(wet->core.left);
                    else
                        assert(recording[i] == wet->core.left);
                }
            }
            wet->params[M::Scars].setValue(0);
            wet->process(args);
            auto now = wet->scars.published.load();
            for (int j = 0; j < F::side * F::side; ++j) {
                auto ink = wet->scars.read(j, now);
                assert(!ink.a && !ink.b);
            }
        }
    }
    {
        using M = strangepact::StrangePact;
        for (int root = 0; root < 12; ++root)
            for (int scale = 0; scale < 5; ++scale)
                for (int n = -60; n <= 60; ++n) {
                    int q = strangepact::EchoMemory::quantize(n, root, scale);
                    assert(std::abs(n - q) <= 1);
                    assert(q == strangepact::EchoMemory::quantize(q, root, scale));
                    assert(strangepact::EchoMemory::quantize(root, root, scale) == root);
                }
        auto memory = std::make_unique<strangepact::EchoMemory>();
        strangepact::Settings settings;
        auto interval = [&](strangepact::Point a, strangepact::Point b, strangepact::Point lastA, strangepact::Point lastB) {
            strangepact::Point pos[] = {a, b};
            memory->part[0].last = lastA;
            memory->part[1].last = lastB;
            memory->tune(settings, pos, 0, 0, 1);
            return int(std::round(12 * (memory->part[1].pitch - memory->part[0].pitch)));
        };
        assert(interval({}, {}, {}, {}) == 0);
        assert(interval({.4f, 0, 0}, {}, {.3f, 0, 0}, {-.1f, 0, 0}) == 12);
        assert(interval({.4f, 0, 0}, {}, {.3f, 0, 0}, {.1f, 0, 0}) == 6);
        assert(interval({.8f, 0, 0}, {}, {}, {}) == 1);
        assert(interval({.4f, 0, 0}, {}, {.4f, 0, 0}, {}) == 4);
        assert(interval({.6f, 0, 0}, {-.6f, 0, 0}, {.6f, 0, 0}, {-.6f, 0, 0}) == 7);
        static_assert(M::RecallA == 18 && M::NoteB == 23 && M::Echoes == 69);
        for (int rate : {44100, 48000, 96000, 192000}) {
            M::ProcessArgs args{float(rate), 1.f / rate, 0};
            auto a = std::make_unique<M>(), b = std::make_unique<M>();
            for (auto* m : {a.get(), b.get()}) {
                m->params[M::Scars].setValue(1);
                m->params[M::Echoes].setValue(4);
                m->params[M::Pact].setValue(4);
                m->params[M::Root].setValue(2);
                m->params[M::Scale].setValue(4);
            }
            b->params[M::Projection].setValue(strangepact::XY);
            b->outputs[M::Image].channels = 1;
            for (int id = M::RecallA; id < M::Outputs; ++id) {
                b->outputs[id].channels = 1;
                b->onPortChange({true, rack::engine::Port::OUTPUT, id});
            }
            std::vector<float> audio;
            for (int pass = 0; pass < 2; ++pass) {
                int hits[2]{}, width[2]{};
                for (auto* m : {a.get(), b.get()}) {
                    m->inputs[M::Reset].channels = 1;
                    m->inputs[M::Hold].channels = 1;
                    m->process(args);
                    m->inputs[M::Reset].setVoltage(10);
                    m->process(args);
                    m->inputs[M::Reset].setVoltage(0);
                    assert(!m->echoes.active);
                }
                for (int n = 0; n < rate; ++n) {
                    a->process(args);
                    b->process(args);
                    assert(!a->tracing && a->core.left == b->core.left);
                    if (!pass)
                        audio.push_back(a->core.left);
                    else
                        assert(audio[n] == a->core.left);
                    for (int i = 0; i < 2; ++i) {
                        auto& out = b->outputs;
                        float pitch = out[M::NoteA + i].getVoltage() * 12;
                        assert(std::abs(pitch - std::round(pitch)) < .0001f);
                        int note = int(std::round(pitch));
                        assert(strangepact::EchoMemory::quantize(note, 2, 4) == note);
                        assert(out[M::Density].getChannels() == 2 && out[M::Density].getVoltage(i) >= 0 &&
                               out[M::Density].getVoltage(i) <= 10);
                        if (out[M::RecallA + i].getVoltage()) {
                            assert(out[M::Age].getVoltage(i) >= .04f);
                            if (!width[i])
                                ++hits[i];
                            ++width[i];
                        } else if (width[i]) {
                            assert(std::abs(width[i] - rate * .001f) < 1.1f);
                            width[i] = 0;
                        }
                    }
                }
                assert(hits[0] && hits[1]);
                assert(!a->echoes.published.load() && b->echoes.published.load());
                assert(b->echoes.flash[0].start.load() && b->echoes.flash[1].start.load());
            }
            b->inputs[M::Hold].setVoltage(10);
            auto tick = b->echoes.tick;
            b->process(args);
            assert(tick == b->echoes.tick && !b->outputs[M::RecallA].getVoltage());
            b->params[M::Scars].setValue(0);
            b->process(args);
            assert(!b->echoes.recording && !b->outputs[M::Age].getVoltage());
        }
    }
    {
        using M = strangepact::StrangePact;
        using E = strangepact::EncounterState;
        static_assert(M::Encounter == 73 && M::EncounterEdge == 77);
        for (int mode = E::Exchange; mode <= E::Mutate; ++mode) {
            E effect;
            effect.select(mode);
            strangepact::Engine engine;
            engine.voice[1].audio = 3;
            assert(effect.enter(engine) && !effect.enter(engine));
            assert(effect.donor == 1);
            for (int n = 0; n < 100; n++) {
                strangepact::Settings t;
                effect.apply(t, engine, .001f);
            }
            strangepact::Settings s;
            effect.apply(s, engine, .001f);
            if (mode == E::Exchange)
                assert(s.p[strangepact::Fold] == strangepact::defaults[strangepact::Width + strangepact::Fold] &&
                       s.p[strangepact::Width + strangepact::Fold] == strangepact::defaults[strangepact::Fold]);
            if (mode == E::Inherit)
                assert(s.p[strangepact::Fold] == s.p[strangepact::Width + strangepact::Fold]);
            if (mode == E::Repel)
                assert(s.pitch[0] > 0 && s.pitch[1] == -s.pitch[0]);
            if (mode == E::Entangle || mode == E::Merge)
                assert(std::abs(16 * (s.p[strangepact::Width] - s.p[0]) + s.pitch[1] - s.pitch[0] -
                                (mode == E::Merge ? 0 : 7.f / 12)) < 1e-5f);
            if (mode == E::Mutate)
                assert(s.p[strangepact::Chaos] != strangepact::defaults[strangepact::Chaos]);
            for (int edge = 0; edge < 3; ++edge) {
                auto a = std::make_unique<M>(), b = std::make_unique<M>();
                M::ProcessArgs args{48000, 1.f / 48000, 0};
                for (auto* m : {a.get(), b.get()}) {
                    m->params[M::Encounter].setValue(mode);
                    m->params[M::EncounterEdge].setValue(edge);
                    m->params[M::Scars].setValue(1);
                    m->inputs[M::Reset].channels = 1;
                    m->process(args);
                }
                b->params[M::Projection].setValue(strangepact::XY);
                b->outputs[M::Image].channels = 1;
                for (int i = M::Ghosts; i <= M::Bloom; ++i)
                    b->params[i].setValue(1);
                for (int i : {M::Collide, M::Escape}) {
                    b->outputs[i].channels = 1;
                    b->onPortChange({true, rack::engine::Port::OUTPUT, i});
                }
                std::vector<float> recording;
                for (int pass = 0; pass < 2; ++pass) {
                    for (auto* m : {a.get(), b.get()}) {
                        m->inputs[M::Reset].setVoltage(10);
                        m->process(args);
                        assert(!m->encounter.serial && !m->contact.load() && !m->encounter.offset[0]);
                        m->inputs[M::Reset].setVoltage(0);
                    }
                    for (int n = 0; n < 36000; ++n) {
                        auto before = a->encounter.serial;
                        a->process(args);
                        b->process(args);
                        if (a->encounter.serial != before)
                            assert(edge == 2 || b->outputs[M::Collide + edge].getVoltage() == 10);
                        assert(a->core.left == b->core.left && a->core.right == b->core.right);
                        if (pass)
                            assert(a->core.left == recording[n]);
                        else
                            recording.push_back(a->core.left);
                    }
                    assert(a->encounter.serial > 0 && a->encounter.serial <= 3);
                    assert(!a->contact.load() && b->contact.load());
                }
            }
        }
    }
    rack::contextSet(nullptr);
}
