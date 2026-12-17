#pragma once

#include "media_decode.hpp"
#include "capture_clock.hpp"
#include <deque>

#include <algorithm>
#include <condition_variable>
#include <cmath>
#include <iterator>
#include <list>
#include <limits>
#include <map>
#include <mutex>
#include <thread>

namespace video {

class MediaPlayer {
public:
	struct State {
		std::string path;
		std::string error;
		std::shared_ptr<const MediaPixels> frame;
		std::shared_ptr<const MediaPixels> nextFrame;
		float blend = 0.f;
		bool video = false;
		bool loading = false;
		bool playing = true;
		bool looping = true;
		bool ended = false;
		double frameRate = 0.;
		float forcedFps = -1.f;
		double playhead = -1.;
		bool seekable = false;
	};

private:
	using Clock = std::chrono::steady_clock;
	std::mutex mutex;
	std::condition_variable changed;
	State state;
	struct Presented {
		Clock::time_point due;
		std::shared_ptr<const MediaPixels> frame, next;
		float blend;
	};
	std::deque<Presented> recentFrames;
	bool keepFrames = false;

	uint64_t revision = 0;
	bool stopping = false;
	float requestedPlayhead = -1.f;
	float trimIn = 0.f;
	float trimOut = 1.f;
	bool interpolatePlayhead = false;
	uint64_t playheadRevision = 0;
	std::thread worker;

	bool abandoned(uint64_t request) const { return stopping || revision != request; }
	bool seeking() const { return state.seekable && (requestedPlayhead >= 0.f || trimIn != 0.f || trimOut != 1.f); }

	void fail(uint64_t request, const std::string& error) {
		std::lock_guard<std::mutex> lock(mutex);
		if (!abandoned(request)) {
			state.error = error;
			state.loading = false;
		}
	}

	bool present(uint64_t request, std::shared_ptr<const MediaPixels> frame, bool video,
		std::chrono::nanoseconds interval = {}, std::shared_ptr<const MediaPixels> next = {}, float blend = 0.f, Clock::time_point due = Clock::now()) {
		std::lock_guard<std::mutex> lock(mutex);
		if (abandoned(request))
			return false;
		if (video && keepFrames && CaptureClock::readers.load(std::memory_order_relaxed)) {
			// Limit retained decoder buffers per active source, including large 16-bit clips.
			const auto bytes = frame->bytes.size() + (next ? next->bytes.size() : 0);
			const size_t limit = std::clamp<size_t>((192u << 20) / std::max<size_t>(1, bytes), 1, 64);
			while (recentFrames.size() >= limit)
				recentFrames.pop_front();
			recentFrames.push_back({due, frame, next, blend});
		} else {
			recentFrames.clear();
			keepFrames = false;
		}
		state.frame = std::move(frame);
		state.nextFrame = std::move(next);
		state.blend = blend;
		state.error.clear();
		state.loading = false;
		state.video = video;
		state.ended = false;
		if (interval.count() > 0)
			state.frameRate = 1'000'000'000. / interval.count();
		return true;
	}

	bool waitUntil(uint64_t request, Clock::time_point& due, std::chrono::nanoseconds nativeInterval) {
		std::unique_lock<std::mutex> lock(mutex);
		auto anchor = due;
		while (!abandoned(request) && !seeking()) {
			if (!state.playing || state.forcedFps == 0.f) {
				const auto pausedAt = Clock::now();
				changed.wait(lock, [&] { return abandoned(request) || seeking() || (state.playing && state.forcedFps != 0.f); });
				anchor += Clock::now() - pausedAt;
			}
			else {
				const auto interval = state.forcedFps > 0.f
					? std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<double>(1. / state.forcedFps))
					: nativeInterval;
				due = anchor + interval;
				if (Clock::now() >= due)
					return true;
				changed.wait_until(lock, due);
			}
		}
		return false;
	}

	bool waitForReplay(uint64_t request) {
		std::unique_lock<std::mutex> lock(mutex);
		if (abandoned(request) || seeking())
			return false;
		if (!state.looping)
			state.ended = true;
		changed.wait(lock, [&] { return abandoned(request) || seeking() || (state.playing && state.looping); });
		return !abandoned(request) && !seeking();
	}

	bool isLooping(uint64_t request) {
		std::lock_guard<std::mutex> lock(mutex);
		return !abandoned(request) && !seeking() && state.looping;
	}

