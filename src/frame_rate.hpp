#pragma once

namespace video {

struct FrameRate {
	int numerator = 30;
	int denominator = 1;

	constexpr double fps() const { return static_cast<double>(numerator) / denominator; }

	constexpr bool operator==(FrameRate other) const {
		return numerator == other.numerator && denominator == other.denominator;
	}
};

} // namespace video
