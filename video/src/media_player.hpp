#pragma once

#include "media_decode.hpp"
#include "capture_clock.hpp"
#include <deque>
#include <atomic>

#include <algorithm>
#include <condition_variable>
#include <cmath>
#include <iterator>
#include <list>
#include <future>
#include <limits>
#include <map>
#include <mutex>
#include <thread>

namespace video {

struct MediaSelection {
	FrameAddress first, second;
	float blend = 0.f;
};

// Publish from the decoder without making the audio thread wait for a mutex.
// Readers keep the previous complete selection if publication overlaps a sample.
struct MediaTimeline {
	std::atomic<bool> valid{true};
	std::atomic<uint64_t> sequence{0};
	std::atomic<FrameAddress> first{}, second{};
	std::atomic<float> blend{0.f};
	static_assert(std::atomic<FrameAddress>::is_always_lock_free);

	void publish(MediaSelection selection) {
		++sequence;
		first = selection.first;
		second = selection.second;
		blend = selection.blend;
		++sequence;
	}

	void read(MediaSelection& last) const {
		auto before = sequence.load();
		if (before & 1) return;
		MediaSelection current{first.load(), second.load(), blend.load()};
		if (before == sequence.load()) last = current;
	}
};

class MediaPlayer {
public:
	const std::shared_ptr<DecoderUpload> upload=std::make_shared<DecoderUpload>();
	struct State {
		std::string path;
		std::shared_ptr<MediaTimeline> timeline = std::make_shared<MediaTimeline>();
		std::string error;
		std::shared_ptr<const MediaPixels> frame;
		std::shared_ptr<const MediaPixels> nextFrame;
		float blend = 0.f;
		bool video = false;
		bool ffmpeg = false;
		bool loading = false;
		uint64_t publication=0;
		bool playing = true;
		bool looping = true;
		bool pingPong = false;
		bool ended = false;
		double frameRate = 0.;
		double seconds = 0., timestamp = 0.;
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
	bool interpolatePlayhead = false, timedPlayhead=false;
	uint64_t playheadRevision = 0;
	std::thread worker;

	bool abandoned(uint64_t request) const { return stopping || revision != request; }
	bool seeking() const { return state.seekable && ((state.looping && state.pingPong) || requestedPlayhead >= 0.f || trimIn != 0.f || trimOut != 1.f); }

	void fail(uint64_t request, const std::string& error) {
		std::lock_guard<std::mutex> lock(mutex);
		if (!abandoned(request)) {
			state.timeline->valid = false;
			state.error = error;
			state.loading = false;
		}
	}

