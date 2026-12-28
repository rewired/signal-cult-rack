// Exercise the real directory decoder and Rack modules in one process.
// No profile, audio device, user keychain or Ableton Link LAN session.
#include "../src/network.cpp"
#include "../src/plugin.cpp"
#include <cassert>
#include <limits>
#ifdef _WIN32
#include <filesystem>
#include <fstream>
#endif
#ifndef _WIN32
#include <fcntl.h>
#include <sys/resource.h>
#endif

namespace {
Module::ProcessArgs args{48000, 1.f / 48000, 0};

template <class F> void expect(F ready) {
    auto deadline = std::chrono::steady_clock::now() + 6s;
    while (!ready()) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(2ms);
    }
}
int hits(Receive& rx, int i, int v = 0) {
    int count = 0;
    bool last = false;
    for (int j = 0; j < int(args.sampleRate * .015); ++j) {
        rx.process(args);
        float y = rx.outputs[i].getVoltage(v);
        assert(y == 0 || y == 10);
        count += y && !last;
        last = y != 0;
    }
    return count;
}

void testDsp() {
    Send tx;
    Receive rx;
    auto& bank = *tx.bank;
    bank.online = true;
    rx.assign(tx.bank);
    const float values[] = {-INFINITY, NAN,      -1e35f, -12, -10.001f, -10, -5,    -.125f,
                            0,         1.f / 12, 5,      10,  10.001f,  12,  1e35f, INFINITY};
    for (int i = 0; i < lanes; ++i) {
        bank.configure(i, "Voltage", i % 2 ? Pitch : CV);
        rx.outputs[i].channels = 1;
        tx.inputs[i].channels = maxVoices;
        for (int v = 0; v < maxVoices; ++v)
            tx.inputs[i].setVoltage(values[v], v);
    }
    tx.process(args);
    rx.process(args);
    for (int i = 0; i < lanes; ++i)
        for (int v = 0; v < maxVoices; ++v) {
            float expected = std::isfinite(values[v]) ? std::clamp(values[v], -10.f, 10.f) : 0;
            assert(bank.signal[i].volts[v] == expected);
            assert(rx.outputs[i].getVoltage(v) == expected);
            bank.signal[i].volts[v] = values[v]; // independent last line of defense
            rx.process(args);
            assert(rx.outputs[i].getVoltage(v) == expected);
        }
    bank.configure(1, "Hits", Trigger);
    bank.configure(2, "Keys", Gate);
    tx.inputs[1].channels = 1;
    tx.inputs[1].setVoltage(0);
    tx.inputs[2].setVoltage(10);
    tx.process(args);
    rx.process(args);
    assert(rx.outputs[2].getVoltage() == 10);
    tx.inputs[1].channels = 2;
    tx.inputs[1].setVoltage(10, 1);
    tx.process(args);
    assert(hits(rx, 1, 1) == 1);
    tx.processBypass(args);
    rx.process(args);
    for (auto& out : rx.outputs) {
        assert(out.getChannels() == 1);
        for (int v = 0; v < maxVoices; ++v)
            assert(out.getVoltage(v) == 0);
    }
    tx.process(args);
    assert(hits(rx, 1, 1) == 0);
    assert(rx.outputs[2].getVoltage() == 10);
    bank.signal[1].events[0] += 9;
    rx.processBypass(args);
    for (auto& out : rx.outputs)
        assert(out.getVoltage() == 0);
    assert(hits(rx, 1) == 0);
    assert(rx.outputs[2].getVoltage() == 10);
    ++bank.signal[1].events[0];
    assert(hits(rx, 1) == 1);
}

