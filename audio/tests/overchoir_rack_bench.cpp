#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/overchoir/plugin.cpp"
#include <chrono>
#include <cstdio>
int main() {
    using M = overchoir::Overchoir;
    using Clock = std::chrono::steady_clock;
    auto module = std::make_unique<M>();
    auto& m = *module;
    M::ProcessArgs args{};
    args.sampleRate = 48000;
    args.sampleTime = 1.f / 48000;
    for (auto& output : m.outputs)
        output.channels = 1;
    for (int n : {1, 4, 16})
        for (int source : {0, 1, 16}) {
            if (source == 16 && n != 16)
                continue;
            for (auto& input : m.inputs)
                input.channels = n;
            m.inputs[M::Source].channels = source;
            for (int id = 0; id < M::Count; id++) {
                m.params[M::depthId(id)].setValue(.35f);
                if (id >= M::Body)
                    m.params[M::baseId(id)].setValue(.65f);
                for (int ch = 0; ch < n; ch++)
                    m.inputs[M::cvId(id)].setVoltage(ch * .5f - 3, ch);
            }
            m.inputs[M::Hold].channels = 1;
            for (int ch = 0; ch < n; ch++)
                m.inputs[M::Pitch].setVoltage((ch - 5) / 12.f, ch);
            double sum = 0, ns[9] = {};
            for (int pass = -1; pass < 9; pass++) {
                auto start = Clock::now();
                for (int i = 0; i < 48000; i++) {
                    args.frame++;
                    if (i % 16 == 0)
                        for (int ch = 0; ch < n; ch++)
                            m.inputs[M::cvId(M::Material)].setVoltage((i % 12000) * .0008f - 5 + .05f * ch,
                                                                      ch);
                    for (int ch = 0; ch < source; ch++)
                        m.inputs[M::Source].setVoltage(((i + ch) % 400) * .02f - 4, ch);
                    m.process(args);
                    sum += m.outputs[0].getVoltage(n - 1);
                    if (i % 1600 == 1)
                        m.meter.ready.store(false);
                }
                if (pass >= 0)
                    ns[pass] = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / 48000;
            }
            std::sort(ns, ns + 9);
            printf("voices %d input %d : %.1f ns checksum %.4f\n", n, source, ns[4], sum);
        }
}
