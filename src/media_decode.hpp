#pragma once

#include "resolution.hpp"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace video {

struct MediaPixels {
	Size size;
	enum Format { RGBA8, BGRA8, RGBA16, RGB8, RGB16 } format = RGBA8;
	int sourceBits = 0;
	std::vector<unsigned char> bytes;

	bool sixteenBit() const { return format == RGBA16 || format == RGB16; }
	bool rgbOnly() const { return format == RGB8 || format == RGB16; }
	int bytesPerPixel() const { return (rgbOnly() ? 3 : 4) * (sixteenBit() ? 2 : 1); }
};

struct ClipFrame {
	std::shared_ptr<const MediaPixels> pixels;
	std::chrono::nanoseconds timestamp{};
	std::chrono::nanoseconds duration{};
};

class MediaDecoder {
	struct Implementation;
	std::unique_ptr<Implementation> impl;

public:
	explicit MediaDecoder(std::function<bool()> interrupted = {});
	~MediaDecoder();

	bool open(const std::string& path, std::string& error);
	bool isVideo() const;
	std::shared_ptr<const MediaPixels> still() const;
	ClipFrame next(std::string& error);
	std::chrono::nanoseconds duration() const;
	bool seek(std::chrono::nanoseconds time, std::string& error);
	bool rewind(std::string& error);
};

} // namespace video
