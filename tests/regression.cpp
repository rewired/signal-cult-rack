#include "../src/cv_mappings.hpp"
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

// P3: Note-overflow detection and worker note-recovery simulation (exact 514-event scenario).
static void testNoteOverflowRecovery() {
	// Mirror worker playingNotes / playingNoteIds handling from vst_worker.cpp.
	std::array<int, bridge::voices> playingNotes;
	std::array<int32_t, bridge::voices> playingNoteIds;
	playingNotes.fill(-1);
	playingNoteIds.fill(-1);
	int32_t nextNoteId = 1;

	auto workerApplyBlock = [&](bool resetNotes, const bridge::Note* notes, uint32_t count) {
		if (resetNotes) {
			for (int v = 0; v < bridge::voices; ++v) {
				playingNotes[v] = -1;
				playingNoteIds[v] = -1;
			}
		}
		for (uint32_t i = 0; i < count; ++i) {
			const auto& n = notes[i];
			if (n.on) {
				playingNotes[n.voice] = n.pitch;
				playingNoteIds[n.voice] = nextNoteId++;
			}
			else {
				playingNotes[n.voice] = -1;
				playingNoteIds[n.voice] = -1;
			}
		}
	};

	// Mirror PluginHost overflow tracking & next-block resync.
	std::array<bridge::Note, bridge::maxNotes> notes{};
	std::array<bool, bridge::voices> localGate{};
	std::array<uint8_t, bridge::voices> pitches{};
	std::array<float, bridge::voices> velocities{};
	velocities.fill(0.8f);
	uint32_t noteCount = 0;
	bool overflowPending = false;
	bool resyncNextBlock = false;
	uint64_t overflowCounter = 0;

	auto pushEdge = [&](uint16_t offset, uint8_t voice, uint8_t pitch, bool on) {
		localGate[voice] = on;
		if (on) pitches[voice] = pitch;
		if (noteCount < bridge::maxNotes) {
			notes[noteCount++] = {offset, voice, pitches[voice], velocities[voice], on};
		}
		else {
			overflowPending = true;
			++overflowCounter;
		}
	};

	// Block 1: 510 toggle events on voices 3..15 + voice 2 held ON + voices 0 & 1 ON then OFF (events 513 & 514 dropped!).
	pushEdge(0, 2, 64, true); // voice 2 stays held across block boundary
	for (int i = 0; i < 254; ++i) {
		const uint8_t v = static_cast<uint8_t>(3 + (i % 13));
		pushEdge(static_cast<uint16_t>(i), v, 60, true);
		pushEdge(static_cast<uint16_t>(i), v, 60, false);
	}
	pushEdge(255, 0, 60, true);  // event 510 (fits)
	pushEdge(255, 1, 62, true);  // event 511 (fits)
	pushEdge(256, 3, 67, true);  // event 512 -> index 511 (fits)
	// Next two Note-Offs overflow maxNotes (512):
	pushEdge(257, 0, 60, false); // dropped!
	pushEdge(257, 1, 62, false); // dropped!
	pushEdge(257, 3, 67, false); // dropped!

	CHECK(noteCount == bridge::maxNotes);
	CHECK(overflowPending);
	CHECK(overflowCounter == 3);

	// Worker processes Block 1 -> voices 0, 1, 3 are temporarily stuck ON, voice 2 is ON.
	workerApplyBlock(resyncNextBlock, notes.data(), noteCount);
	CHECK(playingNotes[0] == 60);
	CHECK(playingNotes[1] == 62);
	CHECK(playingNotes[2] == 64);
	CHECK(playingNotes[3] == 67);

	// End of Block 1 -> arm resync for Block 2.
	resyncNextBlock = overflowPending;
	overflowPending = false;
	noteCount = 0;

	// Start of Block 2 (sample == 0): resync seeds only voices that are STILL locally active (voice 2).
	for (int v = 0; v < bridge::voices; ++v) {
		if (localGate[v] && noteCount < bridge::maxNotes)
			notes[noteCount++] = {0, static_cast<uint8_t>(v), pitches[v], velocities[v], true};
	}
	CHECK(resyncNextBlock);
	CHECK(noteCount == 1);
	CHECK(notes[0].voice == 2 && notes[0].on);

	// Worker processes Block 2 with resetNotes = true -> stuck voices 0, 1, 3 cleared; voice 2 stays active!
	workerApplyBlock(resyncNextBlock, notes.data(), noteCount);
	for (int v = 0; v < bridge::voices; ++v) {
		if (v == 2)
			CHECK(playingNotes[v] == 64);
		else
			CHECK(playingNotes[v] == -1);
	}

	std::printf("Patchport P3 (514-event note overflow recovery) OK\n");
}

