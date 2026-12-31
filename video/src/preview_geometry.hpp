#pragma once

#include "resolution.hpp"
#include <algorithm>
#include <cmath>

namespace video {
namespace previewWindow {

struct Rect {
	int x = 0, y = 0, w = 0, h = 0;

	long long overlap(Rect b) const {
		const int width = std::min(x + w, b.x + b.w) - std::max(x, b.x);
		const int height = std::min(y + h, b.y + b.h) - std::max(y, b.y);
		return 1LL * std::max(0, width) * std::max(0, height);
	}
};

enum Edge { Left = 1, Right = 2, Top = 4, Bottom = 8 };

inline int edges(int x, int y, int w, int h, int margin) {
	if (x < 0 || y < 0 || x >= w || y >= h)
		return 0;
	return (x < margin ? Left : x >= w - margin ? Right : 0)
		| (y < margin ? Top : y >= h - margin ? Bottom : 0);
}

inline Rect drag(Rect start, int edge, int dx, int dy, Size canvas) {
	if (!edge)
		return {start.x + dx, start.y + dy, start.w, start.h};
	if (canvas.width < 1 || canvas.height < 1)
		return start;
	const double ratio = double(canvas.width) / canvas.height;
	const double dw = edge & Left ? -dx : dx;
	const double dh = edge & Top ? -dy : dy;
	double width = start.w + dw;
	if (!(edge & (Left | Right)))
		width = (start.h + dh) * ratio;
	else if (edge & (Top | Bottom))
		width = (width * ratio + start.h + dh) / (ratio * ratio + 1) * ratio;
	// Keep the opposite corner fixed, or centre the perpendicular axis.
	width = std::min(std::max({width, 160., 72. * ratio}), 16384. * std::min(1., ratio));
	const int w = std::max(1, int(std::round(width)));
	const int h = std::max(1, int(std::round(width / ratio)));
	return {start.x + (edge & Left ? start.w - w : edge & Right ? 0 : (start.w - w) / 2),
		start.y + (edge & Top ? start.h - h : edge & Bottom ? 0 : (start.h - h) / 2), w, h};
}

// Fit the project canvas first, then letterbox the input within it.
inline Size fit(Size framebuffer, Size canvas, Size source) {
	if (framebuffer.width < 1 || framebuffer.height < 1 || canvas.width < 1 || canvas.height < 1 ||
		source.width < 1 || source.height < 1)
		return {1, 1};
	const double scale = std::min(double(framebuffer.width) / canvas.width, double(framebuffer.height) / canvas.height)
		* std::min(double(canvas.width) / source.width, double(canvas.height) / source.height);
	return {std::max(1, int(std::round(source.width * scale))),
		std::max(1, int(std::round(source.height * scale)))};
}

} // namespace previewWindow
} // namespace video
