// Runs Drift against the Scenes timing core, wired SCENE OUT > WT.
// Each cable carries the previous sample, as in Rack. Requests are swept over every sample of a bar.
// With Drift as clock, Scenes hears each beat one sample late. An event on exactly that sample lands on
// different sides of the beat: one request per bar, one RST per beat. A common clock has no such gap.
#include <engine/Engine.hpp>
#undef PRIVATE
#include "../src/drift/plugin.cpp"
#include "../../video/src/scene_clock.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
static void expect(bool passed, const std::string& what) {
    std::printf("%s  %s\n", passed ? "PASS" : "FAIL", what.c_str());
    failures += !passed;
}

struct Rig {
    static constexpr int rate = 4000, beat = 200;
    static constexpr int unheard = 11;
    Drift drift;
    scenes::SceneClock clock;
    const bool driftLeads;
    float cable = scenes::volts(0);
    bool clockHigh = false, resetHigh = false;
    int64_t frame = 0, driftAt = -1, scenesAt = -1;
    int driftScene = -1, scenesScene = -1, launches = 0;

    explicit Rig(bool leads = false) : driftLeads(leads) {
        // Root identifies the launched slot, including a restart of the active scene.
        drift.put(Run, 1);
        drift.put(Bpm, 300);
        for (int i = 0; i < scenes::count; i++) {
            drift.put(Root, i);
            drift.storeScene(i);
        }
        drift.activeScene = clock.active = 0;
        drift.put(MacroInput, 4);
        drift.put(Quant, 1);
        for (int id : {1, 3, int(WeightIn)})
            drift.inputs[id].channels = 1;
        drift.inputs[0].channels = !leads;
        drift.outputs[32].channels = 1;
    }
    // Drift's own clock is limited to 300 BPM.
    int period() const { return driftLeads ? rate * 60 / 300 : beat; }

    void step(int request = -1, bool reset = false, bool hold = false, bool running = true) {
        const bool level = running && frame % beat < beat / 2;
        const float heard = driftLeads ? drift.outputs[32].getVoltage() : level * 10.f;
        drift.inputs[0].setVoltage(driftLeads ? 0.f : level * 10.f);
        drift.inputs[1].setVoltage(reset * 10.f);
        drift.inputs[3].setVoltage(hold * 10.f);
        drift.inputs[WeightIn].setVoltage(cable);
        drift.put(Root, unheard);
        drift.process({float(rate), 1.f / rate, frame});
        if (drift.val(Root) != unheard) {
            driftScene = drift.val(Root);
            driftAt = frame;
            ++launches;
        }
        const bool pulse = heard >= 1.f && !clockHigh, edge = reset && !resetHigh;
        clockHigh = heard >= 1.f;
        resetHigh = reset;
        const int recalled = clock.step(true, pulse, edge, request);
        if (recalled >= 0) {
            scenesScene = recalled;
            scenesAt = frame;
        }
        cable = scenes::volts(clock.out());
        ++frame;
    }
    void run(int64_t samples) {
        while (samples-- > 0)
            step();
    }
    void forget() { driftAt = scenesAt = driftScene = scenesScene = -1, launches = 0; }
    bool together(int scene) const {
        return driftScene == scene && scenesScene == scene && std::abs(driftAt - scenesAt) <= 1;
    }
};

static std::string tally(int good, int total) {
    return ": " + std::to_string(good) + " of " + std::to_string(total);
}

static void sweepRequests(bool leads, bool byBeat) {
    const int total = 4 * Rig(leads).period();
    int good = 0;
    for (int offset = 0; offset < total; offset++) {
        Rig r(leads);
        if (byBeat) {
            r.drift.put(Quant, 0);
            r.clock.grid = scenes::Beat;
        }
        r.run(total + offset);
        r.forget();
        r.step(5);
        r.run(2 * total);
        good += r.together(5);
    }
    expect(good == total - leads, std::string(leads ? "Drift leads" : "Common clock") +
                              (byBeat ? ", GRID BEAT" : ", GRID BAR") + tally(good, total));
}

