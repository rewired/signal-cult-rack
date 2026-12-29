#pragma once

#include "style.hpp"
#include "capture_clock.hpp"
#include <sc/ui.hpp>
#include <dsp/fft.hpp>

namespace video {

// Left of the host. Expander messages carry one sample, never a module pointer.
struct RiteSample {
	int64_t frame = -2;
	int64_t source = -1;
	float stereo[2]{};
	float gates[6]{};
};

struct ShaderRiteAudio : StyledModule {
	enum { LEFT, RIGHT, CLOCK, INPUTS = CLOCK + 6 };
	ShaderRiteAudio() {
		config(0, INPUTS, 0, 0);
		configInput(LEFT, "Left / mono audio");
		configInput(RIGHT, "Right audio");
		configInput(CLOCK, "Clock (one pulse per beat)");
		for (int i = 1; i < 6; ++i)
			configInput(CLOCK + i, string::f("Gate %d", i));
	}
	void onExpanderChange(const ExpanderChangeEvent& e) override {
		StyledModule::onExpanderChange(e);
		routingChanged();
	}
	void process(const ProcessArgs& args) override {
		auto* host = rightExpander.module;
		if (!host || !host->model || host->model->plugin != pluginInstance ||
			host->model->slug != "ShaderRite" || !host->leftExpander.producerMessage) return;
		auto& msg = *static_cast<RiteSample*>(host->leftExpander.producerMessage);
		msg.frame = args.frame;
		msg.source = id;
		msg.stereo[0] = inputs[LEFT].getVoltage();
		msg.stereo[1] = inputs[RIGHT].getNormalVoltage(msg.stereo[0]);
		for (int i = 0; i < 6; ++i) msg.gates[i] = inputs[CLOCK+i].getVoltage();
		host->leftExpander.messageFlipRequested = true;
	}
};

struct ShaderRiteAudioPanel : Panel {
	explicit ShaderRiteAudioPanel(ShaderRiteAudio* m) : Panel(m, 12, "Shader Rite Audio") {
		const char* labels[] = {"L / MONO", "R", "CLOCK · 1 PPQN", "GATE 1", "GATE 2", "GATE 3", "GATE 4", "GATE 5"};
		addChild(new Section({{inset, 46.f}, {156.f, 66.f}}, Section::Controls, 2));
		addChild(new Section({{inset, 119.f}, {156.f, 99.f}}, Section::Controls, 3));
		addChild(new Section({{inset, 225.f}, {156.f, 99.f}}, Section::Controls, 3));
		for (int i = 0; i < 8; ++i) {
			float y = 62.5f + 33.f*i + (i >= 2 ? 7.f : 0.f) + (i >= 5 ? 7.f : 0.f);
			addInput(createInputCentered<CvPort>({31.f, y}, m, i));
			addChild(new Caption({51.f, y}, labels[i], NVG_ALIGN_LEFT));
		}
		addChild(new Caption({90.f, 340.f}, "SHADER RITE  >"));
	}
};

// Upper 32 bits of cursor count valid samples, lower 32 bits identify the next slot.
// An extra margin beyond the waveform window allows delayed capture reads.
struct RiteHistory {
	static constexpr unsigned capacity = 1u << 18;
	static_assert(std::atomic<uint64_t>::is_always_lock_free);
	std::unique_ptr<std::atomic<uint64_t>[]> samples{new std::atomic<uint64_t>[capacity]()};
	TimedValue<uint64_t> cursor;
	TimedValue<float> bpm;
	TimedValue<int> beat;
	TimedValue<float> gates[6];
	sc::SchmittGate triggers[6];
	unsigned next = 0, count = 0, lastBeat = 0;
	int64_t source = -1;
	float rate = 0.f;
	bool clocked = false, paused = false;

