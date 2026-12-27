#include <engine/Engine.hpp>
#include <context.hpp>
#undef PRIVATE
#include "../src/plugin.cpp"
#include "../src/worker_processing.hpp"
#include "../src/worker_messages.hpp"
#include "../src/bridge_client.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <thread>
#include <vector>

static void checkCondition(bool passed, const char* expr, const char* path, int line) {
	if (passed)
		return;
	std::fprintf(stderr, "%s:%d: patchport regression check failed: %s\n", path, line, expr);
	std::exit(EXIT_FAILURE);
}

#define CHECK(expr) checkCondition(bool(expr), #expr, __FILE__, __LINE__)

static const std::string kClassId = "0123456789ABCDEF0123456789ABCDEF";

// P2: Verify all 3 CV ranges (unipolar10, bipolar5, unipolar5) and both Influence polarities
// match exactly between UI (CvMapping::value) and Audio (CvMappings::collect).
static void testCvRangesAndInfluence() {
	using namespace patchport;
	const float testVolts[] = {-6.f, -5.f, -2.5f, 0.f, 1.25f, 2.5f, 5.f, 7.5f, 10.f, 12.f};
	const CvRange ranges[] = {CvRange::unipolar10, CvRange::bipolar5, CvRange::unipolar5};
	const float depths[] = {-1.f, -0.5f, 0.f, 0.5f, 1.f};

	// Explicit regression check for P2 (0..5 V direct CV).
	{
		CvMappings<6> maps;
		CvMapping m{kClassId, 7, CvRange::unipolar5, "Cutoff", false, 0.5f, 0.f};
		maps.assign(0, m);

		const std::pair<float, float> expected[] = {{0.f, 0.f}, {2.5f, 0.5f}, {5.f, 1.f}};
		for (auto [v, ref] : expected) {
			bridge::Slot slot{};
			slot.controlCount = 0;
			maps.collect(slot, kClassId, [v](size_t i, float& out) {
				if (i == 0) { out = v; return true; }
				return false;
			});
			CHECK(slot.controlCount == 1);
			CHECK(slot.controls[0].id == 7u);
			CHECK(std::fabs(m.value(v) - ref) < 1e-6f);
			CHECK(std::fabs(slot.controls[0].value - ref) < 1e-6f);
		}
	}

	// Exhaustive sweep of all ranges, direct & modulated modes, positive & negative Influence.
	CvMappings<6> maps;
	for (CvRange range : ranges) {
		for (bool modulated : {false, true}) {
			for (float base : {0.f, 0.35f, 0.5f, 0.85f, 1.f}) {
				for (float depth : depths) {
					CvMapping m{kClassId, 42, range, "Param", modulated, base, depth};
					maps.assign(0, m);
					for (float v : testVolts) {
						bridge::Slot slot{};
						slot.controlCount = 0;
						maps.collect(slot, kClassId, [v](size_t i, float& out) {
							if (i == 0) { out = v; return true; }
							return false;
						});
						CHECK(slot.controlCount == 1);
						const float uiVal = m.value(v);
						const float audioVal = slot.controls[0].value;
						CHECK(std::fabs(uiVal - audioVal) < 1e-6f);
					}
				}
			}
		}
	}
	std::printf("Patchport P2 (all CV ranges & Influence polarities UI == Audio) OK\n");
}

