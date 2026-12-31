#include "../src/tension/engine.hpp"
#include <cassert>
#include <cstdio>
#include <memory>

static void testPitch() {
    // Count positive crossings with sub-sample interpolation after the attack.
    for (int rate : {44100, 48000, 96000, 192000}) {
        for (float v : {-4.f, -2.f, 0.f, 7.f / 12, 1.f, 3.f, 4.f}) {
            tension::Mode mode;
            double first = 0, last = 0;
            float prev = 0;
            int n = 0;
            for (int i = 0; i < rate; ++i) {
                float y = mode.tick(v, rate, .99999, i == 0 ? 1.f : 0.f);
                if (prev < 0 && y >= 0) {
                    last = i - y / (y - prev);
                    if (n++ == 0)
                        first = last;
                }
                prev = y;
            }
            double hz = (n - 1) * rate / (last - first);
            assert(std::abs(1200 * std::log2(hz / (261.6255653 * std::exp2(v)))) < .1);
        }
    }
    const float poly[] = {0, 4.f / 12, 7.f / 12, 2.f};
    for (int channels : {1, 2, 3, 4}) {
        auto actual = std::make_unique<tension::Tank>();
        auto expected = std::make_unique<tension::Tank>();
        float ref[] = {0, channels > 1 ? poly[1] : 0, channels > 2 ? poly[2] : 0};
        for (int i = 0; i < 8192; ++i) {
            auto a = actual->tick(0, .8f, .5f, .7f, poly, channels, i == 4);
            auto b = expected->tick(0, .8f, .5f, .7f, ref, 3, i == 4);
            assert(a == b);
            const unsigned noteB = channels > 1 ? 64 : 60;
            const unsigned noteC = channels > 2 ? 67 : 60;
            assert(actual->displayNotes() == (60u | (noteB << 8) | (noteC << 16)));
            if (i == 500)
                assert(std::abs(a[0]) + std::abs(a[1]) > .01);
        }
    }
}

static void testMotion() {
    auto tank = std::make_unique<tension::Tank>();
    for (int i = 0; i < 5000; ++i)
        tank->tick(0, .8f, .3f, .7f);
    for (const auto& m : tank->motion)
        assert(m.snapshot() == 0);

    // Drive only the audio input. The first reflection reaches A before C.
    int first[3] = {};
    for (int i = 1; i <= 8000; ++i) {
        tank->tick(i == 1 ? 1.f : 0.f, .8f, 0, .7f);
        for (int j = 0; j < 3; ++j)
            if (!first[j] && (tank->motion[j].snapshot() >> 16))
                first[j] = i;
    }
    assert(first[0] > 0 && first[0] < first[1] && first[1] < first[2]);
    for (int i = 0; i < 96000; ++i)
        tank->tick(0, .8f, 0, .7f);
    for (const auto& m : tank->motion)
        assert(m.snapshot() == 0);

    float chord[] = {-1.f, 0.f, 1.f};
    for (int i = 0; i < 4800; ++i)
        tank->tick(0, .8f, .5f, .7f, chord, 3, i == 0);
    assert(tank->motion[0].phase < tank->motion[1].phase);
    assert(tank->motion[1].phase < tank->motion[2].phase);
}

static void testShake() {
    for (int rate : {44100, 48000, 96000}) {
        auto tank = std::make_unique<tension::Tank>(rate);
        auto free = std::make_unique<tension::Tank>(rate);
        int contacts = 0, bursts = 0;
        double difference = 0;
        for (int i = 0; i < rate * 4; ++i) {
            const float force = i < rate * 3 ? 1.f : 0.f;
            tank->tick(0, .8f, .5f, .9f, nullptr, 0, false, force);
            free->tick(0, .8f, .5f, .2f, nullptr, 0, false, force, false);
            auto& s = tank->suspension;
            for (int k = 0; k < 2; ++k) {
                assert(s.x[k] - s.x[k + 1] <= 1.00001f);
                assert(free->suspension.contact[k] == 0);
                if (s.contact[k] > 0)
                    contacts |= 1 << k;
            }
            for (int k = 0; k < 3; ++k) {
                assert(std::abs(tank->direct[k]) <= 10.f);
                if (!contacts)
                    assert(tank->direct[k] == free->direct[k]);
                difference += std::abs(tank->direct[k] - free->direct[k]);
            }
        }
        assert(contacts && difference > 1 && tank->suspension.energy == 0);
        tension::Suspension light;
        for (int i = 0; i < rate * 6; ++i) {
            light.tick(i == 0 ? .2f : 0.f, true, 1.f / rate);
            bursts += light.drive != 0;
            assert(light.contact[0] == 0 && light.contact[1] == 0);
        }
        assert(bursts >= 2 && light.x[0] == 0);
    }
}