void directory() {
    ::Engine a, b;
    RemoteState remote(b);
    Receive rx;
    for (auto& out : rx.outputs)
        out.channels = 1;
    auto publish = [&] {
        unsigned rev;
        auto raw = buildDirectoryJson(a, rev);
        auto* doc = json_loads(raw.c_str(), 0, nullptr);
        assert(doc && remote.applyDirectory(doc));
        json_decref(doc);
    };
    auto tx = a.addSend();
    auto id = tx->id;
    publish();
    auto route = remote.banks.at(id);
    rx.assign(route);
    rx.process(args);
    auto packet = [&](int i, int type, int width, unsigned value) {
        std::vector<uint8_t> data(21 + width * 4);
        data[1] = 1;
        assert(hexIdToBytes(id, data.data() + 2));
        data[18] = i;
        data[19] = type;
        data[20] = width;
        for (int v = 0; v < width; ++v)
            writeBe32(data.data() + 21 + v * 4, value);
        assert(remote.applySignalBatch(data));
    };
    for (float x : {12.f, -12.f, NAN, INFINITY, -INFINITY, 0.125f}) {
        uint32_t bits;
        memcpy(&bits, &x, sizeof(bits));
        for (int i : {0, 3}) {
            packet(i, i ? Pitch : CV, 16, bits);
            rx.process(args);
            for (int v = 0; v < 16; ++v) {
                float expected = std::isfinite(x) ? std::clamp(x, -10.f, 10.f) : 0.f;
                assert(route->signal[i].volts[v] == expected);
                assert(rx.outputs[i].getVoltage(v) == expected);
            }
        }
    }
    packet(2, Gate, 1, 4);
    assert(hits(rx, 2) == 1);
    packet(2, Gate, 0, 0);
    packet(2, Gate, 16, 4);
    assert(hits(rx, 2, 15) == 1);
    packet(2, Gate, 1, 3);
    rx.process(args);
    assert(rx.outputs[2].getVoltage() == 10);
    packet(1, Trigger, 1, 1);
    assert(hits(rx, 1) == 1);
    for (int scheduling = 0; scheduling < 3; ++scheduling) {
        a.removeSend(id);
        publish();
        if (scheduling)
            rx.process(args);
        if (!scheduling) {
            rx.setRoute(1, nullptr, 0);
            rx.setRoute(1, route, 1);
        }
        tx = a.addSend(id);
        publish();
        if (scheduling == 2)
            rx.process(args);
        packet(1, Trigger, 1, 2);
        assert(hits(rx, 1) == 2);
    }
    tx->configure(1, "Gate", Gate);
    publish();
    packet(1, Gate, 1, 4);
    assert(hits(rx, 1) == 1);
    for (int i = 0; i < 128; ++i) {
        a.removeSend(tx->id);
        tx = a.addSend();
        publish();
        assert(b.available().size() == 1 && b.sources.size() <= 2);
    }
    assert(!route->online && b.source(a.artistId, id, true) == route);
    std::vector<std::shared_ptr<Bank>> all{tx};
    for (int i = 1; i < 34; i++)
        all.push_back(a.addSend());
    publish();
    assert(remote.banks.size() == 32 && remote.banks.count(tx->id));
    assert(!all[32]->published && !all[33]->published);
    a.removeSend(tx->id);
    publish();
    assert(all[32]->published && !all[33]->published && remote.banks.count(all[32]->id));
}

void snapshots() {
    PolySignal jack;
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for (unsigned n = 1; n <= 50000; ++n) {
            jack.beginWrite();
            jack.type = int(n % 4);
            jack.events[0] = n;
            jack.activate(0, Trigger);
            jack.volts[0] = float(n % 10);
            jack.endWrite(1);
        }
        done = true;
    });
    SignalFrame frame;
    do {
        if (jack.read(frame) && frame.type >= 0) {
            assert(frame.generation[0] == frame.baseline[0] && frame.events[0] == frame.baseline[0]);
            assert(frame.type == int(frame.events[0] % 4) && frame.volts[0] == float(frame.events[0] % 10));
        }
    } while (!done);
    writer.join();
    // A subscriber starts at the current counter. A reactivated voice starts
    // at its own baseline even if the publisher never sampled the width drop.
    StreamState stream;
    assert(jack.read(frame));
    stream.subscribe(frame);
    assert(stream.consume(frame, 0) == 0);
    frame.events[0] += 3;
    assert(stream.consume(frame, 0) == 3);
    ++frame.generation[0];
    frame.baseline[0] = 90000;
    frame.events[0] = 90001;
    assert(stream.consume(frame, 0) == 1);
    frame.events[0] = UINT32_MAX;
    stream.subscribe(frame);
    frame.events[0] = 1;
    assert(stream.consume(frame, 0) == 2);
    TriggerActivity led;
    Bank b;
    frame = {};
    frame.width = 2;
    frame.events[1] = 7;
    assert(!led.update(&b.channels[0], frame));
    frame.width = 1;
    assert(!led.update(&b.channels[0], frame));
    ++frame.events[0];
    assert(led.update(&b.channels[0], frame));
    assert(!led.update(&b.channels[1], frame));
    Receive rx;
    std::atomic<bool> run{true};
    std::thread dspReader([&] {
        while (run)
            rx.process(args);
    });
    for (int i = 0; i < 2000; ++i) {
        auto bank = std::make_shared<Bank>();
        bank->online = true;
        rx.setRoute(0, bank, 0);
    }
    run = false;
    dspReader.join();
}