	void playClip(MediaDecoder& decoder, uint64_t request, ClipFrame start, ClipFrame pending) {
		const auto fallback = std::chrono::nanoseconds(std::chrono::milliseconds(33));
		std::string error;
		ClipFrame previous = start.pixels ? std::move(start) : decoder.next(error);
		if (!previous.pixels) {
			fail(request, error.empty() ? "Clip contains no video frames" : error);
			return;
		}
		auto due = Clock::now();
		if (!present(request, previous.pixels, true, previous.duration, {}, 0.f, due))
			return;
		for (;;) {
			ClipFrame next;
			if (pending.pixels)
				std::swap(next, pending);
			else
				next = decoder.next(error);
			if (!error.empty()) {
				fail(request, error);
				return;
			}
			const auto delta = next.timestamp - previous.timestamp;
			const auto frameDuration = previous.duration.count() > 0 ? previous.duration : fallback;
			const auto interval = next.pixels && delta.count() > 0 ? delta : frameDuration;
			if (next.pixels) {
				if (!waitUntil(request, due, interval) || !present(request, std::move(next.pixels), true,
					delta.count() > 0 ? delta : next.duration, {}, 0.f, due))
					return;
				previous = std::move(next);
				continue;
			}

			// Start reopening the decoder while the last frame is still displayed.
			ClipFrame primed;
			if (isLooping(request) && decoder.rewind(error))
				primed = decoder.next(error);
			if (!waitUntil(request, due, interval))
				return;
			const bool continuous = isLooping(request);
			if (!waitForReplay(request))
				return;
			if (!continuous)
				due = Clock::now();
			if (!primed.pixels && !decoder.rewind(error)) {
				fail(request, error);
				return;
			}
			previous = primed.pixels ? std::move(primed) : decoder.next(error);
			if (!previous.pixels) {
				fail(request, error.empty() ? "Could not restart the clip" : error);
				return;
			}
			if (!present(request, previous.pixels, true, previous.duration, {}, 0.f, due))
				return;
		}
	}

	struct SeekFrames {
		ClipFrame current, next;
	};

	struct ScrubCache {
		using Time = std::chrono::nanoseconds;
		static constexpr size_t byteLimit = 256u * 1024u * 1024u;
		static constexpr size_t frameLimit = 2048;
		struct Entry {
			ClipFrame frame;
			Time until{};
			bool last = false;
			std::list<Time>::iterator age;
		};
		std::map<Time, Entry> frames;
		std::list<Time> recent;
		size_t bytes = 0;

		void touch(Entry& entry) {
			recent.splice(recent.end(), recent, entry.age);
		}

		void remember(const ClipFrame& frame, Time until = {}, bool last = false) {
			if (!frame.pixels || frame.pixels->bytes.size() > byteLimit)
				return;
			auto existing = frames.find(frame.timestamp);
			if (existing != frames.end()) {
				touch(existing->second);
				if (until > frame.timestamp) {
					existing->second.until = until;
					existing->second.last = last;
				}
				return;
			}
			const size_t cost = frame.pixels->bytes.size();
			while (!recent.empty() && (bytes + cost > byteLimit || frames.size() >= frameLimit)) {
				auto oldest = frames.find(recent.front());
				bytes -= oldest->second.frame.pixels->bytes.size();
				frames.erase(oldest);
				recent.pop_front();
			}
			recent.push_back(frame.timestamp);
			frames.emplace(frame.timestamp, Entry{frame, until, last, std::prev(recent.end())});
			bytes += cost;
		}

		SeekFrames find(Time target, bool blend) {
			auto upper = frames.upper_bound(target);
			if (upper == frames.begin())
				return {};
			auto& current = std::prev(upper)->second;
			if (target >= current.until)
				return {};
			SeekFrames found{current.frame, {}};
			if (blend && !current.last) {
				auto next = frames.find(current.until);
				if (next == frames.end())
					return {};
				found.next = next->second.frame;
				touch(next->second);
			}
			touch(current);
			return found;
		}
	};

	void decodeScrub(MediaDecoder& decoder, SeekFrames& frames, bool& reachedEnd, ScrubCache& cache,
		std::chrono::nanoseconds target, std::chrono::nanoseconds duration, std::string& error) {
		using Time = std::chrono::nanoseconds;
		constexpr Time preroll = std::chrono::milliseconds(250);
		constexpr Time forwardWindow = std::chrono::milliseconds(750);
		auto& current = frames.current;
		auto& next = frames.next;
		if (!current.pixels || target < current.timestamp || target - current.timestamp > forwardWindow) {
			frames = {};
			reachedEnd = false;
			auto seekTime = std::max(Time{}, target - preroll);
			// Keep the decoder's seek origin independent of sub-frame boundary adjustments.
			seekTime = std::chrono::round<std::chrono::milliseconds>(seekTime);
			if (decoder.seek(seekTime, error))
				current = decoder.next(error);
			// Some containers advertise the duration of a longer audio track.
			if (!current.pixels && error.empty() && target > preroll && decoder.rewind(error))
				current = decoder.next(error);
		}
		while (current.pixels && error.empty()) {
			if (!next.pixels && !reachedEnd) {
				next = decoder.next(error);
				reachedEnd = !next.pixels;
			}
			if (!error.empty())
				break;
			cache.remember(current, next.pixels ? next.timestamp : duration, reachedEnd);
			if (!next.pixels || next.timestamp > target) {
				cache.remember(next);
				break;
			}
			current = std::move(next);
		}
	}

