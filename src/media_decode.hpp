#pragma once

#include "resolution.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace video {

struct MediaPixels {
	Size size;
	Size original;
	Size sourceSize() const { return original.width ? original : size; }
	enum Format { RGBA8, BGRA8, RGBA16, RGB8, RGB16, YUV420, YUV420_10 } format = RGBA8;
	int sourceBits = 0;
	std::vector<unsigned char> bytes;

	bool planar() const { return format==YUV420 || format==YUV420_10; }
	size_t byteCount() const {
		size_t area=size_t(size.width)*size.height;
		return planar()?area*3/2*(format==YUV420_10?2:1):area*bytesPerPixel();
	}
	bool sixteenBit() const { return format == RGBA16 || format == RGB16; }
	bool rgbOnly() const { return format == RGB8 || format == RGB16; }
	int bytesPerPixel() const { return (rgbOnly() ? 3 : 4) * (sixteenBit() ? 2 : 1); }
};

// Exact decoder address, independent of rounded timestamps and variable frame rates.
// MediaPlayer seeks on millisecond boundaries. Count from that seek, including preroll.
struct FrameAddress {
	uint32_t originMs = 0, index = 0;
	bool operator==(FrameAddress b) const { return originMs == b.originMs && index == b.index; }
};

struct ClipFrame {
	std::shared_ptr<const MediaPixels> pixels;
	std::chrono::nanoseconds timestamp{};
	std::chrono::nanoseconds duration{};
	FrameAddress address{};
};

class MediaDecoder {
	struct Implementation;
	std::unique_ptr<Implementation> impl;
	FrameAddress cursor;
	ClipFrame decode(std::string& error);

public:
	explicit MediaDecoder(std::function<bool()> interrupted = {});
	~MediaDecoder();

	bool open(const std::string& path, std::string& error, bool preview = false, bool native420 = false);
	bool isVideo() const;
	bool usesFfmpeg() const;
	std::shared_ptr<const MediaPixels> still() const;
	ClipFrame next(std::string& error);
	std::chrono::nanoseconds duration() const;
	bool seek(std::chrono::nanoseconds time, std::string& error);
	bool rewind(std::string& error);
};

} // namespace video
