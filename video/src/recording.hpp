#pragma once

#include "video_encoder.hpp"

#include <dsp/ringbuffer.hpp>
#include <algorithm>
#include <array>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace video {

class Recording {
public:
	enum class Phase { Idle, Armed, Recording, Saving, Saved, Error };

	struct State {
		Phase phase = Phase::Idle;
		RecordingFormat format;
		std::string path;
		std::string message;
		uint64_t frames = 0;
		uint64_t repeated = 0;
	};

private:
	struct Captured {
		uint64_t slot;
		std::vector<uint16_t> pixels;
	};

	struct AudioSample {
		uint64_t position;
		uint32_t take;
		float left, right;
	};
	using AudioQueue = rack::dsp::RingBuffer<AudioSample, 262144>;
	std::unique_ptr<AudioQueue> audio = std::make_unique<AudioQueue>();
	std::atomic<uint32_t> activeTake{0};
	std::atomic<bool> audioOverrun{false};
	uint32_t take = 0;
	// Only the audio thread touches these. A new take starts a new timeline.
	uint32_t producerTake = 0;
	uint64_t producerPosition = 0;

	bool drainAudio(VideoEncoder& encoder, uint64_t& next, std::string& error) {
		std::array<float, 4096> block;
		size_t count = 0;
		size_t remaining = audio->size();
		auto flush = [&]() {
			if (count && !encoder.writeAudio(block.data(), count / 2, error))
				return false;
			count = 0;
			return true;
		};
		while (remaining--) {
			const auto sample = audio->shift();
			if (sample.take != take)
				continue;
			// Replace lost frames at the point of loss, before the next valid sample.
			while (next < sample.position) {
				const size_t gap = std::min<uint64_t>(sample.position - next, (block.size() - count) / 2);
				std::fill_n(block.data() + count, gap * 2, 0.f);
				count += gap * 2;
				next += gap;
				if (count == block.size() && !flush())
					return false;
			}
			block[count++] = sample.left;
			block[count++] = sample.right;
			++next;
			if (count == block.size() && !flush())
				return false;
		}
		return flush();
	}

	std::mutex mutex;
	std::condition_variable changed;
	std::deque<Captured> pending;
	std::vector<uint16_t> spare;
	State state;
	std::thread worker;
	uint64_t length = 0;
	size_t queueCapacity = 2;

	void fail(const std::string& message) {
		std::lock_guard<std::mutex> lock(mutex);
		activeTake.store(0);
		state.phase = Phase::Error;
		state.message = message;
		pending.clear();
	}

	void encode(RecordingFormat format, const std::string& path) {
		VideoEncoder encoder;
		std::string error;
		if (!encoder.open(path, format, error)) {
			fail(error);
			return;
		}
		uint64_t written = 0;
		uint64_t nextAudio = 0;
		uint64_t repeated = 0;
		for (;;) {
			Captured capture{};
			uint64_t end = 0;
			{
				std::unique_lock<std::mutex> lock(mutex);
				changed.wait(lock, [&] { return state.phase == Phase::Saving || !pending.empty(); });
				end = length;
				if (!pending.empty()) {
					capture = std::move(pending.front());
					pending.pop_front();
				}
			}
			if (format.sampleRate && !drainAudio(encoder, nextAudio, error)) {
				fail(error);
				return;
			}
			const uint64_t stopAt = capture.pixels.empty() ? end : capture.slot;
			for (; written < stopAt; ++written, ++repeated) {
				if (!written) {
					fail("No initial frame to repeat");
					return;
				}
				if (!encoder.repeat(error)) {
					fail(error);
					return;
				}
			}
			if (capture.pixels.empty())
				break;
			if (!(format.gpuPlanes ? encoder.writePlanes(capture.pixels, error) : encoder.write(capture.pixels, error))) {
				if (written && error == "SSD buffer space low") {
					std::lock_guard<std::mutex> lock(mutex);
					activeTake.store(0);
					state.phase = Phase::Saving;
					state.message = "SSD low - take shortened";
					pending.clear();
					break;
				}
				fail(error);
				return;
			}
			++written;
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (spare.empty())
					spare.swap(capture.pixels);
				state.frames = written;
				state.repeated = repeated;
			}
		}
		if (!written || !encoder.finish(error)) {
			fail(error.empty() ? "No video frames recorded" : error);
			return;
		}
		std::lock_guard<std::mutex> lock(mutex);
		state.frames = written;
		state.repeated = repeated;
		state.phase = Phase::Saved;
		if (audioOverrun.load())
			state.message = "Audio gap: silence inserted";
	}