	bool present(uint64_t request, const ClipFrame& source, bool video,
		std::chrono::nanoseconds interval = {}, const ClipFrame& following = {}, float blend = 0.f, Clock::time_point due = Clock::now()) {
		std::lock_guard<std::mutex> lock(mutex);
		if (abandoned(request))
			return false;
		auto frame = source.pixels;
		auto next = following.pixels;
		state.timeline->publish({source.address, following.address, blend});
		if (video && keepFrames && CaptureClock::readers.load(std::memory_order_relaxed)) {
			// Limit retained decoder buffers per active source, including large 16-bit clips.
			const auto bytes = frame->byteCount() + (next ? next->byteCount() : 0);
			const size_t limit = std::clamp<size_t>((192u << 20) / std::max<size_t>(1, bytes), 1, 64);
			while (recentFrames.size() >= limit)
				recentFrames.pop_front();
			recentFrames.push_back({due, frame, next, blend});
		} else {
			recentFrames.clear();
			keepFrames = false;
		}
		state.timestamp = std::chrono::duration<double>(source.timestamp).count();
		if(state.frame!=frame)++state.publication;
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
				auto now=Clock::now();
				if(now>=due){
					// Only the free clock may rebase. Never replay a queue
					// of overdue frames at decoder speed after a long stall.
					if(now-due>std::max(interval*2,std::chrono::nanoseconds{50000000}))due=now;
					return true;
				}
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

	struct SeekFrames {
		ClipFrame current, next;
	};

	// The player thread owns both decoder objects and their COM lifetimes.
	// Only the independent FFmpeg stream is touched by the prefetch task.
	struct LoopLead {
		using Time=std::chrono::nanoseconds;
		std::unique_ptr<MediaDecoder> stream;
		std::future<SeekFrames> pending;
		Time entry{};
		void start(MediaDecoder& decoder,Time at){
			if(pending.valid() || !decoder.usesFfmpeg())return;
			try{
				entry=at;
				stream=decoder.duplicate();
				pending=std::async(std::launch::async,[d=stream.get(),at]{
					std::string error;
					SeekFrames pair;
					// Include the picture spanning a non-frame-aligned IN.
					auto origin=std::max(std::chrono::milliseconds{0},
						std::chrono::floor<std::chrono::milliseconds>(at)-std::chrono::milliseconds{250});
					if(!d->seek(origin,error))return pair;
					pair.current=d->next(error);
					while(pair.current.pixels && error.empty()){
						pair.next=d->next(error);
						if(!pair.next.pixels || pair.next.timestamp>at)break;
						pair.current=std::move(pair.next);
					}
					if(!error.empty())return SeekFrames{};
					if(pair.next.pixels){
						auto bytes=pair.next.pixels->byteCount();
						if(bytes && bytes<=(32u<<20))d->bufferAhead(((96u<<20)/bytes)*bytes);
					}
					return pair;
				});
			}catch(...){stream.reset();}
		}
		bool take(MediaDecoder& decoder,Time at,SeekFrames& frames){
			if(!pending.valid())return false;
			SeekFrames pair;
			try{pair=pending.get();}catch(...){stream.reset();return false;}
			if(entry!=at || !pair.current.pixels){stream.reset();return false;}
			decoder.adopt(*stream);
			stream.reset();
			frames=std::move(pair);
			return true;
		}
	};

	void playClip(MediaDecoder& decoder, uint64_t request, ClipFrame& previous, ClipFrame& pending) {
		const auto fallback = std::chrono::nanoseconds(std::chrono::milliseconds(33));
		std::string error;
		if (!previous.pixels) previous = decoder.next(error);
		if (!previous.pixels) {
			fail(request, error.empty() ? "Clip contains no video frames" : error);
			return;
		}
		LoopLead lead;
		const auto duration=decoder.duration();
		auto due = Clock::now();
		if (!present(request, previous, true, previous.duration, {}, 0.f, due))
			return;
		for (;;) {
			if(duration.count()>0 && duration-previous.timestamp<=std::chrono::milliseconds(1500)
					&& isLooping(request))
				lead.start(decoder,{});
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
				if (!waitUntil(request, due, interval)) {
					pending = std::move(next);
					return;
				}
				if (!present(request, next, true,
					delta.count() > 0 ? delta : next.duration, {}, 0.f, due))
					return;
				previous = std::move(next);
				continue;
			}

			// Keep the primed pair at its original take address.
			SeekFrames primed;
			if (!waitUntil(request, due, interval))return;
			const bool continuous = isLooping(request);
			if (!waitForReplay(request))return;
			if(lead.take(decoder,{},primed))++upload->prepared;
			if (!continuous)
				due = Clock::now();
			if (!primed.current.pixels && !decoder.rewind(error)) {
				fail(request, error);
				return;
			}
			previous = primed.current.pixels ? std::move(primed.current) : decoder.next(error);
			pending=std::move(primed.next);
			if(Clock::now()-due>std::chrono::milliseconds(50))due=Clock::now();
			if (!previous.pixels) {
				fail(request, error.empty() ? "Could not restart the clip" : error);
				return;
			}
			if (!present(request, previous, true, previous.duration, {}, 0.f, due))
				return;
		}
	}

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
			if (!frame.pixels || frame.pixels->byteCount() > byteLimit)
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
			const size_t cost = frame.pixels->byteCount();
			while (!recent.empty() && (bytes + cost > byteLimit || frames.size() >= frameLimit)) {
				auto oldest = frames.find(recent.front());
				bytes -= oldest->second.frame.pixels->byteCount();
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

	// Decode the preceding block in presentation order while this one plays
	// backwards. Overlap the edge for interpolation, and leave the decoder
	// positioned for forward playback when the direction changes again.
	static std::future<SeekFrames> prefetchReverse(MediaDecoder& decoder, const ScrubCache& cache,
			ScrubCache& earlier, const ClipFrame& current, ScrubCache::Time low) {
		using Time = ScrubCache::Time;
		auto first = cache.frames.find(current.timestamp);
		if (first == cache.frames.end()) return {};
		while (first != cache.frames.begin() && std::prev(first)->second.until == first->first)
			--first;
		const auto edge = first->first;
		const auto cost = std::max<size_t>(1, current.pixels->byteCount());
		const int count = int(std::min<size_t>(120, ScrubCache::byteLimit / cost));
		const auto step = current.duration.count() > 0 ? current.duration : Time{33333333};
		if (count < 6 || edge <= low || current.timestamp - edge >= step * count) return {};
		const auto start = std::max(Time{}, edge - step * (count - 3));
		try {
			return std::async(std::launch::async, [&decoder, &earlier, start, edge, step, count]() -> SeekFrames {
				std::string error;
				if (!decoder.seek(std::chrono::floor<std::chrono::milliseconds>(start), error)) return {};
				auto a = decoder.next(error);
				for (int i = 0; a.pixels && i < count; ++i) {
					auto b = decoder.next(error);
					if (!b.pixels || !error.empty()) return {};
					earlier.remember(a, b.timestamp);
					if (b.timestamp > edge + step || i + 1 == count) {
						earlier.remember(b);
						return {a, b};
					}
					a = std::move(b);
				}
				return {};
			});
		} catch (const std::system_error&) {
			return {}; // Fall back to on-demand seeks if a worker cannot start.
		}
	}

	SeekFrames scrubClip(MediaDecoder& decoder, uint64_t request, std::chrono::nanoseconds duration, ScrubCache& cache, SeekFrames resume) {
		using Time = std::chrono::nanoseconds;
		uint64_t handled = std::numeric_limits<uint64_t>::max();
		SeekFrames frames;
		Time target{};
		bool fromCache = false;
		bool reachedEnd = false;
		const double seconds = std::chrono::duration<double>(duration).count();
		double cursor = -1.;
		double speed = 0.;
		bool reverse = false, returning = false;
		Time previous{-1};
		// Only the FFmpeg pipe may move between threads. The background task owns
		// the decoder exclusively until get() or destruction joins it.
		ScrubCache earlier;
		LoopLead lead;
		std::future<SeekFrames> pending;
		auto join = [&] {
			if (!pending.valid()) return;
			frames = pending.get();
			reachedEnd = false;
		};
		auto anchor = Clock::now();
		auto due = Clock::time_point::max();
		for (;;) {
			double position;
			double low, upper;
			bool ended = false;
			bool priming = false;
			bool blendFrames, cyclic;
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
					if (handled == std::numeric_limits<uint64_t>::max())
						return resume;
					lock.unlock();
					if (fromCache || pending.valid()) {
						join();
						std::string error;
						decodeScrub(decoder, frames, reachedEnd, cache, target, duration, error);
					}
					return frames;
				}
				resume = {};
				const auto now = Clock::now();
				const double elapsed = std::chrono::duration<double>(now - anchor).count();
				anchor = now;
				low = std::min(trimIn, trimOut);
				upper = std::max(trimIn, trimOut);
				const double span = upper - low;
				const bool backwards = trimIn > trimOut;
				const bool external = requestedPlayhead >= 0.f;
				cyclic=state.looping && !state.pingPong && (!external || timedPlayhead);
				if (external) {
					cursor = trimIn + (double(trimOut) - trimIn) * requestedPlayhead;
					returning = false;
				}
				else if (span == 0. || cursor < low || cursor > upper || reverse != backwards) {
					cursor = trimIn;
					returning = false;
					priming = true;
				}
				else {
					const bool bounce = state.looping && state.pingPong;
					double travelled = std::abs(cursor - trimIn);
					if (bounce && returning) travelled = 2. * span - travelled;
					// Do not skip a whole group of frames after a long free-running
					// stall. External phase is always used exactly as supplied.
					double tick=1./std::max(1.,state.forcedFps>0.?double(state.forcedFps):state.frameRate);
					travelled += (elapsed>std::max(.08,3*tick)?tick:elapsed) * speed / seconds;
					ended = !state.looping && travelled >= span;
					returning = bounce && std::fmod(travelled, 2. * span) >= span;
					double distance = ended ? span : std::fmod(travelled, span);
					if (returning) distance = span - distance;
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
			auto begin=std::chrono::duration_cast<Time>(duration*low);
			auto end=std::chrono::duration_cast<Time>(duration*upper);
			auto entry=reverse?end-Time{1}:begin;
			auto span=end-begin;
			auto edge=std::min(Time{1500000000},span*3/4);
			bool wrapped=previous.count()>=0 && (reverse?target-previous:previous-target)>span/2;
			if(cyclic && wrapped && pending.valid())join();
			if(cyclic && span.count()>0 && wrapped && lead.take(decoder,entry,frames)){
				reachedEnd=!frames.next.pixels;
				++upload->prepared;
			}
			auto cached = cache.find(target, blendFrames);
			fromCache = !!cached.current.pixels;
			if (!fromCache && pending.valid()) {
				join();
				cached = earlier.find(target, blendFrames);
				if (cached.current.pixels) {
					std::swap(cache, earlier);
					fromCache = true;
				}
				earlier = {};
			}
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
			if(cyclic && current.pixels && !pending.valid() && span.count()>0 &&
					(reverse?target-begin:end-target)<=edge && !cache.find(entry,true).current.pixels)
				lead.start(decoder,entry);
			if (!wrapped && current.pixels && !pending.valid() && target < previous
					&& previous - target < std::chrono::milliseconds(250) && decoder.usesFfmpeg())
				pending = prefetchReverse(decoder, cache, earlier, current, std::chrono::duration_cast<Time>(duration * low));
			previous = target;
			if (current.pixels && error.empty()) {
				const auto interval = next.timestamp - current.timestamp;
				const float mix = blendFrames && next.pixels && next.timestamp < duration * upper && interval.count() > 0
					? static_cast<float>(std::clamp(double((target - current.timestamp).count()) / interval.count(), 0., 1.))
					: 0.f;
				if (!present(request, current, true, current.duration, mix > 0.f ? next : ClipFrame{}, mix))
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
			state.ffmpeg = decoder.usesFfmpeg();
			state.seconds = std::chrono::duration<double>(duration).count();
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
				start = scrubClip(decoder, request, duration, scrubCache, std::move(start));
			{
				std::lock_guard<std::mutex> lock(mutex);
				if (abandoned(request))
					return;
				if (seeking())
					continue;
			}
			playClip(decoder, request, start.current, start.next);
			std::lock_guard<std::mutex> lock(mutex);
			// A seek can be cancelled between waitUntil() and this lock. Resume
			// the buffered pair instead of retiring the worker until the next load.
			if (abandoned(request) || !state.error.empty())
				return;
		}
	}

	void run() {
		uint64_t finished = 0;
		bool preview = false, native=false;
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
				preview = state.pingPong;
				native=native420;
			}

			if (!path.empty()) {
				try {
					MediaDecoder decoder([this, request] {
						std::lock_guard<std::mutex> lock(mutex);
						return abandoned(request);
					},upload);
					std::string error;
					if (!decoder.open(path, error, preview,native))
						fail(request, error);
					else if (decoder.isVideo())
						runClip(decoder, request);
					else
						present(request, {decoder.still()}, false);
				}
				catch (const std::exception&) {
					fail(request, "Could not read the selected media");
				}
			}
			finished = request;
		}
	}

