#include "../src/rotor/motor.hpp"
#include <array>
#include <cassert>
#include <cstdio>
using namespace rotor;
using Settings = std::array<double, Count>;
constexpr Settings normal = {0, 0, .66, .54, .09, 0, 0, .38, 0, .24, .46, .62, .18, .38};
void valid(const Motor& m) {
    assert(std::abs(m.rps) <= 125 && m.gear >= 0 && m.gear < 1 && m.shaft >= 0 && m.shaft < 1);
    for (double v : m.out)
        assert(std::isfinite(v) && std::abs(v) <= 10);
}
void gearbox(int fs) {
    Rate rate(fs);
    auto step = [&](Motor& m, double ratio, int dir) {
        m.tick(rate, dir * 1000., true, normal.data(), 8, 0, Design::Flux, Operation::Servo,
               2., 8, .5, 0., false, ratio);
    };
    for (int dir : {-1, 1}) {
        Motor m;
        // Every integer gear combination, including shifts across the wrap.
        m.rps = dir * 125.;
        double expected = 0;
        for (int n = 1; n <= 128; ++n) {
            for (int k = 1; k <= 16; ++k) {
                step(m, double(k) / n, dir);
                expected += m.rps * k / (fs * double(n));
                assert(std::abs(std::remainder(m.gear - expected, 1.)) < 1e-10);
                assert(std::abs(m.out[Phase] - (10 * m.gear - 5)) < 1e-10);
            }
        }
        m = Motor{};
        m.rps = dir * 125.;
        int count = 0;
        bool high = false;
        for (int i = 0; i < fs + fs / 4000; ++i) {
            step(m, 16., dir);
            if (!i)
                assert(!m.out[Index]);
            if (m.out[Index] && !high)
                ++count;
            high = m.out[Index] > 0;
        }
        assert(count == 2000);
        m = Motor{};
        m.rps = dir * 16.;
        count = 0;
        for (int i = 0; i < fs + fs / 20; ++i) {
            m.tick(rate, dir * 128., true, normal.data(), 8, 0, Design::Flux, Operation::Servo,
                   2., 8, .5, 0., false, 1. / 16);
            count += m.out[Index] > 0;
        }
        assert(count == rate.pulseSamples);
    }
}
void tracking(int fs) {
    Rate rate(fs);
    Settings p = normal;
    for (int poles : {2, 4, 8, 16, 32, 64}) {
        Motor m;
        for (int dir : {1, -1}) {
            for (int i = 0; i < fs; i++) {
                m.tick(rate, dir * 16000, true, p.data(), poles);
                valid(m);
            }
            assert(m.limited && std::abs(m.out[Rpm] - dir * 10) < .00001);
            for (int i = 0; i < fs; i++)
                m.tick(rate, dir * 130.8128, true, p.data(), poles);
            assert(!m.limited && std::abs(m.rps * poles - dir * 130.8128) < .001);
        }
    }
    int first = -1;
    for (int dir : {1, -1}) {
        Motor m;
        int count = 0, start = -1;
        for (int i = 0; i < 3 * fs; i++) {
            m.tick(rate, dir * 440, true, p.data());
            if (m.out[Index]) {
                if (start < 0)
                    start = i;
                count++;
            }
        }
        assert(start > 2 * fs && count == rate.pulseSamples);
        if (first >= 0)
            assert(std::abs(first - start) <= 1);
        first = start;
        auto before = m.out[Mix];
        m.reset(1);
        m.tick(rate, dir * 440, true, p.data());
        assert(!m.out[Index] && std::abs(before - m.out[Mix]) < 1e-10);
        for (int i = 0; i < fs; i++)
            m.tick(rate, 440, false, p.data());
        assert(!m.tail && !m.out[Housing] && !m.out[Mix]);
    }
    Motor m;
    p[Load] = .5;
    p[Wobble] = 1;
    for (int i = 0; i < fs; ++i)
        m.tick(rate, 32, true, p.data());
    assert(m.rps * 8 > 30 && m.rps * 8 < 34);
    p[Load] = 1;
    p[Torque] = .05;
    for (int i = 0; i < fs; ++i)
        m.tick(rate, 32, true, p.data());
    assert(m.stall && !m.rps);
    p = normal;
    for (int i = 0; i < fs; ++i)
        m.tick(rate, 440, true, p.data());
    p[Inertia] = 1;
    for (int i = 0; i < fs; ++i) {
        double e = m.out[Energy];
        m.tick(rate, 440, false, p.data());
        assert(m.out[Energy] <= e + 1.e-10);
    }
    p[Brake] = 1;
    for (int i = 0; i < fs; ++i)
        m.tick(rate, 440, true, p.data());
    assert(!m.rps);
}
void levels(int fs) {
    Rate r(fs);
    Settings p = normal;
    p[Wear] = p[Shape] = p[Blend] = p[Body] = 1;
    for (double f : {440., 2148., 4400., 8000.}) {
        Motor m;
        double dc = 0, sq = 0, peak = 0;
        for (int i = 0; i < 3 * fs; ++i) {
            m.tick(r, f, true, p.data(), 64);
            valid(m);
            if (i < fs)
                continue;
            double b = m.out[Housing];
            dc += b;
            sq += b * b;
            peak = std::max(peak, std::abs(m.out[Mix]));
        }
        dc /= 2 * fs;
        double rms = std::sqrt(sq / (2 * fs));
        assert(std::abs(dc) < .006 && peak < 9.9 && rms > .2 && rms < 2);
        if (f == 4400)
            assert(std::abs(rms - 1.11) < .06);
        std::printf("%d Hz / %.0f Hz pickup  DC %.5f  RMS %.4f  MIX peak %.3f V\n", fs, f, dc, rms, peak);
    }
}
void stress() {
    Motor m;
    Settings p = normal;
    Rate rates[] = {Rate(44100), Rate(48000), Rate(96000), Rate(192000)};
    unsigned rng = 991;
    for (int i = 0; i < 500000; i++) {
        for (auto& x : p) {
            rng = rng * 1664525u + 1013904223u;
            x = (rng >> 16) / 65535.;
        }
        if (i % 10273 == 0)
            m.reset(1);
        m.tick(rates[(i / 421) % 4], i % 2000 < 1000 ? 15000 : -10000, (i % 97) != 0, p.data(),
               2 << ((i / 139) % 6), (i / 211) & 31, Design((i / 317) % designCount),
               Operation((i / 163) % 3));
        valid(m);
    }
    // Same physical speed, different pickup. Mechanical taps must match.
    Motor a, b;
    for (int i = 0; i < 144000; i++) {
        a.tick(rates[1], 440, true, normal.data(), 8);
        b.tick(rates[1], 3520, true, normal.data(), 64);
        for (int tap : {Housing, Rpm, Phase, Energy, Index})
            assert(a.out[tap] == b.out[tap]);
    }
    Motor old = a;
    old.tick(rates[3], 440, true, normal.data(), 8);
    a.tick(rates[3], 440, true, normal.data(), 64);
    assert(a.magnetic.left == 1 && std::abs(old.out[Mix] - a.out[Mix]) < .02);
    for (int i = 0; i < 192000; i++) {
        a.tick(rates[3], 440, true, normal.data(), 64);
        valid(a);
    }
}
void designs(int fs) {
    Rate rate(fs);
    double signature[designCount]{};
    for (int k = 0; k < designCount; k++) {
        double coast = 0;
        for (auto op : {Operation::Servo, Operation::Free, Operation::Coast}) {
            Motor m;
            auto p = normal;
            auto run = [&](int samples, double note, bool on) {
                double sum = 0;
                for (int j = 0; j < samples; j++) {
                    m.tick(rate, note, on, p.data(), 8, allAudio, Design(k), op);
                    valid(m);
                    sum += m.rps;
                }
                return sum / samples;
            };
            run(fs, 440, true);
            double unloaded = run(fs / 4, 440, true);
            if (op != Operation::Free)
                assert(std::abs(unloaded * 8 - 440) < .15);
            else
                assert(unloaded > 1 && unloaded < 55);
            double rms = 0, dc = 0;
            for (int j = 0; j < fs / 2; j++) {
                run(1, 440, true);
                rms += m.out[Housing] * m.out[Housing];
                dc += m.out[Housing];
            }
            rms = std::sqrt(2 * rms / fs);
            assert(rms > .05 && rms < 4 && std::abs(2 * dc / fs) < .1);
            if (op == Operation::Servo) {
                signature[k] = rms;
                for (int other = 0; other < k; other++)
                    assert(std::abs(signature[other] - rms) > 1.e-6);
            }
            p[Load] = .25;
            run(fs / 2, 440, true);
            double loaded = run(fs / 4, 440, true);
            if (op == Operation::Free)
                assert(loaded < unloaded - 1);
            else
                assert(std::abs(loaded * 8 - 440) < .2);
            p[Load] = 0;
            run(fs, 440, true);
            run(fs / 4, 440, false);
            if (op == Operation::Servo)
                coast = m.rps;
            if (op == Operation::Coast)
                assert(m.rps > coast + 1);
            std::printf("model %d %d %d unloaded %.5f loaded %.5f release %.5f rms %.5f\n", fs, k, int(op),
                        unloaded, loaded, m.rps, rms);
            run(fs, -440, true);
            assert(m.rps < 0);
            p[Brake] = 1;
            run(fs, -440, true);
            assert(!m.rps);
            m.reset(17);
            p[Brake] = 0;
            run(1, -440, true);
            assert(!m.out[Index]);
            run(fs, -64000, true);
            assert(m.limited && m.rps >= -125);
            double position = m.shaft;
            m.tick(rate, 16000, true, p.data(), 64, allAudio, Design((k + 1) % designCount), Operation::Free);
            assert(m.casing.left == 1 && m.magnetic.left == 1);
            assert(std::abs(std::remainder(m.shaft - position, 1.)) <= 125. / fs + 1e-12);
        }
    }
}
void receiverPosition(int fs) {
    Rate rate(fs);
    Settings p = normal;
    p[Shape] = p[Flux] = 0;
    for (int dir : {-1, 1})
        for (int bars : {1, 8, 31, 64}) {
            Motor ref, m;
            ref.rps = m.rps = dir * 50;
            for (int i = 0; i < fs; ++i) {
                double pos = i < fs / 4       ? .25 / bars
                             : i < fs / 2     ? .5 / bars
                             : i < 3 * fs / 4 ? (i % 2 ? .5 : -.5)
                                              : .5 * std::sin(tau * 2 * i / fs);
                ref.tick(rate, 400 * dir, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, .5,
                         bars);
                m.tick(rate, 400 * dir, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, .5, bars,
                       .5, pos);
                valid(m);
                for (int j : {Mag, Comm, Housing, Rpm, Phase, Energy, Index})
                    assert(ref.out[j] == m.out[j]);
                if (i % (fs / 4) == 0)
                    continue;
                double spread = .5 * bars / 160.;
                double expected =
                    4 * std::sin(tau * (m.shaft - pos) * bars) / ((1 + spread * spread) * 1.003);
                assert(std::abs(m.out[Opt] - expected) < .0001);
            }
        }
    Motor m, ref;
    m.rps = ref.rps = 50;
    p[Shape] = 1;
    for (int i = 0; i < 1000; ++i) {
        ref.tick(rate, 400, true, p.data());
        m.tick(rate, 400, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, 2, 8, .5,
               (i % 7 - 3) / 8.);
        assert(std::abs(m.out[Opt] - ref.out[Opt]) < .0001);
    }
}
void optics(int fs) {
    Rate rate(fs);
    Settings p = normal;
    p[Shape] = 1;
    for (double width : {.05, .25, .5, .75, .95}) {
        Motor m, ref;
        m.rps = ref.rps = 50;
        double dc = 0, fundamental = 0, second = 0;
        for (int j = 0; j < fs; ++j) {
            m.tick(rate, 400, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, .5, 8, width);
            ref.tick(rate, 400, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, .5, 8);
            valid(m);
            for (int i : {Mag, Comm, Housing, Rpm, Phase, Energy, Index})
                assert(m.out[i] == ref.out[i]);
            double phase = tau * 400 * (j + 1) / fs;
            dc += m.out[Opt];
            fundamental += m.out[Opt] * std::sin(phase);
            second += m.out[Opt] * std::cos(2 * phase);
        }
        assert(std::abs(dc / fs) < .001 && fundamental > 0);
        // H2/H1 includes the relative spatial attenuation of the second harmonic.
        double c = 1. / (1. + .025 * .025);
        assert(std::abs(second / fundamental + std::cos(.5 * tau * width) * c * c * c) < .001);
        std::printf("PWM %d %.2f DC %.6f H2/H1 %.5f\n", fs, width, dc / fs, second / fundamental);
    }
    // At 50 shaft turns/s every integer bar count has an exact number
    // of cycles per second. Measure fundamental and third harmonic by DFT.
    for (int bars : {1, 8, 16, 31, 64}) {
        Motor near, far, solo;
        near.rps = far.rps = solo.rps = 50;
        double a = 0, b = 0, c = 0, d = 0;
        for (int j = 0; j < fs; ++j) {
            near.tick(rate, 400, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, .5, bars);
            far.tick(rate, 400, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, 5, bars);
            solo.tick(rate, 400, true, p.data(), 8, bit(Opt), Design::Flux, Operation::Servo, .5, bars);
            valid(near);
            valid(far);
            assert(std::abs(solo.out[Opt] - near.out[Opt]) < 1e-8);
            for (int i : {Mag, Comm, Housing, Rpm, Phase, Energy, Index})
                assert(near.out[i] == far.out[i]);
            double phase = tau * 50 * bars * (j + 1) / fs;
            a += near.out[Opt] * std::sin(phase);
            b += far.out[Opt] * std::sin(phase);
            c += near.out[Opt] * std::sin(3 * phase);
            d += far.out[Opt] * std::sin(3 * phase);
        }
        assert(a > b && b > 0 && c / a > d / b);
        std::printf("OPT %d bars %d F0 %d Hz near/far %.5f %.5f V H3 %.6f %.6f\n", fs, bars, 50 * bars,
                    2 * a / fs, 2 * b / fs, c / a, d / b);
    }
    Motor m;
    double rms = 0;
    for (int j = 0; j < fs; ++j) {
        m.tick(rate, 400, true, p.data(), 8, allAudio, Design::Step, Operation::Servo,
               .5 + 4.5 * (j % 257) / 256, 1 + (j % 64), .5 + .45 * std::sin(tau * 117 * j / fs));
        valid(m);
        rms += m.out[Opt] * m.out[Opt];
    }
    assert(rms / fs > .001);
}
// Independent Fourier sum for both the polynomial shortcut and the
// Nyquist-tapered fallback. Include the extremes of the PWM range.
void opticalReference(int rate) {
    Rate r(rate);
    auto p = normal;
    p[Shape] = 1;
    double worst = 0;
    for (double width : {.05, .25, .5, .75, .95}) {
        for (int bars : {1, 8, 31, 64}) {
            Motor m;
            m.rps = 50;

            for (int j = 0; j < 1024; j++) {
                m.tick(r, 400, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, .5, bars, width);
                double c = 1 / (1 + std::pow(.5 * bars / 160., 2));
                double expected = 0;
                for (int k = 1; k <= 8; k++) {
                    double taper = std::clamp((.48 - k * 50. * bars / rate) * 16., 0., 1.);
                    expected += 4 * std::pow(c, k * k) / 1.003 * std::sin(.5 * tau * k * width) / k *
                                std::cos(tau * k * (m.shaft * bars - .25)) * taper;
                }
                worst = std::max(worst, std::abs(m.out[Opt] - expected));
            }
        }
    }

    assert(worst < .0002);
}
void transitions(int fs) {
    Rate r(fs);
    Motor base;
    auto p = normal;
    for (int i = 0; i < fs + 13; i++)
        base.tick(r, 440, true, p.data(), 8, bit(Mix));
    for (int tap : {Mag, Opt, Comm, Housing}) {
        auto a = base, b = base;
        for (int i = 0; i < fs / 50; i++) {
            a.tick(r, 440, true, p.data(), 8, bit(Mix));
            b.tick(r, 440, true, p.data(), 8, bit(Mix) | bit(tap));
            assert(a.out[Mix] == b.out[Mix]);
        }
    }
    auto a = base, b = base;
    for (int i = 0; i < fs / 20; ++i) {
        a.tick(r, 440, false, p.data(), 8, allAudio, Design::Flux, Operation::Coast);
        b.tick(r, 440, false, p.data(), 16, allAudio, Design::Flux, Operation::Coast);
        assert(a.out[Opt] == b.out[Opt] && a.out[Housing] == b.out[Housing] && a.rps == b.rps);
    }
    for (int k = 0; k < designCount; k++) {
        auto m = base;
        double before = m.rps;
        m.tick(r, 440, true, p.data(), 8, allAudio, Design(k));
        assert(std::abs(m.rps - before) < .01);
        for (int j = 0; j < fs / 4; j++) {
            m.tick(r, 440, true, p.data(), 8, allAudio, Design(k));
            assert(m.rps > 0);
        }
    }
    auto heavier = base;
    p[Inertia] = 1;
    heavier.tick(r, 440, false, p.data(), 8, allAudio, Design::Flux, Operation::Coast);
    assert(heavier.rps < base.rps - .001);
    p = normal;
    for (int k = 0; k < 4; k++) {
        auto m = base;
        double lo = 10, hi = -10;
        for (int i = 0; i < fs / 8; i++) {
            m.tick(r, 440, true, p.data(), k == 0 && i % 2 ? 16 : 8, allAudio,
                   k == 1 ? Design(i % 6) : Design::Flux, k == 2 ? Operation(i % 3) : Operation::Servo, 2,
                   k == 3 ? 1 + i % 64 : 8);
            valid(m);
            double sample = m.out[k == 3 ? Opt : Mix];
            lo = std::min(lo, sample);
            hi = std::max(hi, sample);
        }
        assert(hi - lo > 1);
    }
    for (int i = 0; i < fs / 100; ++i) {
        auto ang = std::remainder(.012 * i, 1.);
        base.tick(r, 440, true, p.data(), 8, allAudio, Design::Flux, Operation::Servo, .5, 64, .5, ang);
        if (i > fs / 200)
            assert(base.out[Opt] == 0);
    }
    Motor stopped;
    double peak = 0;
    for (int i = 0; i < fs / 4; i++) {
        stopped.tick(r, 440, false, p.data(), 8, allAudio, Design::Flux, Operation::Servo, 1, 8, .5,
                     std::remainder(10. * i / fs, 1.), true);
        assert(stopped.out[Rpm] == 0 && stopped.out[Housing] == 0 && stopped.out[Mag] == 0);
        peak = std::max(peak, std::abs(stopped.out[Opt]));
    }
    assert(peak > 1);
    stopped.tick(r, 440, false, p.data());
    assert(stopped.out[Opt] == 0);
}
int main(int argc, char** argv) {
    for (int i = 0; i < 4096; ++i) {
        double x = (i + .5) / 4096.;
        assert(sine(-x) == sine(1 - x));
        assert(std::abs(sine(-x)) <= 1);
    }
    bool ready = true;
    double phase = .25;
    assert(Motor::advance(phase, -3.5, ready) && phase == .75);
    assert(Rate(0).dt == Rate().dt);
    for (int fs : {44100, 48000, 96000, 192000}) {
        opticalReference(fs);
        transitions(fs);
        receiverPosition(fs);
        optics(fs);
        designs(fs);
        tracking(fs);
        gearbox(fs);
        levels(fs);
    }
    stress();
    if (argc == 2) {
        auto file = std::fopen(argv[1], "wb");
        assert(file);
        Rate r;
        Motor motor;
        Settings p = {0, 0, .08, .91, .27, 0, 0, .25, .5, .6, .4, .55, .3, .7};
        for (int i = 0; i < 48000 * 7; i++) {
            double t = i / 48000.;
            p[Brake] = t > 5.6 ? .12 : 0;
            motor.tick(r, 440, t > .2 && t < 3.8, p.data());
            float samples[] = {float(motor.out[Housing]), float(motor.out[Mix])};
            std::fwrite(samples, sizeof(float), 2, file);
        }
        std::fclose(file);
    }
    std::puts("PASS");
}
