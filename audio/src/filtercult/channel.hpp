#pragma once
#include "oxo/Filter.hpp"
#include "exotic.hpp"

namespace cult {
using namespace oxo::s2;
enum Control { TYPE, CUT, RES, DRIVE, SHAPE, DETAIL, MIX, COUNT };
struct Setting {
    FilterSlotSettings p;
    double cutoff = 76, mix = 1, c=.5, d=.5;
    bool held = true, patched = false, right = false;
};

struct Channel {
    VoiceFilter classic;
    FilterModel other;
    Exotic exotic;
    int mode = -1;
    bool previousGate = false;
    Channel() { prepare(48000); }
    void setFreezePhase(int phase) { exotic.setFreezePhase(phase); }
    void prepare(double rate) {
        classic.Prepare(rate);
        other.Prepare(rate);
        exotic.prepare(rate);
        reset();
    }
    void reset() {
        classic.Reset();
        other.Reset();
        exotic.reset();
        mode = -1;
        previousGate = false;
    }
    double tick(double x, const Setting& s) {
        const bool high = s.patched && s.held;
        const bool rising = high && !previousGate;
        previousGate = high;
        return process(x, s, rising);
    }
    double process(double x, const Setting& s, bool rising, const Channel* shared = nullptr) {
        const auto& p = s.p;
        if (mode != p.mode) {
            mode = p.mode;
            classic.Reset();
            if(mode>=kFilterModeCount){exotic.reset(mode==Freeze||mode==SpectralGate);other.Reset();}
            else other.Select(mode);
        }
        double y;
        if(mode>=kFilterModeCount){
            y=exotic.tick(x,s.cutoff,p,s.held,s.patched,rising,shared?&shared->exotic:nullptr,s.right,s.c,s.d);
        } else if (mode == kClassicDiode && shared) {
            y = classic.ProcessDiodeFrom(FilterModel::Drive(x, p.drive), shared->classic);
        } else if (mode <= kClassicDiode) {
            classic.SetModulatedResonance(mode, s.cutoff, p.resonance);
            y = classic.Process(FilterModel::Drive(x, p.drive));
        } else {
            y = other.Process(x, s.cutoff, p, s.held,s.c);
        }
        if (!std::isfinite(y)) {
            reset();
            y = 0;
        }
        return x + s.mix * (y - x);
    }
};
}
