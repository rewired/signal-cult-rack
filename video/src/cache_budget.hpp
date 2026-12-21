#pragma once

#include <atomic>
#include <cstdint>

namespace video {

// Shared by all renderer instances and GL contexts in this plugin. Only
// reproducible textures with a direct calculation fallback may use this.
class CacheReservation {
	inline static std::atomic<uint64_t> used{0};
	uint64_t bytes = 0;

public:
	static constexpr uint64_t limit = 128ull * 1024 * 1024;
	static uint64_t allocated() { return used.load(std::memory_order_relaxed); }

	CacheReservation() = default;
	CacheReservation(const CacheReservation&) = delete;
	CacheReservation& operator=(const CacheReservation&) = delete;
	~CacheReservation() { release(); }

	bool acquire(uint64_t request) {
		if (bytes || !request) return false;
		auto current = allocated();
		while (request <= limit - current) {
			if (used.compare_exchange_weak(current, current + request, std::memory_order_relaxed)) {
				bytes = request;
				return true;
			}
		}
		return false;
	}

	void release() {
		if (bytes) used.fetch_sub(bytes, std::memory_order_relaxed);
		bytes = 0;
	}
};

} // namespace video
