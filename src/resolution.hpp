#pragma once

#include <array>
#include <charconv>
#include <string_view>

namespace video {

struct Size {
	int width = 0;
	int height = 0;

	bool operator==(Size other) const { return width == other.width && height == other.height; }
	bool operator!=(Size other) const { return !(*this == other); }
	double megapixels() const { return static_cast<double>(width) * height / 1'000'000.0; }
};

struct Preset {
	const char* ratio;
	Size size;
};

constexpr std::array presets{
	Preset{"16:9", {1280, 720}}, Preset{"16:9", {1920, 1080}}, Preset{"16:9", {3840, 2160}},
	Preset{"9:16", {720, 1280}}, Preset{"9:16", {1080, 1920}}, Preset{"9:16", {2160, 3840}},
	Preset{"4:3", {640, 480}}, Preset{"4:3", {1440, 1080}},
	Preset{"3:2", {960, 640}}, Preset{"3:2", {1620, 1080}},
	Preset{"1:1", {720, 720}}, Preset{"1:1", {1080, 1080}}, Preset{"1:1", {2160, 2160}},
	Preset{"21:9", {1680, 720}}, Preset{"21:9", {2520, 1080}},
};

constexpr int freeMode = presets.size();
constexpr int dimensionLimit = 4096;

inline int parseDimension(std::string_view text) {
	int value = 0;
	const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
	if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || value < 1 || value > dimensionLimit)
		return 0;
	return value;
}

} // namespace video
