#pragma once
#include <array>
#include <atomic>

namespace video {

// Single producer and single consumer. Each owns a private slot. The third
// slot carries the latest publication, so neither side waits or overwrites
// a frame still being read. The dirty bit travels atomically with the index.
template<class T>
struct LatestFrame {
	static_assert(std::atomic<unsigned>::is_always_lock_free);
	static constexpr unsigned dirty = 4;
	std::array<T, 3> slots{};
	unsigned writer = 0, reader = 1;
	std::atomic<unsigned> middle{2};

	void publish(const T& frame) {
		slots[writer] = frame;
		publishWritten();
	}
	// Fill a large frame in place and hand it over without copying on the audio thread.
	T& writing() { return slots[writer]; }
	void publishWritten() {
		writer = middle.exchange(writer | dirty, std::memory_order_acq_rel) & ~dirty;
	}
	const T* consume() {
		if (!(middle.load(std::memory_order_acquire) & dirty))
			return nullptr;
		reader = middle.exchange(reader, std::memory_order_acq_rel) & ~dirty;
		return &slots[reader];
	}
};

} // namespace video
