#pragma once

#include "resolution.hpp"
#include "frame_rate.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace video {

enum class RecordingCodec { Ffv1, Hevc, ProRes, ProRes4444, Ffv1Alpha, HevcNvenc, Vp9, Vp9Alpha };

inline bool isWebm(RecordingCodec c){return c==RecordingCodec::Vp9 || c==RecordingCodec::Vp9Alpha;}

inline bool isHevc(RecordingCodec codec) {
	return codec == RecordingCodec::Hevc || codec == RecordingCodec::HevcNvenc;
}

inline bool isProRes(RecordingCodec codec) {
	return codec == RecordingCodec::ProRes || codec == RecordingCodec::ProRes4444;
}

inline bool recordsAlpha(RecordingCodec codec) {
	return codec == RecordingCodec::Vp9Alpha || codec == RecordingCodec::ProRes4444 || codec == RecordingCodec::Ffv1Alpha;
}

struct RecordingFormat {
	Size size;
	int bits = 12;
	FrameRate rate;
	RecordingCodec codec = RecordingCodec::Ffv1;
	int sampleRate = 0;
	std::string bufferDirectory;
	bool gpuPlanes = false;
	std::string workDirectory;
};

class VideoEncoder {
	struct Implementation;
	std::unique_ptr<Implementation> impl;

public:
	VideoEncoder();
	~VideoEncoder();
	bool open(const std::string& path, RecordingFormat format, std::string& error);
	bool write(const std::vector<uint16_t>& rgba, std::string& error);
	bool writePlanes(std::vector<uint16_t>& planes, std::string& error);
	bool commitFrame(std::string& error);
	void cancel();
	bool repeat(std::string& error);
	bool writeAudio(const float* stereo, size_t frames, std::string& error);
	bool finish(std::string& error);
};

} // namespace video
