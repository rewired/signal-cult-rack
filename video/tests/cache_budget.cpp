// Standalone C++17 test. Requires no Rack or OpenGL context.
#include "../src/cache_budget.hpp"
#include <cassert>
#include <limits>
#include <thread>
#include <vector>

using video::CacheReservation;

int main() {
	constexpr auto limit = CacheReservation::limit;
	CacheReservation first;
	assert(!first.acquire(0));
	assert(!first.acquire(std::numeric_limits<uint64_t>::max()));
	assert(first.acquire(limit));
	assert(!first.acquire(1));
	first.release();
	first.release();
	assert(!CacheReservation::allocated());

	// Hold every successful claim until all contenders have tried. This
	// checks the shared limit independently of thread scheduling.
	constexpr unsigned count = 16;
	constexpr uint64_t chunk = limit / 4;
	for (int round = 0; round < 64; ++round) {
		std::atomic<unsigned> ready{0}, finished{0};
		std::atomic<bool> start{false}, done{false};
		std::vector<std::thread> threads;
		for (unsigned i = 0; i < count; ++i) {
			threads.emplace_back([&] {
				CacheReservation claim;
				++ready;
				while (!start) std::this_thread::yield();
				claim.acquire(chunk);
				++finished;
				while (!done) std::this_thread::yield();
			});
		}
		while (ready != count) std::this_thread::yield();
		start = true;
		while (finished != count) std::this_thread::yield();
		assert(CacheReservation::allocated() == limit);
		assert(!first.acquire(1));
		done = true;
		for (auto& thread : threads) thread.join();
		assert(!CacheReservation::allocated());
	}
}
