#pragma once
#include <algorithm>
#include <cmath>

namespace video {

// Quantize after modulation. Hysteresis holds only the current bin at
// its two boundaries, so a stepped CV can jump directly across the scale.
struct GraticuleSelector {
	int held = -1;
	int previousBase = -1;
	bool previousSkip = false;

	static float position(int base, bool skip) {
		return skip ? (std::max(base,1)-1)/3.f : base*.25f;
	}
	static int bin(float position, bool skip) {
		const int first = skip ? 1 : 0;
		return first + std::min(int(position*(5-first)),4-first);
	}
	int process(int base, bool patched, bool skip, float depth, float volts) {
		if (!patched || !std::isfinite(volts) || !std::isfinite(depth) || depth==0.f) {
			held = -1;
			return base;
		}
		const int first = skip ? 1 : 0;
		const float u = std::clamp(position(base,skip) + depth*std::clamp(volts*.1f,-1.f,1.f),0.f,1.f);
		const int next = bin(u,skip);
		if (held>=first && base==previousBase && skip==previousSkip && next!=held) {
			// 30 mV either side at full influence.
			constexpr float margin = .003f;
			const float low = float(held-first)/(5-first);
			const float high = float(held-first+1)/(5-first);
			if (u>low-margin && u<high+margin) return held;
		}
		previousBase = base;
		previousSkip = skip;
		return held = next;
	}
};
} // namespace video