// P1: Wait-free Triple-Buffer multi-threaded concurrency & consistency stress test.
static void testCvTripleBufferConcurrency() {
	using namespace patchport;
	CvMappings<6> maps;
	std::atomic<bool> stop{false};
	std::atomic<uint64_t> reads{0};

	std::thread writer([&] {
		for (uint32_t iter = 1; iter <= 150000; ++iter) {
			// Encode a correlated invariant across parameter, base, and depth for slot 0.
			const float base = float(iter % 100) / 100.f;
			const float depth = float((int(iter % 201) - 100)) / 100.f;
			CvMapping m{kClassId, iter, CvRange::unipolar5, "Stress", true, base, depth};
			maps.assign(0, m);
		}
		stop.store(true, std::memory_order_release);
	});

	while (!stop.load(std::memory_order_acquire) || reads.load(std::memory_order_relaxed) < 1000) {
		bridge::Slot slot{};
		slot.controlCount = 0;
		maps.collect(slot, kClassId, [](size_t i, float& out) {
			if (i == 0) { out = 2.5f; return true; } // normalized = 0.5
			return false;
		});
		if (slot.controlCount == 1) {
			const uint32_t k = slot.controls[0].id;
			const float expectedBase = float(k % 100) / 100.f;
			const float expectedDepth = float((int(k % 201) - 100)) / 100.f;
			const float expected = rack::math::clamp(expectedBase + expectedDepth * 0.5f, 0.f, 1.f);
			CHECK(std::fabs(slot.controls[0].value - expected) < 1e-5f);
			reads.fetch_add(1, std::memory_order_relaxed);
		}
	}
	writer.join();
	CHECK(reads.load() > 0);
	std::printf("Patchport P1 (Triple-Buffer concurrency stress, %llu verified reads) OK\n",
		static_cast<unsigned long long>(reads.load()));
}

// The child supplies a live process handle and a real shared mapping. Tests
// drive processing explicitly to control deadlines without scheduler jitter.
static std::string executable;
namespace bridge {
struct ClientFixture {
	static Shared& start(Client& client, int frames, bool echo = false) {
		CHECK(client.open(executable, echo ? "echo" : "test", 48000., frames));
		CHECK(WaitForSingleObject(client.stateResponse, 5000) == WAIT_OBJECT_0);
		CHECK(read(client.shared->status) == running);
		return *client.shared;
	}
	static void awaitRequest(Client& client) {
		CHECK(WaitForSingleObject(client.stateRequest, 5000) == WAIT_OBJECT_0);
		CHECK(read(client.shared->state.capture) == capturePending);
	}
	static void respond(Client& client) {
		publish(client.shared->state.capture, captureComplete);
		CHECK(SetEvent(client.stateResponse));
	}
	static const char* stalledAt(Client& client, DWORD now) {
		return client.stalled(now);
	}
	static Shared& memory(Client& client) { return *client.shared; }
	static void stop(Client& client) {
		CHECK(SetEvent(client.shutdown));
		CHECK(WaitForSingleObject(client.process, 5000) == WAIT_OBJECT_0);
	}
	static inline HANDLE observed = nullptr;
	static BOOL WINAPI reject(PHANDLE, HANDLE process, WAITORTIMERCALLBACK, PVOID, ULONG, ULONG) {
		CHECK(DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &observed,
			SYNCHRONIZE, FALSE, 0));
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return FALSE;
	}
	static void registrationFailure() {
		Client client;
		CHECK(!client.openWithMonitor(executable, "test", 48000., 128, {}, reject));
		CHECK(observed && WaitForSingleObject(observed, 2000) == WAIT_OBJECT_0);
		CloseHandle(observed);
		CHECK(client.status().find("Could not monitor worker process") == 0);
		CHECK(!client.processAlive.load() && !client.shared && !client.process && !client.job && !client.processWait);
		start(client, 128);
		client.close();
		CHECK(!client.processAlive.load() && !client.processWait);
	}
};
}

struct Echo {
	void process(bridge::Slot& slot) {
		for (int ch=0; ch<2; ++ch)
			std::fill_n(slot.out[ch],128,float(slot.sequence+1));
	}
};