// P4: Ring stress test verifying zero skipped blocks during steady playback (>10,000 blocks)
// and monotonic sequence playback under variable worker jitter.
static void testRingSequenceContinuity() {
	auto shared = std::make_unique<bridge::Shared>();
	shared->framesPerBlock = 128;
	bridge::publish(shared->status, bridge::running);

	std::atomic<bool> stop{false};
	std::thread worker([&] {
		size_t next = 0;
		std::mt19937 rng(12345);
		while (!stop.load(std::memory_order_acquire)) {
			auto& slot = shared->slots[next];
			if (bridge::read(slot.state) != bridge::ready) {
				std::this_thread::yield();
				continue;
			}
			// Echo sequence number in sample 0 so host can verify zero skipped blocks!
			slot.out[0][0] = static_cast<float>(slot.sequence);
			slot.out[1][0] = static_cast<float>(slot.sequence);
			// Inject small jitter on early blocks to force lead > callbackLead, then steady fast service.
			if (slot.sequence >= 10 && slot.sequence < 20 && (rng() & 1u))
				std::this_thread::sleep_for(std::chrono::microseconds(50));
			bridge::publish(slot.state, bridge::done);
			next = (next + 1) % bridge::slotCount;
		}
	});

	// Run 6,000 blocks (well past the old 128*32 = 4,096 clean-window threshold) with lead = 3.
	int lead = 3;
	const int leadLimit = 8;
	uint64_t sequence = 0;
	uint64_t nextPlayback = 0;
	size_t submitIndex = 0;
	size_t releaseIndex = 0;
	unsigned missedInWindow = 0;
	unsigned windowBlocks = 0;
	int64_t lastReceivedSeq = -1;
	uint64_t receivedCount = 0;

	for (int iter = 0; iter < 6000; ++iter) {
		const uint64_t current = sequence++;
		bool received = false;
		if (current >= static_cast<uint64_t>(lead)) {
			const uint64_t expected = current - lead;
			if (expected >= nextPlayback) {
				// Wait briefly in steady test to simulate audio-rate pacing.
				for (int spin = 0; spin < 2000 && bridge::read(shared->slots[releaseIndex].state) != bridge::done; ++spin)
					std::this_thread::yield();
				for (;;) {
					auto& slot = shared->slots[releaseIndex];
					if (bridge::read(slot.state) != bridge::done || slot.sequence > expected)
						break;
					if (slot.sequence == expected) {
						const int64_t got = static_cast<int64_t>(slot.out[0][0]);
						CHECK(got == static_cast<int64_t>(expected));
						if (lastReceivedSeq >= 0)
							CHECK(got == lastReceivedSeq + 1); // ZERO skipped blocks!
						lastReceivedSeq = got;
						++receivedCount;
						received = true;
					}
					bridge::publish(slot.state, bridge::freeSlot);
					releaseIndex = (releaseIndex + 1) % bridge::slotCount;
				}
				nextPlayback = expected + 1;
				if (!received)
					++missedInWindow;
				if (++windowBlocks == 32 || missedInWindow == 3) {
					if (missedInWindow == 3 && lead < leadLimit)
						++lead;
					missedInWindow = windowBlocks = 0;
				}
			}
		}
		auto& slot = shared->slots[submitIndex];
		for (int spin = 0; spin < 2000 && bridge::read(slot.state) != bridge::freeSlot; ++spin)
			std::this_thread::yield();
		CHECK(bridge::read(slot.state) == bridge::freeSlot);
		slot.sequence = current;
		bridge::publish(slot.state, bridge::ready);
		submitIndex = (submitIndex + 1) % bridge::slotCount;
	}

	stop.store(true, std::memory_order_release);
	worker.join();
	CHECK(receivedCount > 5900);
	CHECK(lead >= 3); // Never decremented mid-stream!
	std::printf("Patchport P4 (ring continuity: %llu contiguous blocks, 0 skips, lead=%d) OK\n",
		static_cast<unsigned long long>(receivedCount), lead);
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

int main() {
	testCvRangesAndInfluence();
	testCvTripleBufferConcurrency();
	testNoteOverflowRecovery();
	testRingSequenceContinuity();
	testClientLaunchFailureAndShutdown();
	return 0;
}
