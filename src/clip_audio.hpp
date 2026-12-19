#pragma once

#include <atomic>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace video {

// Only the worker touches FFmpeg and allocates sample storage. The engine
// reads a published page or emits silence while a distant seek is pending.
class ClipAudio {
	static constexpr int rate = 48000;
	static constexpr int pageFrames = 2 * rate;
	struct Page {
		std::atomic_flag busy = ATOMIC_FLAG_INIT;
		std::atomic<int64_t> number{-1};
		std::vector<float> samples;
	};
	std::array<Page, 4> pages;
	std::atomic<int64_t> wanted{0}, loopPage{-1};
	std::atomic<int> channels{0};
	std::atomic<bool> cancel{false};
	std::thread worker;
	void run(std::string path);

public:
	enum class Status { Idle, Loading, Ready, Silent, Unsupported, Failed };
	std::atomic<Status> status{Status::Idle};
	~ClipAudio() { stop(); }
	void stop();
	void start(const std::string& path);
	void prefetchLoop(double seconds) {
		const int64_t page = seconds >= 0. && seconds < 31536000. ? int64_t(seconds * rate) / pageFrames : -1;
		if (loopPage.load(std::memory_order_relaxed) != page)
			loopPage.store(page, std::memory_order_relaxed);
	}
	int count() const { return channels.load(); }

	struct Sample {
		float poly[8]{};
		float left = 0.f, right = 0.f;
	};

	bool read(double seconds, Sample& out) {
		const int n = count();
		if (!n || !(seconds >= 0. && seconds < 31536000.)) return false;
		const double index = seconds * rate;
		const int64_t frame = int64_t(index);
		const int64_t number = frame / pageFrames;
		if (wanted.load(std::memory_order_relaxed) != number)
			wanted.store(number, std::memory_order_relaxed);
		auto it = std::find_if(pages.begin(), pages.end(), [number](const Page& p) {
			return p.number.load(std::memory_order_relaxed) == number;
		});
		if (it == pages.end()) return false;
		auto& page = *it;
		if (page.busy.test_and_set(std::memory_order_acquire)) return false;
		const int stride = n > 2 ? n + 2 : n;
		const size_t offset = (frame % pageFrames) * stride;
		const bool ready = page.number == number && n == count() && offset + 2 * stride <= page.samples.size();
		if (ready) {
			auto* data = page.samples.data() + offset;
			const float mix = float(index - frame);
			auto interpolate = [&](int c) {
				float value = data[c] + mix * (data[c + stride] - data[c]);
				return std::isfinite(value) ? 5.f * std::clamp(value, -1.f, 1.f) : 0.f;
			};
			for (int c = 0; c < n; ++c) out.poly[c] = interpolate(c);
			out.left = n > 2 ? interpolate(n) : out.poly[0];
			out.right = n > 2 ? interpolate(n + 1) : out.poly[n - 1];
		}
		page.busy.clear(std::memory_order_release);
		return ready;
	}
};

} // namespace video
