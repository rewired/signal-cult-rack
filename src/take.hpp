#pragma once
#include <atomic>
#include <memory>
#include <vector>

namespace video {
namespace take {
constexpr int rate = 48000, fps = 24, samples = rate * 10, stride = rate / fps;
struct Source { float shape, frequency, phase, hue, speed; };
struct Echo { float mix, rotate, zoom; int32_t mode; uint32_t reset; };
struct Stereo { float left, right; };

// Each lane has exactly one engine writer. The UI can only read its published prefix.
template<class T>
struct Lane {
	std::vector<T> data = std::vector<T>(samples);
	std::atomic<int> ready{0};
	std::atomic<bool> failed{false};
};

struct Take {
	std::atomic<bool> cancel{false};
	Lane<Source> pattern;
	Lane<Echo> feedback;
	Lane<Stereo> audio;
};

// The tap keeps the destination alive even if the receiving module is removed.
template<class T>
struct Tap {
	std::shared_ptr<Take> owner;
	Lane<T>* lane = nullptr;
	int64_t first = 0;
	std::atomic<bool> busy{false};

	void arm(std::shared_ptr<Take> t, Lane<T>& dest, int64_t frame) {
		owner = std::move(t);
		lane = &dest;
		first = frame;
		busy.store(true);
	}
	void push(const rack::engine::Module::ProcessArgs& args, T value) {
		if (owner->cancel.load()) { busy.store(false); return; }
		const auto i = args.frame - first;
		if (i < 0) return;
		if (args.sampleRate != rate || i != lane->ready.load(std::memory_order_relaxed) || i >= samples) {
			lane->failed.store(true);
			busy.store(false);
			return;
		}
		lane->data[i] = value;
		lane->ready.store(int(i + 1), std::memory_order_release);
		if (i + 1 == samples) busy.store(false);
	}
};
}
}
