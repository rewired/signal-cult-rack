// Build with C++17, the Rack SDK, Shared Kit and libRack. Run with the
// matching Rack runtime on the library path for its PFFFT implementation.
#include <rack.hpp>
#include <cassert>
#include <iostream>
using namespace rack;
#include "../src/style.hpp"
#include "../src/shader_rite_audio.hpp"

int main() {
	using namespace video;
	auto history = std::make_unique<RiteHistory>();
	RiteSample msg;
	msg.source = 12;
	RiteAnalysis data;
	constexpr int rate = 48000;
	for (int i = 0; i < rate; ++i) {
		msg.stereo[0] = 5.f * std::sin(2*M_PI*i*32/2048);
		msg.stereo[1] = -2.5f;
		msg.gates[0] = i%24000 == 5 ? 10.f : 0.f;
		msg.gates[1] = i == rate-400 ? 5.f : 0.f;
		history->push(msg, rate);
	}
	const auto end = history->cursor.load(std::memory_order_relaxed);
	history->sampleAt(48000);
	msg.stereo[1] = 5.f;
	history->push(msg, rate);
	{
		CaptureClock::Scope capture(48000, {});
		assert(history->cursor.load(std::memory_order_acquire) == end);
	}
	assert(data.update(*history, end, rate));
	assert(std::abs(data.rms[0] - .7071f)<.001f);
	assert(std::abs(data.peak[1] - .5f)<.001f);
	assert(std::abs(data.pixels[1][32][0]-1.f)<.001f);
	assert(std::abs(data.pixels[0][0][1]+.5f)<.001f);
	assert(data.pixels[2][1023][0]>.98f);
	assert(history->beat.live == 2 && history->bpm.live == 120);
	assert(history->gates[1].live > .9f);
	// Render the same captured frame twice, then compare an independent replay.
	RiteAnalysis replayFrame;
	auto replay = std::make_unique<RiteHistory>();
	for (int i = 0; i < rate; ++i) {
		RiteSample sample{};
		sample.stereo[0] = 5.f * std::sin(2*M_PI*i*32/2048);
		sample.stereo[1] = -2.5f;
		replay->push(sample, rate);
	}
	assert(replayFrame.update(*replay, replay->cursor.live, rate));
	assert(data.update(*history, end, rate));
	assert(std::memcmp(data.pixels, replayFrame.pixels, sizeof(data.pixels)) == 0);
	history->paused = true;
	msg.gates[0] = 10.f;
	history->push(msg, rate);
	assert(history->bpm.live == 120 && history->beat.live == 3);
	msg.gates[0] = 0.f;
	for (int i = 1; i < 28800; ++i) history->push(msg, rate);
	msg.gates[0] = 10.f;
	history->push(msg, rate);
	assert(history->bpm.live == 100);
	history->clear();
	assert(history->cursor.live == 0 && history->gates[1].live == 0);
	msg = {};
	for (unsigned i = 0; i <= RiteHistory::capacity; ++i) history->push(msg, rate);
	assert(!data.update(*history, end, rate));
	assert(data.update(*history, history->cursor.live, rate));
	assert(data.peak[0] == 0 && data.peak[1] == 0);
	std::cout << "PASS stereo, FFT, gates, tempo, reset, expired capture and wrap\n";
}