static int child(const char* name, const char* event, bool echo) {
	const auto open = [&](const char* suffix, DWORD access) {
		return OpenEventA(access, FALSE, (std::string(event) + suffix).c_str());
	};
	HANDLE mapping = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name);
	HANDLE ready = open("-state-response", EVENT_MODIFY_STATE);
	HANDLE shutdown = open("-shutdown", SYNCHRONIZE);
	if (!mapping || !ready || !shutdown) return 2;
	auto* shared = static_cast<bridge::Shared*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0));
	if (!shared) return 3;
	if (echo) bridge::publish(shared->workerSleeping, 1);
	bridge::publish(shared->status, bridge::running);
	SetEvent(ready);
	// In echo mode the parent submits one block at a time and waits for done.
	HANDLE wake = open("", SYNCHRONIZE);
	HANDLE handles[] = {shutdown, wake};
	worker::ProcessingGate gate(*shared);
	Echo processor;
	DWORD result;
	size_t next = 0;
	while ((result = WaitForMultipleObjects(echo ? 2 : 1, handles, FALSE, 30000)) == WAIT_OBJECT_0 + 1) {
		auto& slot = shared->slots[next];
		if (bridge::read(slot.state) == bridge::ready) {
			gate.render(slot, processor);
			next = (next + 1) % bridge::slotCount;
		}
	}
	CloseHandle(wake);
	UnmapViewOfFile(shared);
	CloseHandle(mapping);
	CloseHandle(ready);
	CloseHandle(shutdown);
	return result == WAIT_OBJECT_0 ? 0 : 4;
}

struct Events {
	std::vector<Steinberg::Vst::Event> list;
	void addEvent(const Steinberg::Vst::Event& e) { list.push_back(e); }
};

static void testNoteOverflowRecovery() {
	using Event = Steinberg::Vst::Event;
	PluginLoad load;
	auto& shared = bridge::ClientFixture::start(load.client, 512);
	PluginHost host;
	host.audioLoad = &load;
	load.finished.store(true);
	auto& gates = host.inputs[PluginHost::GATE_INPUT];
	gates.channels = 16;
	auto& velocity = host.inputs[PluginHost::VELOCITY_INPUT];
	velocity.channels = 1;
	velocity.setVoltage(7.f);
	int64_t frame = 0;
	auto tick = [&] { host.processAudio({48000.f, 1.f/48000.f, frame++}, true); };
	// Establish the session generation and prime the gate detectors low.
	for (int i=0; i<128; ++i) tick();
	CHECK(!host.useWorker && host.activeBlockFrames == 512);
	for (int i=0; i<512; ++i) tick();
	CHECK(host.useWorker && bridge::read(shared.slots[0].state)==bridge::ready);
	bridge::publish(shared.slots[0].state, bridge::done);
	// 510 transitions + one held voice + two short notes = 515 events.
	for (int i=0; i<512; ++i) {
		for (int v=0; v<15; ++v)
			gates.setVoltage((i>=1 && i<=34 && (i&1)) || (i==35 && v<2) ? 10.f : 0.f, v);
		gates.setVoltage(i>=1 ? 10.f : 0.f, 15);
		tick();
	}
	auto& full = shared.slots[1];
	CHECK(bridge::read(full.state)==bridge::ready && full.noteCount==512);
	CHECK(host.noteOverflowCount.load()==3 && host.resyncNotesNextBlock);
	worker::NoteEvents notes;
	Events events;
	notes.append(full, 512, 0, events);
	CHECK(events.list.size()==512);
	const auto heldId = events.list[15].noteOn.noteId;
	const auto stuckId = events.list.back().noteOn.noteId;
	bridge::publish(full.state, bridge::done);
	velocity.setVoltage(2.f);
	for (int i=0; i<512; ++i) tick();
	auto& recovery = shared.slots[2];
	CHECK(bridge::read(recovery.state)==bridge::ready && recovery.resetNotes && recovery.noteCount==1);
	CHECK(recovery.notes[0].voice==15 && !host.resyncNotesNextBlock);
	events.list.clear();
	notes.append(recovery, 512, 0, events);
	CHECK(events.list.size()==3);
	CHECK(events.list[0].type==Event::kNoteOffEvent && events.list[0].noteOff.noteId==stuckId);
	CHECK(events.list[1].type==Event::kNoteOffEvent && events.list[1].noteOff.noteId==heldId);
	const auto& resumed = events.list[2];
	CHECK(resumed.type==Event::kNoteOnEvent && resumed.sampleOffset==0);
	CHECK(std::abs(resumed.noteOn.velocity-.7f)<1e-6f && resumed.noteOn.noteId!=heldId);
	bridge::publish(recovery.state, bridge::done);
	gates.setVoltage(0.f,15);
	for (int i=0; i<512; ++i) tick();
	auto& release = shared.slots[3];
	CHECK(!release.resetNotes && release.noteCount==1);
	const auto resumedId = resumed.noteOn.noteId;
	events.list.clear();
	notes.append(release, 512, 0, events);
	CHECK(events.list.size()==1 && events.list[0].type==Event::kNoteOffEvent);
	CHECK(events.list[0].noteOff.noteId==resumedId);
	host.audioLoad = nullptr;
	puts("P3 PluginHost -> Client -> VST3 events: 515 edges, reset, held velocity and release OK");
}

