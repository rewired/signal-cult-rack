#pragma once

namespace video::performance {

// Takes reference local originals. Check these before opening the encoder.
inline std::string mediaStamp(const std::string& path) {
	auto file=fs::u8path(path);
	std::error_code ec;
	if (!fs::is_regular_file(file,ec)) throw std::runtime_error("Missing media: "+path);
	auto bytes=fs::file_size(file);
	auto modified=fs::last_write_time(file).time_since_epoch().count();
	return std::to_string(bytes)+"/"+std::to_string(static_cast<int64_t>(modified));
}

struct MediaTrack {
	std::shared_ptr<MediaTimeline> timeline;
	MediaSelection selected;
};
static_assert(sizeof(MediaSelection)==20 && std::is_trivially_copyable_v<MediaSelection>);

// The private player never starts a wall-clock worker. Decode synchronously in
// presentation order, keeping a bounded window for reverse playback and scrubs.
struct MediaReplay {
	MediaState& renderer;
	MediaDecoder decoder;
	std::deque<ClipFrame> recent;
	size_t bytes=0;
	FrameAddress cursor{};
	std::string path;

	MediaReplay(MediaState& renderer,json_t* data):renderer(renderer) {
		auto* file=json_string_value(json_object_get(data,"path"));
		auto* stamp=json_string_value(json_object_get(data,"takeSource"));
		check(file && stamp,"Missing take media metadata");
		path=file;
		if (mediaStamp(path)!=stamp) throw std::runtime_error("Media changed: "+path);
		std::string error;
		if (!decoder.open(path,error,false,json_is_true(json_object_get(data,"take420")))) throw std::runtime_error(error+": "+path);
		check(decoder.isVideo()==json_is_true(json_object_get(data,"takeVideo")),"Media decoder changed");
		check(decoder.usesFfmpeg()==json_is_true(json_object_get(data,"takeFfmpeg")),
			"Media decoder changed since recording");
		renderer.state.frame=decoder.still();
	}

	std::shared_ptr<const MediaPixels> lookup(FrameAddress address) {
		for (auto it=recent.rbegin();it!=recent.rend();++it)
			if (it->address==address) return it->pixels;
		std::string error;
		if (cursor.originMs!=address.originMs || cursor.index>address.index) {
			if (!decoder.seek(std::chrono::milliseconds(address.originMs),error))
				throw std::runtime_error(error+": "+path);
			cursor={address.originMs,0};
		}
		for (;;) {
			auto frame=decoder.next(error);
			if (!frame.pixels) throw std::runtime_error("Cannot decode take frame: "+path);
			++cursor.index;
			bytes+=frame.pixels->bytes.size();
			while (!recent.empty() && (bytes>(256u<<20) || recent.size()>=120)) {
				bytes-=recent.front().pixels->bytes.size();
				recent.pop_front();
			}
			recent.push_back(std::move(frame));
			if (recent.back().address==address) return recent.back().pixels;
		}
	}

	void select(MediaSelection selection) {
		check(selection.blend>=0.f && selection.blend<=1.f,"Invalid media blend");
		if (!decoder.isVideo()) return;
		auto& state=renderer.state;
		state.frame=lookup(selection.first);
		state.nextFrame=selection.blend>0.f ? lookup(selection.second) : nullptr;
		state.blend=selection.blend;
	}
};
} // namespace video::performance