	SeekFrames scrubClip(MediaDecoder& decoder, uint64_t request, std::chrono::nanoseconds duration, ScrubCache& cache) {
		using Time = std::chrono::nanoseconds;
		uint64_t handled = std::numeric_limits<uint64_t>::max();
		SeekFrames frames;
		Time target{};
		bool fromCache = false;
		bool reachedEnd = false;
		const double seconds = std::chrono::duration<double>(duration).count();
		double cursor = -1.;
		double speed = 0.;
		bool reverse = false;
		auto anchor = Clock::now();
		auto due = Clock::time_point::max();
		for (;;) {
			double position;
			double low, upper;
			bool ended = false;
			bool priming = false;
			bool blendFrames;
			{
				std::unique_lock<std::mutex> lock(mutex);
				const auto dirty = [&] { return abandoned(request) || !seeking() || playheadRevision != handled; };
				if (due == Clock::time_point::max())
					changed.wait(lock, dirty);
				else
					changed.wait_until(lock, due, dirty);
				if (abandoned(request))
					return {};
				if (!seeking()) {
					state.playhead = -1.;
					lock.unlock();
					if (fromCache) {
						std::string error;
						decodeScrub(decoder, frames, reachedEnd, cache, target, duration, error);
					}
					return frames;
				}
				const auto now = Clock::now();
				const double elapsed = std::chrono::duration<double>(now - anchor).count();
				anchor = now;
				low = std::min(trimIn, trimOut);
				upper = std::max(trimIn, trimOut);
				const double span = upper - low;
				const bool backwards = trimIn > trimOut;
				const bool external = requestedPlayhead >= 0.f;
				if (external)
					cursor = trimIn + (double(trimOut) - trimIn) * requestedPlayhead;
				else if (span == 0. || cursor < low || cursor > upper || reverse != backwards) {
					cursor = trimIn;
					priming = true;
				}
				else {
					const double travelled = std::abs(cursor - trimIn) + elapsed * speed / seconds;
					ended = !state.looping && travelled >= span;
					const double distance = ended ? span : std::fmod(travelled, span);
					cursor = trimIn + (backwards ? -distance : distance);
				}
				reverse = backwards;
				position = cursor;
				blendFrames = external && interpolatePlayhead;
				handled = playheadRevision;
				speed = 0.;
				due = Clock::time_point::max();
				if (!external && span > 0. && !ended && state.playing && state.forcedFps != 0.f) {
					const double native = state.frameRate > 0. ? state.frameRate : 30.;
					const double fps = state.forcedFps > 0.f ? state.forcedFps : native;
					speed = fps / native;
					const auto interval = std::chrono::duration<double>(std::min(1. / fps, span * seconds / speed));
					due = now + std::max(std::chrono::duration_cast<Clock::duration>(interval),
						std::chrono::duration_cast<Clock::duration>(std::chrono::milliseconds(1)));
				}
			}
			// A reverse interval starts immediately before its upper boundary.
			target = std::chrono::duration_cast<Time>(duration * position);
			if (position > low && (reverse || position == upper))
				target -= Time{1};
			target = std::clamp(target, Time{}, duration - Time{1});
			std::string error;
			auto cached = cache.find(target, blendFrames);
			fromCache = !!cached.current.pixels;
			if (!fromCache)
				decodeScrub(decoder, frames, reachedEnd, cache, target, duration, error);
			const auto& selected = fromCache ? cached : frames;
			const auto& current = selected.current;
			const auto& next = selected.next;
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (abandoned(request))
					return {};
				if (!seeking())
					continue;
			}
			if (current.pixels && error.empty()) {
				const auto interval = next.timestamp - current.timestamp;
				const float mix = blendFrames && next.pixels && next.timestamp < duration * upper && interval.count() > 0
					? static_cast<float>(std::clamp(double((target - current.timestamp).count()) / interval.count(), 0., 1.))
					: 0.f;
				if (!present(request, current.pixels, true, current.duration, mix > 0.f ? next.pixels : nullptr, mix))
					return {};
				std::lock_guard<std::mutex> lock(mutex);
				if (!abandoned(request)) {
					if (priming && speed > 0.) {
						// Start playback timing once the first frame has actually been decoded.
						anchor = Clock::now();
						const double fps = state.forcedFps > 0.f ? state.forcedFps : std::max(1., state.frameRate);
						due = anchor + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1. / fps));
						speed = state.frameRate > 0. ? fps / state.frameRate : 1.;
					}
					state.playhead = position;
					state.ended = ended;
				}
			} else if (!error.empty()) {
				fail(request, error);
			}
		}
	}

	void runClip(MediaDecoder& decoder, uint64_t request) {
		const auto duration = decoder.duration();
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (abandoned(request))
				return;
			state.seekable = duration.count() > 0;
		}
		SeekFrames start;
		ScrubCache scrubCache;
		for (;;) {
			bool scrub;
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (abandoned(request))
					return;
				scrub = seeking();
			}
			if (scrub)
				start = scrubClip(decoder, request, duration, scrubCache);
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (abandoned(request))
					return;
				if (seeking())
					continue;
			}
			playClip(decoder, request, std::move(start.current), std::move(start.next));
			std::lock_guard<std::mutex> lock(mutex);
			if (abandoned(request) || !seeking())
				return;
		}
	}

	void run() {
		uint64_t finished = 0;
		for (;;) {
			std::string path;
			uint64_t request;
			{
				std::unique_lock<std::mutex> lock(mutex);
				changed.wait(lock, [&] { return stopping || revision != finished; });
				if (stopping)
					return;
				request = revision;
				path = state.path;
			}

			if (!path.empty()) {
				try {
					MediaDecoder decoder([this, request] {
						std::lock_guard<std::mutex> lock(mutex);
						return abandoned(request);
					});
					std::string error;
					if (!decoder.open(path, error))
						fail(request, error);
					else if (decoder.isVideo())
						runClip(decoder, request);
					else
						present(request, decoder.still(), false);
				}
				catch (const std::exception&) {
					fail(request, "Could not read the selected media");
				}
			}
			finished = request;
		}
	}

	void reload() {
		recentFrames.clear();
		++revision;
		state.error.clear();
		state.frame.reset();
		state.nextFrame.reset();
		state.blend = 0.f;
		state.video = false;
		state.ended = false;
		state.frameRate = 0.;
		state.playhead = -1.;
		state.seekable = false;
		state.loading = !state.path.empty();
		if (state.loading && !worker.joinable()) {
			try {
				worker = std::thread([this] { run(); });
			}
			catch (const std::system_error&) {
				state.error = "Could not start the media decoder";
				state.loading = false;
			}
		}
		changed.notify_one();
	}