struct Stream : Echo {
	bridge::Client client;
	bridge::Shared& shared;
	explicit Stream(bool echo=false) : shared(bridge::ClientFixture::start(client, 128, echo)) {}
	worker::ProcessingGate gate{shared};
	bridge::AudioPlayback output{};
	float input[2][bridge::blockSize]{};
	uint64_t generation = 0;

	bool transfer() {
		auto result = client.transfer(input,output,nullptr,0,generation,true,48000.,{},128,128,
			[](bridge::Slot&,std::string_view){});
		CHECK(result.submitted && result.running);
		generation = result.generation;
		return result.output;
	}
	void render(uint64_t index) {
		auto& slot = shared.slots[index % bridge::slotCount];
		CHECK(bridge::read(slot.state)==bridge::ready && slot.sequence==index);
		gate.render(slot,*this);
	}
};

template<class Predicate>
static void waitUntil(Predicate ready) {
	const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
	while (!ready()) {
		CHECK(std::chrono::steady_clock::now()<deadline);
		std::this_thread::yield();
	}
}

static void testRingSequenceContinuity() {
	Stream stream(true);
	for (int i=0; i<6000; ++i) {
		CHECK(stream.transfer()==(i>=3));
		if (i>=3) CHECK(stream.output.out[0][127]==float(i-2));
		auto& slot = stream.shared.slots[i % bridge::slotCount];
		waitUntil([&]{return bridge::read(slot.state)==bridge::done;});
	}
	CHECK(stream.client.status().find("0 late blocks")!=std::string::npos);
	puts("P4 Client::transfer: 5997 contiguous output blocks OK");
}

static void testCapture(bool missDeadline) {
	Stream stream;
	for (int i=0; i<8; ++i) {
		stream.transfer();
		stream.render(i);
	}
	CHECK(stream.transfer());
	std::atomic<bool> saving{false}, release{false};
	bridge::PluginState saved;
	std::thread request([&]{CHECK(stream.client.captureState(saved));});
	std::thread capture([&] {
		bridge::ClientFixture::awaitRequest(stream.client);
		CHECK(stream.gate.capture([&] {
			saving.store(true);
			waitUntil([&]{return release.load();});
			stream.shared.state.bytes[0] = 42;
			stream.shared.state.componentSize = 1;
			return true;
		}));
		bridge::ClientFixture::respond(stream.client);
	});
	waitUntil([&]{return saving.load();});
	std::thread audio([&]{stream.render(8);});
	waitUntil([&]{return bridge::read(stream.shared.captureWaitEvents)==1;});
	std::this_thread::sleep_for(std::chrono::milliseconds(1));
	CHECK(stream.transfer()); // block 6
	CHECK(stream.transfer()); // block 7
	if (missDeadline) CHECK(!stream.transfer()); // 8 missed
	release.store(true);
	capture.join();
	request.join();
	CHECK(saved.component.size()==1 && saved.component[0]==42);
	audio.join();
	CHECK(bridge::read(stream.shared.lastStateCaptureUs)>0);
	CHECK(bridge::read(stream.shared.lastAudioWaitUs)>0);
	CHECK(stream.client.captureDiagnostics().find("Audio waits: 1")!=std::string::npos);
	stream.render(9);
	stream.render(10);
	CHECK(stream.transfer());
	for (int ch=0; ch<2; ++ch) {
		for (int i=0; i<128; ++i) {
			float expected = missDeadline ? 10.f*std::min(i+1,32)/32.f : 9.f;
			CHECK(stream.output.out[ch][i]==expected);
		}
	}
	CHECK(stream.transfer());
	CHECK(stream.output.out[0][0]==(missDeadline ? 11.f : 10.f));
	CHECK(!stream.gate.capture([]()->bool { throw 1; }));
	CHECK(stream.gate.capture([]{return true;}));
	puts(missDeadline ? "P5 missed deadline: client fade only OK" : "P5 buffered capture: unchanged audio OK");
}