	void clear() {
		count = 0;
		source = -1;
		clocked = paused = false;
		cursor.store(0, std::memory_order_release);
		bpm.store(0, std::memory_order_relaxed);
		beat.store(0, std::memory_order_relaxed);
		for (auto& t : triggers) t.reset();
		for (auto& g : gates) g.store(0, std::memory_order_relaxed);
	}
	static uint16_t encode(float v) {
		return uint16_t(int(std::clamp(std::isfinite(v) ? v * .2f : 0.f, -1.f, 1.f) * 32767));
	}
	void push(const RiteSample& msg, float sr) {
		if (source != msg.source || rate != sr) clear();
		source = msg.source;
		rate = sr;
		for (int i = 0; i < 6; ++i) {
			const bool edge = triggers[i].process(msg.gates[i]);
			if (i == 0 && (edge || (!clocked && triggers[i].isHigh()))) {
				// Ignore the partial interval across HOLD. Keep the last valid tempo
				// until the next complete pair of clock edges.
				if (clocked && !paused) bpm.store(60.f * sr / (next - lastBeat), std::memory_order_relaxed);
				paused = false;
				lastBeat = next;
				clocked = true;
				beat.store(beat.live.load(std::memory_order_relaxed) % 16 + 1, std::memory_order_relaxed);
			}
			const float prev = gates[i].live.load(std::memory_order_relaxed);
			gates[i].store(triggers[i].isHigh() ? 1.f : std::max(0.f, prev - 6.f/sr), std::memory_order_relaxed);
		}
		if (clocked && !triggers[0].isHigh() && next - lastBeat > 4.f * sr) {
			clocked = false;
			bpm.store(0, std::memory_order_relaxed);
		}
		const uint64_t data = (uint64_t(next) << 32) | (uint64_t(encode(msg.stereo[1])) << 16) | encode(msg.stereo[0]);
		samples[next % capacity].store(data, std::memory_order_release);
		++next;
		count = std::min(capacity, count + 1);
		cursor.store((uint64_t(count) << 32) | next, std::memory_order_release);
	}
	void sampleAt(int64_t frame) {
		cursor.sampleAt(frame);
		bpm.sampleAt(frame);
		beat.sampleAt(frame);
		for (auto& g : gates) g.sampleAt(frame);
	}
};

// GPU rows: signed stereo samples, stereo magnitudes, stereo peak history.
// Index zero is the newest sample or DC. Analysis runs only on the rendering thread.
struct RiteAnalysis {
	static constexpr int width = 1024, n = 2 * width;
	dsp::RealFFT fft{n};
	float pixels[3][width][4]{};
	float peak[2]{}, rms[2]{};
	alignas(16) float window[n], input[2][n], bins[2*n];
	RiteAnalysis() {
		for (int i = 0; i < n; ++i) window[i] = .5f - .5f * std::cos(6.28318530718f * i/n);
	}
	bool update(const RiteHistory& h, uint64_t cursor, float sr) {
		const unsigned end = unsigned(cursor), valid = unsigned(cursor >> 32);
		const unsigned span = std::clamp(unsigned(sr), unsigned(n), 192000u);
		std::memset(pixels, 0, sizeof(pixels));
		std::fill_n(peak, 2, 0.f);
		std::fill_n(rms, 2, 0.f);
		for (unsigned i = 0; i < span; ++i) {
			const unsigned pos = end - 1 - i;
			const uint64_t pair = i < valid ? h.samples[pos % RiteHistory::capacity].load(std::memory_order_acquire) : 0;
			if (i < valid && unsigned(pair >> 32) != pos) return false;
			if (i >= valid && i >= n) break;
			for (int c = 0; c < 2; ++c) {
				const float v = int16_t(pair >> (16*c)) / 32767.f;
				auto& p = pixels[2][i * width / span][c];
				p = std::max(p, std::abs(v));
				if (i < width) pixels[0][i][c] = v;
				if (i < n) {
					input[c][i] = v * window[i];
					peak[c] = std::max(peak[c], std::abs(v));
					rms[c] += v*v;
				}
			}
		}
		for (int c = 0; c < 2; ++c) {
			rms[c] = std::sqrt(rms[c] / n);
			fft.rfft(input[c], bins);
			pixels[1][0][c] = std::abs(bins[0]) * (2.f/n);
			for (int k = 1; k < width; ++k)
				pixels[1][k][c] = std::hypot(bins[2*k], bins[2*k+1]) * (4.f/n);
		}
		return true;
	}
};

} // namespace video
