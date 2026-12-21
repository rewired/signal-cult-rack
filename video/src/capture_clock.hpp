#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace video {

// The engine publishes control snapshots. Only the GL thread selects a read
// position, scoped to a single traversal of the graph.
struct CaptureClock {
	using Clock = std::chrono::steady_clock;
	inline static std::atomic<int> readers{0};
	inline static thread_local int64_t sample = -1;
	inline static thread_local Clock::time_point instant{};
	static constexpr int stride = 128;

	struct Scope {
		int64_t previous = sample;
		Clock::time_point oldInstant = instant;
		Scope(int64_t at, Clock::time_point wall) { sample = at; instant = wall; }
		~Scope() { sample = previous; instant = oldInstant; }
	};

	bool running = false;
	void enable(bool value) {
		if (value != running) {
			readers.fetch_add(value ? 1 : -1, std::memory_order_relaxed);
			running = value;
		}
	}
	~CaptureClock() { enable(false); }
};

// Fixed storage. No allocation, waiting or wall-clock query on the audio thread.
// The tag is invalidated before a ring slot is reused.
template <class T>
struct TimedValue {
	struct Point {
		std::atomic<int64_t> tag{-1};
		std::atomic<T> value{0};
	};
	static constexpr int capacity = 512;
	Point history[capacity];
	std::atomic<T> live;

	explicit TimedValue(T initial = {}) : live(initial) {}
	void store(T v, std::memory_order order) { live.store(v, order); }
	void sampleAt(int64_t frame) {
		const int64_t tick = frame / CaptureClock::stride;
		auto& point = history[tick % capacity];
		point.tag.store(-1, std::memory_order_relaxed);
		point.value.store(live.load(std::memory_order_relaxed), std::memory_order_release);
		point.tag.store(tick, std::memory_order_release);
	}
	T load(std::memory_order order) const {
		if (CaptureClock::sample >= 0) {
			const auto tick = CaptureClock::sample / CaptureClock::stride;
			const auto& point = history[tick % capacity];
			if (point.tag.load(std::memory_order_acquire) == tick) {
				const T v = point.value.load(std::memory_order_acquire);
				if (point.tag.load(std::memory_order_acquire) == tick)
					return v;
			}
		}
		return live.load(order);
	}
};

} // namespace video
