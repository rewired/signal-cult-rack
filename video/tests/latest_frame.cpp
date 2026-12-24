#include "../src/latest_frame.hpp"
#include <cassert>
#include <thread>

int main() {
	using Frame = std::array<unsigned, 128>;
	video::LatestFrame<Frame> frames;
	assert(!frames.consume());
	Frame f{};
	for (unsigned i = 1; i <= 3; ++i) {
		f.fill(i);
		frames.publish(f);
	}
	assert(*frames.consume() == f);
	assert(!frames.consume());

	// Race publication against a deliberately slower consumer. Intermediate
	// frames may be skipped, but never torn, repeated or reordered.
	constexpr unsigned count = 200000;
	std::atomic<bool> done{false};
	std::thread producer([&] {
		for (unsigned i = 1; i <= count; ++i) {
			f.fill(i);
			frames.publish(f);
		}
		done.store(true);
	});
	unsigned last = 0;
	for (;;) {
		const bool finished = done.load();
		if (const auto* next = frames.consume()) {
			assert(next->front() > last);
			last = next->front();
			for (auto value : *next) assert(value == last);
		} else if (finished) break;
	}
	producer.join();
	assert(last == count);
}