void sessions() {
    std::call_once(Session::loadOnce, [] {}); // never access personal settings
    auto leader = std::make_unique<Session>();
    auto id = bridge.artistId;
    auto mirror = std::make_unique<Session>();
    assert(leader->primary() && !mirror->primary() && bridge.artistId == id);
    leader->params[Session::GRID].setValue(0);
    mirror->params[Session::GRID].setValue(2);
    bridge.active = true;
    for (int i = 0; i < 32000; ++i) {
        bridge.position = int64_t(i) * 1000;
        leader->process(args);
        mirror->process(args);
        for (auto& output : leader->outputs) {
            float v = output.getVoltage();
            assert(std::isfinite(v) && v >= 0.f && v <= 10.f);
        }
    }
    assert(bridge.quantum == 1);
    for (int n = 0; n < 2; ++n) {
        leader->params[Session::RUN].setValue(1);
        leader->process(args);
        leader->params[Session::RUN].setValue(0);
        leader->process(args);
    }
    assert(bridge.commands == 0);
    bridge.submit(true, true);
    assert(bridge.commands.exchange(0) == (Transport::toggleBit | Transport::resetBit));
    mirror.reset();
    assert(bridge.active);
    mirror = std::make_unique<Session>();
    leader.reset();
    assert(mirror->primary() && bridge.active);
    bridge.active = false;
    mirror.reset();
    bridge.clear();
    puts("PASS SESSION ownership, transport range and command parity");
}

void localClock() {
    ::Engine e;
    auto startClock = [&] {
        e.active = true;
        e.clockThread = std::thread([&] { e.clockLoop(); });
    };
    e.quantum = 1;
    e.tempoSteps = 60;
    startClock();
    expect([&] { return e.bpm == 180; });
    e.submit(true, false);
    expect([&] { return e.position > 1350000; });
    e.submit(false, true);
    expect([&] { return e.position >= 0 && e.position < 100000; });
    auto before = e.stoppedResets.load();
    e.submit(true, true);
    expect([&] { return e.position == Transport::stopped && e.stoppedResets > before; });
    e.stop();
    e.tempoSteps = -1;
    startClock();
    expect([&] { return e.bpm == 179; });
    e.stop();
    puts("PASS local clock, simultaneous commands and tempo retention");
}

#ifdef _WIN32
// Rack Free on Windows accepts only one standalone process. Answer its Send
// through the same Link engine used in the plugin, in a disposable profile.
int rackPeer(const char* evidence) {
    namespace fs = std::filesystem;
    ::Engine engine;
    if (!loadSecuritySettings(engine, "SignalCultLink-security.json"))
        return 1;
    auto tx = engine.addSend();
    engine.request(true);
    const auto deadline = std::chrono::steady_clock::now() + 160s;
    const auto report = fs::path(evidence);
    bool replied = false;
    while (std::chrono::steady_clock::now() < deadline) {
        if (!replied) {
            for (const auto& bank : engine.available()) {
                if (bank->signal[0].volts[0].load() != 3.75f)
                    continue;
                tx->signal[0].volts[0] = -2.25f;
                std::ofstream(report / "B" / "passed.txt") << "Link peer received +3.75 V and sent -2.25 V";
                replied = true;
                break;
            }
        }
        if (replied && fs::exists(report / "A" / "passed.txt")) {
            engine.request(false);
            return 0;
        }
        std::this_thread::sleep_for(10ms);
    }
    std::fprintf(stderr, "Rack peer timed out (replied=%d)\n", int(replied));
    return 1;
}
#endif

