#pragma once

#include "media_decode.hpp"

#include <filesystem>

namespace video {

bool writableDirectory(const std::filesystem::path& path);

class FfmpegDecoder {
	struct Implementation;
	std::unique_ptr<Implementation> impl;

public:
	explicit FfmpegDecoder(std::function<bool()> interrupted, std::shared_ptr<DecoderUpload> upload = {});
	~FfmpegDecoder();

	void copySource(const FfmpegDecoder& other);
	void activate();
	bool available() const;
	void close();
	bool open(const std::filesystem::path& filename, std::string& error, bool preview, bool native420=false);
	ClipFrame next(std::string& error);
	std::chrono::nanoseconds duration() const;
	bool seek(std::chrono::nanoseconds time, std::string& error);
	bool rewind(std::string& error);
};

} // namespace video