public:
	~Recording() {
		stop();
		if (worker.joinable())
			worker.join();
	}

	State snapshot() {
		std::lock_guard<std::mutex> lock(mutex);
		return state;
	}

	void pushAudio(float left, float right) {
		const auto id = activeTake.load(std::memory_order_acquire);
		if (!id)
			return;
		if (producerTake != id) {
			producerTake = id;
			producerPosition = 0;
		}
		const auto position = producerPosition++;
		if (audio->full()) {
			audioOverrun.store(true);
			return;
		}
		audio->push({position, id, left, right});
	}

	void arm(std::string path, int bits, FrameRate rate, RecordingCodec codec = RecordingCodec::Ffv1, std::string bufferDirectory = {}, std::string workDirectory = {}) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (state.phase == Phase::Recording || state.phase == Phase::Saving || state.phase == Phase::Armed)
				return;
		}
		if (worker.joinable())
			worker.join();
		std::lock_guard<std::mutex> lock(mutex);
		state = {};
		state.phase = Phase::Armed;
		state.path = std::move(path);
		state.format.bits = bits;
		state.format.rate = rate;
		state.format.codec = codec;
		state.format.workDirectory = std::move(workDirectory);
		state.format.bufferDirectory = std::move(bufferDirectory);
		length = 0;
	}

	void begin(Size size, int sampleRate = 0, bool gpuPlanes = false) {
		std::lock_guard<std::mutex> lock(mutex);
		if (state.phase != Phase::Armed)
			return;
		state.format.size = size;
		// Absorb short encoder stalls, especially while FFmpeg starts.
		state.format.gpuPlanes = gpuPlanes;
		const size_t frameBytes = size_t(size.width) * size.height * (gpuPlanes ? 3 : 4) * sizeof(uint16_t);
		queueCapacity = frameBytes ? std::clamp<size_t>((320u << 20) / frameBytes, 2, 12) : 2;
		state.format.sampleRate = sampleRate;
		audio->clear();
		audioOverrun.store(false);
		if (++take == 0)
			++take;
		if (sampleRate)
			activeTake.store(take, std::memory_order_release);
		state.phase = Phase::Recording;
		try {
			worker = std::thread([this, format = state.format, path = state.path] {
				try {
					encode(format, path);
				}
				catch (const std::exception&) {
					fail("Could not encode the video");
				}
			});
		}
		catch (const std::system_error&) {
			state.phase = Phase::Error;
			activeTake.store(0);
			state.message = "Could not start the recording worker";
		}
	}

	std::vector<uint16_t> acquirePixels(size_t count) {
		std::vector<uint16_t> result;
		{
			std::lock_guard<std::mutex> lock(mutex);
			result.swap(spare);
		}
		result.resize(count);
		return result;
	}

	bool wantsFrame(uint64_t slot) {
		std::lock_guard<std::mutex> lock(mutex);
		if (state.phase != Phase::Recording || slot < length)
			return false;
		length = slot + 1;
		return pending.size() < queueCapacity;
	}

	void submit(uint64_t slot, std::vector<uint16_t> pixels) {
		std::lock_guard<std::mutex> lock(mutex);
		if (state.phase == Phase::Recording) {
			pending.push_back({slot, std::move(pixels)});
			changed.notify_one();
		}
	}

	void stop(std::string reason = {}) {
		std::lock_guard<std::mutex> lock(mutex);
		if (state.phase == Phase::Recording) {
			activeTake.store(0);
			state.phase = Phase::Saving;
			state.message = std::move(reason);
			changed.notify_one();
		}
		else if (state.phase == Phase::Armed) {
			state.phase = Phase::Idle;
			state.message = std::move(reason);
		}
	}
};

} // namespace video
