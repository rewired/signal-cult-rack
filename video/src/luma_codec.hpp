#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace video::luma {
constexpr int width = 48, height = 27, count = width * height, margin = 216;
enum Mode { Legacy, Raster, Mono, Raw, Distributed, Adaptive, Waveform, Phase };
constexpr int phaseIndex(int64_t frame, int delay = 0) {
	return int((frame % count + count - delay) % count);
}
constexpr int offset(int block, int cell) {
	return (height * 4 - 1 - (block / width * 4 + cell / 4)) * (width * 4)
		+ block % width * 4 + cell % 4;
}
using Block = std::array<float, 16>;

// The same row order as the simulation: Sylvester-Hadamard without DC
// and the pixel checkerboard (row 5), followed by the Helmert transpose.
struct Codec {
	float matrix[15][16]{};
	float scale = 0;
	Codec() {
		int row = 0;
		for (int k = 1; k < 16; ++k) {
			if (k == 5) continue;
			const float s = .25f / std::sqrt(float((row + 1) * (row + 2)));
			for (int j = 0; j < 16; ++j) {
				int bits = j & k;
				bool odd = false;
				while (bits) { odd = !odd; bits &= bits - 1; }
				const float v = odd ? -s : s;
				for (int i = 0; i <= row; ++i) matrix[i][j] += v;
				matrix[row + 1][j] -= (row + 1) * v;
			}
			++row;
		}
		for (auto& m : matrix) {
			float norm = 0;
			for (float v : m) norm += std::abs(v);
			scale = std::max(scale, norm);
		}
	}
	Block encode(const Block& x) const {
		Block out{};
		for (float v : x) out[0] += v / 16.f;
		for (int i = 0; i < 15; ++i) {
			float v = 0;
			for (int j = 0; j < 16; ++j) v += matrix[i][j] * x[j];
			out[i+1] = v / scale;
		}
		return out;
	}
	Block decode(const Block& x) const {
		Block out;
		// Bound the inverse transform before accumulation, including the
        // geometry decoder and the direct polyphonic path.
        auto safe = [](float v) { return std::isfinite(v) ? std::clamp(v, -80.f, 80.f) : 0.f; };
        out.fill(safe(x[0]));
		for (int i = 0; i < 15; ++i)
			for (int j = 0; j < 16; ++j)
				out[j] += scale * safe(x[i+1]) * matrix[i][j];
		return out;
	}
};
inline const Codec codec{};
struct Picture {
	unsigned generation = 0;
	int mode = 0, channels = 0;
	std::array<Block, count> blocks{};
};
inline void encodePixels(Picture& next,const float* readPixels,int selected) {
	for (int i=0;i<luma::count;++i) {
		luma::Block block;
		for (int c=0;c<16;++c) {
			float v = readPixels[luma::offset(i,c)];
			block[c] = std::isfinite(v) ? 10.f*std::clamp(v,0.f,1.f)-5.f : 0.f;
		}
		if (selected==luma::Distributed) block=luma::codec.encode(block);
		if (selected==luma::Mono) {
			float avg=0.f;
			for (float v : block) avg+=v/16.f;
			block[0]=avg;
		}
		next.blocks[i]=block;
	}
}
struct Window {
	unsigned generation = 0;
	int mode = 0;
	std::array<float, count + 2 * margin> data{};
};
} // namespace video::luma