// P6: Client failed launch & clean shutdown without leaking handles or leaving live state.
static void testClientLaunchFailureAndShutdown() {
	bridge::Client client;
	CHECK(!client.canOpenEditor());
	const bool opened = client.open("Z:\\nonexistent\\vst-worker.exe", "Z:\\nonexistent\\plugin.vst3", 48000., 128);
	CHECK(!opened);
	CHECK(!client.canOpenEditor());
	bridge::AudioPlayback playback{};
	float in[2][bridge::blockSize]{};
	bridge::Transport transport{};
	const auto xfer = client.transfer(in, playback, nullptr, 0, 0, false, 48000., transport, 128, 128,
		[](bridge::Slot&, std::string_view) {});
	CHECK(!xfer.running);
	CHECK(!xfer.submitted);
	client.close();
	CHECK(!client.canOpenEditor());
	std::printf("Patchport P6 (failed launch & clean shutdown) OK\n");
}

static void testEditorPump() {
	MSG msg;
	PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
	HANDLE request = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	CHECK(request);
	for (int i = 0; i < 80; ++i)
		CHECK(PostThreadMessageW(GetCurrentThreadId(), WM_APP, 0, 0));
	CHECK(worker::pumpMessages());
	CHECK(PeekMessageW(&msg, nullptr, WM_APP, WM_APP, PM_NOREMOVE));
	CHECK(worker::waitForEvents(1, &request, 0) == WAIT_OBJECT_0 + 1);
	CHECK(SetEvent(request));
	CHECK(worker::waitForEvents(1, &request, 0) == WAIT_OBJECT_0);
	while (PeekMessageW(&msg, nullptr, WM_APP, WM_APP, PM_REMOVE)) {}
	CloseHandle(request);
	puts("P7/P8 queued editor messages and state request fairness OK");
}

static void testWorkerHealth() {
	using namespace bridge;
	Stream stream;
	auto stalled = [&](DWORD now) { return ClientFixture::stalledAt(stream.client, now); };
	CHECK(!stalled(10) && !stalled(5000));
	CHECK(!stream.transfer());
	CHECK(!stalled(5100) && !stalled(7099));
	CHECK(stalled(7100));
	stream.transfer();
	stream.render(0);
	CHECK(!stalled(7200));
	stream.render(1);
	CHECK(!stalled(10000));
	publish(stream.shared.mainPhase, openingEditor);
	publish(stream.shared.mainTick, -1000);
	CHECK(!stalled(900));
	CHECK(std::string(stalled(1000)) == "Editor open stalled");
	publish(stream.shared.mainPhase, saving);
	CHECK(std::string(stalled(1000)) == "Worker save stalled");
	publish(stream.shared.mainTick, 1000);
	CHECK(!stalled(1001));
	puts("P9 idle, blocked editor, capture, audio progress and tick wrap OK");
}

