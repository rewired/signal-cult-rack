#pragma once
#include "cone.hpp"

namespace cone {
// Behavioural voltage amplifier. One input unit represents full-scale excitation.
struct AmpSettings {
    double drive = 2.4, bias = .16, tightHz = 42;
    double bass = 1, mid = .82, treble = 1.15; // Linear band gains
    double master = 1.25, rail = 24, sag = .7;
};

struct Decimator {
    Phase odd;
    double delay[9]{}, previous = 0;
    int index = 0;
    double process(double a, double b) {
        delay[index] = a;
        index = (index + 1) % 9;
        const double y = .5 * delay[index] + odd.push(previous);
        previous = b;
        return y;
    }
};

class Amp {
    AmpSettings p;
    Phase up;
    Decimator out, tap;
    double tight, coupling, low, high, attack, release, offset;
    double dc = 0, block = 0, bass = 0, body = 0, envelope = 0;

    static double clip(double x) { return x / std::sqrt(1 + x * x); }

    double step(double u) {
        dc += tight * (u - dc);
        const double shaped = clip(p.drive * (u - dc) + p.bias) - offset;
        block += coupling * (shaped - block);
        const double ac = shaped - block;
        bass += low * (ac - bass);
        body += high * (ac - body);
        return p.bass * bass + p.mid * (body - bass) + p.treble * (ac - body);
    }

  public:
    double pre = 0, supply = 0;
    Amp(double fs, AmpSettings settings) : p(settings) {
        auto pole = [fs](double hz) { return -std::expm1(-3.141592653589793 * hz / fs); };
        tight = pole(p.tightHz);
        coupling = pole(12);
        low = pole(240);
        high = pole(1800);
        attack = -std::expm1(-1 / (.012 * fs));
        release = -std::expm1(-1 / (.18 * fs));
        offset = clip(p.bias);
    }

    // Previous speaker loss controls slow supply droop, outside the audio feedback path.
    double process(double input, double watts) {
        envelope += (watts > envelope ? attack : release) * (watts - envelope);
        supply = p.rail / (1 + p.sag * envelope / 40);
        const double half = 2 * up.push(input);
        const double a = step(up.delay());
        const double b = step(half);
        pre = tap.process(a, b);
        return supply * out.process(clip(p.master * a), clip(p.master * b));
    }
};
} // namespace cone
