#pragma once

namespace video {

// The engine publishes a tagged history. The render thread can copy it without
// locking or reading an overwritten slot as if it were the requested sample.
struct BrokenFmAudio {
	static constexpr Size size{1024, 16};
	static constexpr unsigned length = size.width * size.height;
	using Samples = std::array<uint16_t, length>;

	std::array<std::atomic<uint64_t>, length> samples{};
	std::atomic<uint64_t> head{0};
	uint64_t sequence = 0;
	unsigned contiguous = 0;

	void record(Input& input) {
		if (!input.isConnected()) {
			if (contiguous) {
				contiguous = 0;
				head.store(0, std::memory_order_release);
			}
			return;
		}
		const float voltage = input.getVoltage();
		const float level = std::isfinite(voltage) ? clamp(0.5f + 0.1f * voltage, 0.f, 1.f) : 0.5f;
		const auto sample = static_cast<uint16_t>(std::round(level * 65535.f));
		++sequence;
		contiguous = std::min(contiguous + 1, length);
		samples[sequence % length].store((sequence << 16) | sample, std::memory_order_relaxed);
		head.store((sequence << 16) | contiguous, std::memory_order_release);
	}

	bool snapshot(Samples& output) const {
		const uint64_t published = head.load(std::memory_order_acquire);
		const unsigned count = published & 0xffff;
		if (!count)
			return false;
		uint64_t sequence = (published >> 16) - count + 1;
		std::fill_n(output.begin(), length - count, uint16_t{32768});
		for (unsigned i = length - count; i < length; ++i, ++sequence) {
			const uint64_t tagged = samples[sequence % length].load(std::memory_order_relaxed);
			output[i] = tagged >> 16 == sequence ? static_cast<uint16_t>(tagged) : uint16_t{32768};
		}
		return true;
	}
};

struct BrokenFmAudioTexture {
	BrokenFmAudio::Samples transfer;
	Texture texture;

	~BrokenFmAudioTexture() { release(); }

	void release() {
		if (texture.id)
			glDeleteTextures(1, &texture.id);
		texture = {};
	}

	Texture upload(const BrokenFmAudio& audio) {
		if (!audio.snapshot(transfer))
			return {};
		glActiveTexture(GL_TEXTURE0);
		if (!texture.id) {
			texture.size = BrokenFmAudio::size;
			glGenTextures(1, &texture.id);
			glBindTexture(GL_TEXTURE_2D, texture.id);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, texture.size.width, texture.size.height,
				0, GL_RED, GL_UNSIGNED_SHORT, transfer.data());
		} else {
			glBindTexture(GL_TEXTURE_2D, texture.id);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, texture.size.width, texture.size.height,
				GL_RED, GL_UNSIGNED_SHORT, transfer.data());
		}
		return texture;
	}
};

} // namespace video