static void testClockAndContact() {
    for (int rate : {44100, 48000, 96000, 192000}) {
        tension::BeatClock clock;
        const int beat = rate / 2;
        tension::Suspension shake;
        for (int i = 0; i < beat * 5; ++i) {
            const bool pulse = clock.tick(i % beat == 0, rate);
            shake.tick(i >= beat ? 1.f : 0.f, true, 1.f / rate, clock.period > 0, pulse);
            assert((shake.drive != 0) == pulse);
            assert(pulse == (i >= beat && (i * 4) / beat != ((i - 1) * 4) / beat));
        }
        assert(clock.decay(0.f, rate) == .25f);
        assert(clock.decay(.55f, rate) == 2.f);
        assert(clock.decay(1.f, rate) == 8.f);
        clock.tick(true, rate);
        for (int j = 1; j <= rate * 3 / 4; ++j)
            clock.tick(j == rate * 3 / 4, rate);
        assert(clock.decay(.55f, rate) == 3.f);
        for (int i = 0; i < rate * 2; ++i)
            clock.tick(false, rate);
        assert(clock.period == 0 && clock.decay(1.f, rate) == 12.f);
        for (int source = 0; source < 3; ++source) {
            tension::Suspension s;
            bool hit = false;
            for (int i = 0; i < rate / 2; ++i) {
                float x = source == 0 ? 0.f : (source == 1 ? .2f : 1.f) *
                    std::sin(i * 2764.6f / rate) * std::exp(-16.f * i / rate);
                s.excite(x, source == 0 && i == 0, 1.f / rate);
                s.tick(0, true, 1.f / rate);
                hit |= s.contact[0] > 0 || s.contact[1] > 0;
            }
            assert(hit == (source != 1));
        }
    }
}

static void testHeldShake() {
    // Tuned SHAKE must not overwhelm the broadband return with hard
    // periodic mode impulses. Also check release at the shortest decay.
    auto tank = std::make_unique<tension::Tank>();
    float pitch[] = {-1.f, .25f, 7.f / 12.f};
    double energy = 0, tail = 0;
    for (int i = 0; i < 48000 * 12; ++i) {
        const auto wet = tank->tick(0, .84f, 0, .73f, pitch, 3, false, i < 480000 ? 1.f : 0.f);
        for (auto v : wet) {
            assert(std::isfinite(v) && std::abs(v) < 1.f);
            if (i < 480000)
                energy += v * v;
            if (i >= 528000)
                tail += v * v;
        }
    }
    assert(energy > 1 && tail < energy * .0001);
}

static void testLanes() {
    tension::Wide wide;
    float reference[3][200]{};
    for (int i = 0; i < 4096; ++i) {
        tension::Wide::Frame x{float(i % 7), float(i % 9), float(i % 11), 0};
        auto y = wide.tick(x);
        for (int lane = 0; lane < 3; ++lane) {
            float v = x[lane];
            for (auto& s : reference[lane]) {
                float out = s - .62f * v;
                s = v + .62f * out;
                v = out;
            }
            assert(std::abs(y[lane] - v) < .0001f);
        }
    }
    tension::Tank a(384000), b(384000);
    assert(a.rate == 384000 && a.c.length == 2459 * 8 && a.c.k == 64);
    b.directMask = 2;
    for (int i = 0; i < 64000; ++i) {
        a.eco = b.eco = (i / 16000) & 1;
        float x = i == 0 ? 1.f : 0.f;
        auto y = a.tick(x, 1, .7f, .8f);
        auto z = b.tick(x, 1, .7f, .8f);
        assert(y == z && a.direct[1] == b.direct[1] && !b.direct[0] && !b.direct[2]);
    }
}

int main() {
    tension::BeatClock clock;
    clock.period = 48000;
    assert(clock.decay(-1, 48000) == .5f && clock.decay(2, 48000) == 16);
    assert(clock.decay(NAN, 48000) == .5f);
    tension::Spring spring;
    spring.setup(96000, 6, 1891, .66f);
    assert(std::abs(std::pow(1 - spring.airCoeff, 2) - .33) < 1e-6);
    testLanes();
    testHeldShake();
    testClockAndContact();
    testShake();
    testMotion();
    testPitch();
    for (int rate : {8000, 44100, 48000, 96000, 192000}) {
        auto tank = std::make_unique<tension::Tank>(rate);
        for (int i = 0; i < rate; ++i) {
            float u = (i % 1000) / 999.f;
            auto y = tank->tick(i % 159 == 0 ? 4.f : 0.f, u, 1.f - u, u);
            for (float v : y)
                assert(std::isfinite(v) && std::abs(v) <= 10.f);
        }
    }
    auto dry = std::make_unique<tension::Tank>();
    auto drip = std::make_unique<tension::Tank>();
    auto shortTail = std::make_unique<tension::Tank>();
    double delta = 0, late = 0, shortLate = 0, stereo = 0;
    for (int i = 0; i < 144000; ++i) {
        float x = i == 0 ? 1.f : 0.f;
        auto a = dry->tick(x, 0, .7f, 1);
        auto b = drip->tick(x, i < 24000 ? 1 : 0, .7f, 1);
        auto c = shortTail->tick(x, 0, 0, 1);
        assert(dry->a.low == drip->a.low && dry->b.low == drip->b.low && dry->c.low == drip->c.low);
        // Let the post-mix tone filter settle after closing the drip return.
        if (i >= 24064)
            assert(a == b);
        delta += std::abs(a[0] - b[0]);
        stereo += std::abs(a[0] - a[1]);
        if (i >= 96000) {
            late += a[0] * a[0];
            shortLate += c[0] * c[0];
        }
    }
    assert(delta > 1 && stereo > 1 && late > 1e-6 && late > shortLate * 1000);
    printf("Drip difference %.3f, late energy %.8g vs %.8g\n", delta, late, shortLate);
}