void loopback() {
    ::Engine a, b;
    auto key = crypto::generateRoomKey();
    assert(a.setSessionKey(key) && b.setSessionKey(key));
    auto tx = a.addSend();
    auto rx = b.source(a.artistId, tx->id, true);
    tx->signal[0].volts[0] = 12.f;
    tx->signal[3].volts[0] = -12.f;
    a.request(true);
    b.request(true);
    expect([&] { return rx->online && rx->signal[0].volts[0] == 10.f && rx->signal[3].volts[0] == -10.f; });
    a.quantum = 1;
    a.tempoRequest = 180;
    expect([&] { return a.bpm == 180; });
    a.submit(true, false);
    expect([&] { return a.position >= 0; });
    auto resets = a.stoppedResets.load();
    expect([&] { return a.position > 1350000; });
    a.submit(false, true);
    expect([&] { return a.position >= 0 && a.position < 100000; });
    a.submit(true, false);
    expect([&] { return a.position == Transport::stopped; });
    a.submit(false, true);
    expect([&] { return a.stoppedResets > resets; });
    a.request(false);
    expect([&] { return !a.busy && !rx->online; });
    a.request(true);
    expect([&] { return rx->online && a.bpm == 180; });
    for (int i = 0; i < 10; ++i)
        a.restartIfConnected();
    a.request(false);
    b.request(false);
    expect([&] { return !a.busy && !b.busy; });
    assert(!a.active && !b.active && !a.listeningPort && !b.listeningPort);
    puts("PASS loopback compatibility, reconnect, tempo, reset and shutdown");
}

void sockets() {
    assert(!nonblockingSocket(INVALID_SOCKET));
#ifndef _WIN32
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    SocketHandle a(pair[0]), b(pair[1]);
    assert(nonblockingSocket(a.s));
    rlimit limit{};
    assert(getrlimit(RLIMIT_NOFILE, &limit) == 0);
    auto soft = limit;
    if (limit.rlim_cur <= FD_SETSIZE && limit.rlim_max > FD_SETSIZE) {
        soft.rlim_cur = FD_SETSIZE + 1;
        setrlimit(RLIMIT_NOFILE, &soft);
    }
    SocketHandle high(fcntl(a.s, F_DUPFD, FD_SETSIZE));
    if (high.valid()) {
        assert(waitSocket(high.s, false, std::chrono::steady_clock::now() + 2ms) == 0);
        assert(send(b.s, "X", 1, sendFlags) == 1);
        assert(waitSocket(high.s, false, std::chrono::steady_clock::now() + 1s) == 1);
        puts("PASS high POSIX descriptor");
    } else
        puts("SKIP high descriptor (host limit)");
    if (soft.rlim_cur != limit.rlim_cur)
        assert(setrlimit(RLIMIT_NOFILE, &limit) == 0);
#endif
}
} // namespace
int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
#ifdef _WIN32
    if (argc == 3 && std::strcmp(argv[1], "--rack-peer") == 0)
        return rackPeer(argv[2]);
#endif
    if (argc > 1) {
        if (argc != 2 || std::strcmp(argv[1], "--loopback") != 0) return 2;
        loopback();
        return 0;
    }
    rack::random::init();
    for (float sr : {44100.f, 48000.f, 88200.f, 96000.f, 192000.f}) {
        args = {sr, 1.f / sr, 0};
        testDsp();
        directory();
        std::printf("PASS %.0f Hz: 128 voltages, bypass, events, reconnect, registry and capacity\n", sr);
    }
    snapshots();
    puts("PASS coherent snapshots, LED and concurrent rerouting");
    sessions();
    sockets();
    localClock();
}
