#pragma once

namespace video {

struct ClockTransport {
	dsp::SchmittTrigger edge;
	double elapsed = 0.;
	double period = 0.;
	int64_t pulse = 0;
	bool started = false;
	std::atomic<double> position{-1.};

	void restart() {
		elapsed = 0.;
		pulse = 0;
		started = false;
	}

	void process(Input& input, float sampleTime) {
		if (!input.isConnected()) {
			if (position.load(std::memory_order_relaxed) >= 0.) {
				restart();
				edge.reset();
				period = 0.;
				position.store(-1., std::memory_order_relaxed);
			}
			return;
		}
		elapsed += sampleTime;
		if (edge.process(input.getVoltage(), .1f, 1.f)) {
			if (started) {
				period = elapsed;
				++pulse;
			}
			started = true;
			elapsed = 0.;
		}
		const double fraction = started && period > 0. ? std::min(elapsed / period, .99999) : 0.;
		position.store(pulse + fraction, std::memory_order_relaxed);
	}
};

// One unit is one traversal. Retain the leg for audio interpolation.
inline double clipPhase(double pulses, int beats, bool pingPong = false) {
	return std::fmod(std::max(0., pulses) / beats, pingPong ? 2. : 1.);
}

inline double clipHead(double phase) {
	return phase > 1. ? 2. - phase : phase;
}

} // namespace video