	void replaceSource(std::string path) {
		state.timeline->valid = false;
		state.timeline = std::make_shared<MediaTimeline>();
		state.path = std::move(path);
		reload();
	}

	void reload() {
		recentFrames.clear();
		++revision;
		state.error.clear();
		state.frame.reset();
		state.nextFrame.reset();
		state.blend = 0.f;
		state.video = false;
		state.ffmpeg = false;
		state.ended = false;
		state.seconds = state.timestamp = 0.;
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
			state.timeline->valid = false;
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
		replaceSource(std::move(path));
	}

	void restore(std::string path, bool playing, bool looping, bool pingPong = false) {
		std::lock_guard<std::mutex> lock(mutex);
		state.playing = playing;
		state.looping = looping;
		state.pingPong = pingPong;
		replaceSource(std::move(path));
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

	std::atomic<bool> native420{true};
	void configureDecoder(bool native,bool hardware,int threads){
		std::lock_guard<std::mutex> lock(mutex);
		native420.store(native,std::memory_order_relaxed);
		upload->hardware=hardware;
		upload->threads=threads==4 || threads==6?threads:0;
		replaceSource(state.path);
	}
	void toggleNative420(){
		std::lock_guard<std::mutex> lock(mutex);
		native420.store(!native420.load(std::memory_order_relaxed),std::memory_order_relaxed);
		replaceSource(state.path);
	}

	void togglePingPong() {
		std::lock_guard<std::mutex> lock(mutex);
		++playheadRevision;
		state.pingPong = !state.pingPong;
		if(native420)replaceSource(state.path);
		else if (state.loading || (state.ffmpeg && state.frame && state.frame->sourceSize().megapixels() > 2.0736))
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

	void setPlayhead(float position, bool interpolate = false, float start = 0.f, float end = 1.f, bool timed=false) {
		std::lock_guard<std::mutex> lock(mutex);
		if (timed==timedPlayhead && position == requestedPlayhead && interpolate == interpolatePlayhead && start == trimIn && end == trimOut)
			return;
		timedPlayhead=timed;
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