static void sweepResets(bool leads) {
    const int total = 4 * Rig(leads).period();
    int good = 0;
    for (int offset = 0; offset < total; offset++) {
        Rig r(leads);
        r.run(total + offset);
        for (int i = 0; i < 5; i++)
            r.step(-1, true);
        while (r.frame < 3 * total || r.frame % r.period() != r.period() / 3)
            r.step();
        r.forget();
        r.step(3);
        r.run(2 * total);
        good += r.together(3);
    }
    expect(good == total - 4 * leads,
           std::string("RST, ") + (leads ? "Drift leads" : "common clock") + tally(good, total));
}

static void testVoltages() {
    bool good = true;
    for (int i = 0; i < scenes::count; i++) {
        good &= Drift::sceneFromVolts(scenes::volts(i)) == i && scenes::fromVolts(scenes::volts(i)) == i;
    }
    expect(good, "Eight scene voltages match Drift");
    good = true;
    for (int mv = -1000; mv <= 11000; ++mv) {
        float v = mv / 1000.f;
        good &= Drift::sceneFromVolts(v) == scenes::fromVolts(v);
    }
    expect(good, "Drift and Scenes agree across all WT boundaries");
    good = true;
    for (int n = 2; n <= 16; n++)
        for (int i = 0; i < n; i++)
            good &= scenes::fromSection(float(i) / (n - 1) * 10, n) == i;
    expect(good, "Score current-section, 2 to 16 sections");
    expect(Drift::sceneFromVolts(NAN) == 0 && Drift::sceneFromVolts(INFINITY) == 0 &&
               scenes::fromVolts(-5.f) == 0 && scenes::fromVolts(12.f) == 7 && scenes::fromVolts(NAN) == 0 &&
               scenes::fromSection(INFINITY, 4) == 0,
           "Out-of-range and non-finite voltages");
}

static void testUnclocked() {
    scenes::SceneClock c;
    expect(c.step(false, false, false, 2) == 2 && c.active == 2, "No clock: recall at once");
    c.grid = scenes::Now;
    expect(c.step(true, false, false, 4) == 4 && c.queued < 0, "GRID NOW: recall at once");
    // A request on the bar edge waits, because Drift only sees it one sample later.
    c = {};
    expect(c.step(true, true, false, 1) < 0 && c.queued == 1, "Request on the bar edge waits");
}

static void testEveryday() {
    {
        Rig r;
        r.run(900);
        r.forget();
        r.step(4);
        r.run(100);
        r.clock.queued = -1;
        r.run(1800);
        expect(!r.launches && r.scenesScene < 0, "Cancel leaves both alone");
    }
    {
        Rig r;
        r.run(900);
        r.forget();
        r.step(4);
        r.run(100);
        r.step(6);
        r.run(1800);
        expect(r.together(6) && r.launches == 1, "Change of mind recalls the last choice once");
    }
    {
        Rig r;
        r.run(900);
        r.forget();
        r.step(0);
        r.run(1800);
        expect(r.scenesScene == 0 && !r.launches, "Tapping the active pad restores only the picture");
    }
    {
        Rig r;
        for (int i = 0; i < 1000; i++)
            r.step(i == 500 ? 2 : -1, i == 400, false, false);
        r.forget();
        r.run(1000);
        expect(r.together(2), "Pad chosen while stopped starts with RUN");
    }
    {
        Rig r;
        r.run(900);
        for (int i = 0; i < 400; i++)
            r.step(-1, false, true);
        r.run(300);
        for (int i = 0; i < 5; i++)
            r.step(-1, true);
        r.run(300);
        r.forget();
        r.step(3);
        r.run(1800);
        expect(r.together(3), "RST realigns the bars after HOLD in Drift");
    }
}

int main() {
    Context context;
    contextSet(&context);
    random::init();
    testVoltages();
    testUnclocked();
    testEveryday();
    sweepRequests(false, false);
    sweepRequests(false, true);
    sweepRequests(true, false);
    sweepResets(false);
    sweepResets(true);
    contextSet(nullptr);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
