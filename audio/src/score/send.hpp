#pragma once
#include "core.hpp"
#include <functional>
#include <string>

namespace rack::ui {
struct Menu;
}

namespace score {
// A finite, rectangular selection. Empty lanes in a chord become explicit rests.
struct Transfer {
    int width = 0, steps = 0, tempo = 0;
    double units = 0;
    Group rows[64]{};
    int localMeter = 0;
    std::string read(const Plan& plan) {
        width = steps = units = 0;
        tempo = plan.tempo;
        if (tempo != plan.tempo) return "Use a whole quarter BPM for transfer";
        int id = plan.graph.notes;
        if (id <= 0 || id >= bus || !plan.phrases[id].size)
            return "Connect a phrase to Poly Out";
        auto phrase = plan.phrases[id];
        localMeter = phrase.localMeter;
        if (plan.swing != 50)
            return "Set Score swing to 50. Use Drift swing after the copy";
        if (phrase.size > 64)
            return "Maximum 64 steps";
        double start = 0;
        for (int i = 0; i < phrase.size; ++i) {
            auto g = plan.groups[phrase.first + i];
            if (!i)
                units = g.end;
            std::string at = "Step " + std::to_string(i + 1) + " / ";
            if (std::abs(g.end - start - units)>1e-8)
                return at + "use equal lengths";
            if (g.count > 8)
                return at + "over 8 voices";
            if (g.count && !g.shortGate)
                return at + "needs stacc";
            if (g.count && (g.velocity < 1 || g.velocity > 100))
                return at + "invalid velocity";
            const int64_t startUnit = int64_t(std::llround(start));
            auto metric = plan.locate(startUnit);
            auto signature = localMeter ? sc::Meter::unpack(localMeter) : metric.signature;
            int pos = localMeter ? int(startUnit % signature.units()) : int(metric.place);
            g.velocity = std::clamp(g.velocity+g.accent,1,100);
            if (std::abs(start-std::round(start))<1e-8 && signature != sc::Meter{} && !(pos%2) && signature.group(pos/2))
                g.velocity = std::min(100,g.velocity+(pos ? 6 : 12));
            if (g.marcato)
                g.velocity = std::min(100, g.velocity + 20);
            width = std::max(width, g.count);
            rows[steps++] = g;
            start = g.end;
        }
        return width ? "" : "No notes";
    }
};
using SendStatus = std::function<bool(const std::string&)>;
void driftDestinations(rack::ui::Menu*, const Transfer&, SendStatus);
} // namespace score