public:
	~MediaPlayer() {
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		changed.notify_one();
		if (worker.joinable())
			worker.join();
	}

	State captureAt(Clock::time_point instant) {
		std::lock_guard<std::mutex> lock(mutex);
		if (!state.video || !state.frame)
			return state;
		if (!keepFrames || recentFrames.empty()) {
			keepFrames = true;
			recentFrames.push_back({instant, state.frame, state.nextFrame, state.blend});
		}
		State result = state;
		auto selected = recentFrames.begin();
		for (auto it = recentFrames.rbegin(); it != recentFrames.rend(); ++it) {
			if (it->due <= instant) {
				selected = std::prev(it.base());
				break;
			}
		}
		result.frame = selected->frame;
		result.nextFrame = selected->next;
		result.blend = selected->blend;
		return result;
	}

	State snapshot() {
		std::lock_guard<std::mutex> lock(mutex);
		if (keepFrames && !CaptureClock::readers.load(std::memory_order_relaxed)) {
			keepFrames = false;
			recentFrames.clear();
		}
		return state;
	}

	void load(std::string path) {
		std::lock_guard<std::mutex> lock(mutex);
		state.path = std::move(path);
		reload();
	}

	void restore(std::string path, bool playing, bool looping) {
		std::lock_guard<std::mutex> lock(mutex);
		state.playing = playing;
		state.looping = looping;
		state.path = std::move(path);
		reload();
	}

	void togglePlaying() {
		std::lock_guard<std::mutex> lock(mutex);
		++playheadRevision;
		state.playing = !state.playing || state.ended;
		if (state.ended)
			reload();
		else
			changed.notify_one();
	}

	void toggleLooping() {
		std::lock_guard<std::mutex> lock(mutex);
		++playheadRevision;
		state.looping = !state.looping;
		changed.notify_one();
	}

	void setPlayhead(float position, bool interpolate = false, float start = 0.f, float end = 1.f) {
		std::lock_guard<std::mutex> lock(mutex);
		if (position == requestedPlayhead && interpolate == interpolatePlayhead && start == trimIn && end == trimOut)
			return;
		trimIn = start;
		trimOut = end;
		requestedPlayhead = position;
		interpolatePlayhead = interpolate;
		++playheadRevision;
		changed.notify_one();
	}

	void setFps(float fps) {
		std::lock_guard<std::mutex> lock(mutex);
		if (fps == state.forcedFps)
			return;
		++playheadRevision;
		state.forcedFps = fps;
		changed.notify_one();
	}

	void restart() {
		std::lock_guard<std::mutex> lock(mutex);
		reload();
	}
};

} // namespace video