static void testLateResponseAndRestart() {
	using namespace bridge;
	Stream stream;
	auto& client = stream.client;
	auto& state = stream.shared.state;
	PluginState saved{kClassId, {17}, {19}};
	CHECK(!client.captureState(saved));
	ClientFixture::awaitRequest(client);
	CHECK(client.status(true, "old warning") == "Worker save timed out");
	const auto start = GetTickCount64();
	CHECK(!client.captureState(saved));
	CHECK(GetTickCount64() - start < 500 && saved.component[0] == 17);
	state.componentSize = 1;
	state.bytes[0] = 33;
	ClientFixture::respond(client);
	std::thread responder([&] {
		ClientFixture::awaitRequest(client);
		state.bytes[0] = 55;
		std::memcpy(state.classId, kClassId.c_str(), kClassId.size() + 1);
		ClientFixture::respond(client);
	});
	CHECK(client.captureState(saved));
	responder.join();
	CHECK(saved.component.size() == 1 && saved.component[0] == 55);
	stream.transfer();
	ClientFixture::stop(client);
	CHECK(client.status(true, "old warning") == "Worker stopped");
	CHECK(client.open(executable, "test", 48000., 128, saved));
	waitUntil([&]{return client.canOpenEditor();});
	auto& restarted = ClientFixture::memory(client);
	CHECK(restarted.state.componentSize == 1 && restarted.state.bytes[0] == 55);
	bridge::Note stale{0, 0, 60, .75f, true};
	const auto result = client.transfer(stream.input, stream.output, &stale, 1, stream.generation,
		true, 48000., {}, 128, 128, [](bridge::Slot&, std::string_view){});
	CHECK(result.submitted && !result.output && result.generation != stream.generation);
	CHECK(restarted.slots[0].resetNotes && restarted.slots[0].noteCount == 0);
	puts("P10-P12 pending save, late response, stopped status and new session OK");
}

static void testBypassChannels() {
	PluginHost host;
	int64_t frame = 0;
	for (int mask = 0; mask < 4; ++mask) {
		auto& l = host.inputs[PluginHost::LEFT_INPUT];
		auto& r = host.inputs[PluginHost::RIGHT_INPUT];
		l.channels = mask & 1;
		r.channels = (mask >> 1) & 1;
		l.setVoltage(l.channels ? 2.f : 0.f);
		r.setVoltage(r.channels ? -3.f : 0.f);
		host.processBypass({48000.f, 1.f / 48000.f, frame++});
		CHECK(host.outputs[PluginHost::LEFT_OUTPUT].getVoltage() == l.getVoltage());
		CHECK(host.outputs[PluginHost::RIGHT_OUTPUT].getVoltage() == r.getVoltage());
		host.processAudio({48000.f, 1.f / 48000.f, frame++}, true);
		CHECK(host.outputs[PluginHost::RIGHT_OUTPUT].getVoltage() == (r.channels ? -3.f : l.getVoltage()));
	}
	puts("Bypass channel isolation and normal mono routing OK");
}

static void testColdStart() {
	Stream stream;
	for (int i = 0; i < 5; ++i)
		CHECK(!stream.transfer());
	for (int i = 0; i < 5; ++i)
		stream.render(i);
	CHECK(stream.transfer() && stream.output.out[0][127] == 1.f);
	CHECK(stream.transfer() && stream.output.out[0][127] == 2.f);
	Stream blocked;
	for (int i = 0; i < bridge::maximumLead + 1; ++i)
		CHECK(!blocked.transfer());
	CHECK(blocked.client.status().find(" / 0 late blocks") == std::string::npos);
	puts("P13 cold start retains attacks and respects lead limit OK");
}

int main(int argc, char** argv) {
	if (argc==5) return child(argv[1],argv[2],std::string(argv[3])=="echo");
	executable=std::filesystem::absolute(argv[0]).u8string();
	rack::random::init();
	rack::Context context;
	context.engine=new rack::engine::Engine;
	rack::contextSet(&context);
	testCvRangesAndInfluence();
	testCvTripleBufferConcurrency();
	testNoteOverflowRecovery();
	testRingSequenceContinuity();
	testCapture(false);
	testCapture(true);
	testClientLaunchFailureAndShutdown();
	testEditorPump();
	testWorkerHealth();
	testLateResponseAndRestart();
	testBypassChannels();
	testColdStart();
	bridge::ClientFixture::registrationFailure();
	puts("P6 registration failure after process launch, cleanup and retry OK");
	rack::contextSet(nullptr);
	return 0;
}
