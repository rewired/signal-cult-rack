#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/hotcathode/plugin.cpp"
#include <cassert>
#include <chrono>
using namespace hot;
int main() {
    Context ctx;
    ctx.engine = new engine::Engine;
    contextSet(&ctx);
    {
        HotCathode m;
        assert(!m.getParamQuantity(Monitor)->randomizeEnabled);
        m.params[Monitor].setValue(NAN);
        assert(choice(&m, Monitor, 3) == 0);
        for (int i : {Bias, Load, hot::Level, Mix}) {
            m.inputs[i].channels = 1;
            m.inputs[i].setVoltage(INFINITY);
            m.params[i + Count].setValue(-1);
            assert(std::isfinite(m.mod(i).liveNorm));
            m.inputs[i].setVoltage(10);
            assert(m.mod(i).liveNorm == 0);
            m.inputs[i].channels = 0;
        }
        m.onReset({});
        m.onBypass({});
        m.onSampleRateChange({96000, 1.f / 96000});
        assert(!m.started);
        for (int model : {0, 1, 2, 3}) {
            m.params[gridModel].setValue(model == 3);
            m.params[tubeType].setValue(model >= 2);
            m.params[Supply].setValue(model >= 2 ? 2.f/3 : defaults[Supply]);
            m.params[HotCathode::ModelSelect].setValue(model ? 1 : 0);
            m.params[Bias].setValue(model ? defaults[Bias] : 2.5f / 3.3f);
            for (float rate : {44100.f, 48000.f, 96000.f, 192000.f}) {
                m.clear();
                m.params[Mix].setValue(1);
                m.inputs[m.Left].channels = 1;
                m.inputs[m.Right].channels = 0;
                double power = 0;
                auto start = std::chrono::steady_clock::now();
                for (int i = 0; i < 48000; ++i) {
                    m.inputs[m.Left].setVoltage(5.f * std::sin(.057 * i));
                    m.process({rate, 1.f / rate, i});
                    float a = m.outputs[m.OutL].getVoltage();
                    assert(a == m.outputs[m.OutR].getVoltage());
                    power += a * a;
                }
                auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                std::printf("%.0f Hz: %.1f%% of one core, %.3f Vrms\n", rate, elapsed * rate / 480,
                            std::sqrt(power / 48000));
                if (!model && rate == 48000.f)
                    assert(std::abs(std::sqrt(power / 48000) - 1.729) < .001);
                assert(power > 1000 && power < 48e5);
                m.inputs[m.Right].channels = 1;
                m.inputs[m.Right].setVoltage(0);
                m.inputs[Drive].channels = 1;
                m.inputs[Drive].setVoltage(5.f);
                m.params[Drive + Count].setValue(1);
                for (int i = 0; i < 2048; ++i) {
                    m.inputs[m.Left].setVoltage(5.f * std::sin(.057 * i));
                    m.process({rate, 1.f / rate, i});
                }
                assert(m.live[Drive] > .65f);
                assert(std::abs(m.outputs[m.OutR].getVoltage()) < .2f);
                m.inputs[Drive].channels = 0;
                m.inputs[Drive].setVoltage(0);
                m.inputs[m.Right].channels = 0;
                for (int i = 0; i < 4096; ++i) {
                    m.inputs[m.Left].setVoltage(i == 0 ? NAN : 5.f * std::sin(.057 * i));
                    m.process({rate, 1.f / rate, i});
                    for (auto& o : m.outputs)
                        assert(std::isfinite(o.getVoltage()));
                }
                assert(m.live[Drive] < .17f);
                m.params[Drive + Count].setValue(0);
                m.params[Mix].setValue(0);
                m.clear();
                for (int i = 0; i < 32; ++i) {
                    m.inputs[m.Left].setVoltage(i ? 0 : 1);
                    m.process({rate, 1.f / rate, i});
                    assert(m.outputs[m.OutL].getVoltage() == (i == 15 ? 1 : 0));
                }
            }
        }
        m.params[Mix].setValue(1);
        for (int t=2; t<=6; ++t) {
            m.params[tubeType].setValue(t);
            for (int k=0;k<Count;++k) {
                m.params[k].setValue(defaults[k]);
                auto* q=m.getParamQuantity(k);
                q->setDisplayValue(q->getDisplayValue());
                assert(std::abs(m.params[k].getValue()-defaults[k])<1e-5);
            }
            for (int pair=0;pair<=1;++pair) {
                m.params[Topology].setValue(pair);
                m.inputs[m.Right].channels=0;
                m.clear();
                double power=0;
                auto start=std::chrono::steady_clock::now();
                for(int i=0;i<48000;++i) {
                    m.inputs[m.Left].setVoltage(5.f*std::sin(.057*i));
                    m.process({48000,1.f/48000,i});
                    float a=m.outputs[m.OutL].getVoltage();
                    assert(a==m.outputs[m.OutR].getVoltage());
                    power+=a*a;
                }
                double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
                printf("Type %d PP %d %.2f%% core %.3f Vrms\n",t,pair,elapsed*100,std::sqrt(power/48000));
                assert(power>1000 && power<48e5);
            }
            for (float sr : {96000.f, 192000.f}) {
                m.onSampleRateChange({sr, 1.f / sr});
                m.params[Stereo].setValue(2);
                m.params[BiasMode].setValue(1);
                m.inputs[m.Right].channels = 1;
                m.inputs[m.Right].setVoltage(0);
                for (int n = 0; n < 1024; ++n) {
                    m.params[Monitor].setValue((n / 256) % 4);
                    m.inputs[m.Left].setVoltage(4.f * std::sin(.1 * n));
                    m.process({sr, 1.f / sr, n});
                    assert(m.channels[0].power.rails.b == m.channels[1].power.rails.b);
                    assert(m.channels[0].power.shift == m.channels[1].power.shift);
                    assert(m.monitor == (t == 6 && n >= 768 ? 0 : n / 256));
                    for (auto& o : m.outputs) assert(std::isfinite(o.getVoltage()));
                }
            }
            m.onSampleRateChange({48000, 1.f / 48000});
            for(int i=0; i<16384; ++i) {
                m.params[Stereo].setValue((i/3000)%3);
                m.params[Wiring].setValue((i/1300)%3);
                m.params[Monitor].setValue((i/500)%4);
                m.inputs[Supply].channels=(i/600)%2;
                m.params[Supply+Count].setValue(1);
                m.inputs[Supply].setVoltage(i%413==0 ? NAN : 9.f*std::cos(.063*i));
                m.inputs[m.Left].setVoltage(i%241==0 ? NAN : 10.f*std::sin(.071*i));
                m.inputs[m.Right].channels=(i/121)%2;
                m.inputs[m.Right].setVoltage(0);
                m.process({44100,1.f/44100,i});
                for(auto& o:m.outputs) assert(std::isfinite(o.getVoltage()) && std::abs(o.getVoltage())<=12);
            }
        }
        m.inputs[Supply].channels=0;
        for (int i = 0; i < 8192; ++i) {
            m.params[specimenSeed].setValue((i / 91) % 9);
            m.params[gridModel].setValue((i / 173) % 2);
            m.params[tubeType].setValue((i / 317) % 2);
            m.params[Mix].setValue(1);
            m.inputs[m.Left].setVoltage(5.f * std::sin(i * .07));
            m.process({48000, 1.f / 48000, i});
            assert(m.valve == bool((i / 317) % 2));
            for (auto& o : m.outputs)
                assert(std::isfinite(o.getVoltage()) && std::abs(o.getVoltage()) <= 12);
        }
    }
    contextSet(nullptr);
}
