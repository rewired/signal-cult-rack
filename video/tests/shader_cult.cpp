#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

#include "../src/shader_cult_presets.hpp"

// Standalone unit test for Shader Cult presets, UTF-8 sanitizer, GLSL preprocessor,
// comment-safe entry-point detection, multi-pass .glsl parser/serializer, and stereo audio ring buffer.

struct TestAudioRing {
	static constexpr uint32_t kCap = 16384;
	static constexpr uint32_t kMask = kCap - 1;
	float left[kCap]{};
	float right[kCap]{};
	std::atomic<uint32_t> writePos{0};
	std::atomic<uint32_t> readPos{0};
	std::atomic<bool> clearPending{false};

	uint32_t available() const {
		return writePos.load(std::memory_order_acquire) - readPos.load(std::memory_order_relaxed);
	}
	uint32_t freeSpace() const {
		return kCap - (writePos.load(std::memory_order_relaxed) - readPos.load(std::memory_order_acquire));
	}
	void requestClear() { clearPending.store(true, std::memory_order_release); }
	void pushStereo(const float* rgbaPixels, uint32_t count) {
		uint32_t w = writePos.load(std::memory_order_relaxed);
		const uint32_t r = readPos.load(std::memory_order_acquire);
		const uint32_t space = kCap - (w - r);
		const uint32_t n = std::min(count, space);
		for (uint32_t i = 0; i < n; ++i) {
			float l = rgbaPixels[i * 4 + 0];
			float rv = rgbaPixels[i * 4 + 1];
			if (!std::isfinite(l)) l = 0.f;
			if (!std::isfinite(rv)) rv = 0.f;
			left[(w + i) & kMask] = std::clamp(l, -1.f, 1.f);
			right[(w + i) & kMask] = std::clamp(rv, -1.f, 1.f);
		}
		writePos.store(w + n, std::memory_order_release);
	}
	bool popStereo(float& l, float& r) {
		if (clearPending.exchange(false, std::memory_order_acquire)) {
			readPos.store(writePos.load(std::memory_order_acquire), std::memory_order_release);
			l = 0.f;
			r = 0.f;
			return false;
		}
		const uint32_t rp = readPos.load(std::memory_order_relaxed);
		const uint32_t wp = writePos.load(std::memory_order_acquire);
		if (rp == wp) return false;
		l = left[rp & kMask];
		r = right[rp & kMask];
		readPos.store(rp + 1, std::memory_order_release);
		return true;
	}
};

int main() {
	using namespace video;

	// 1. Presets sanity
	const auto& presets = shaderCultPresets();
	assert(presets.size() == 8);
	int twoPassCount = 0, cvCount = 0, soundCount = 0;
	for (int i = 0; i < int(presets.size()); ++i) {
		auto doc = shaderCultDocFromPreset(i);
		assert(!doc.name.empty());
		assert(!doc.imageCode.empty());
		assert(hasGlslFunction(doc.imageCode, "mainImage"));
		assert(!hasGlslFunction(doc.imageCode, "main"));
		if (doc.bufferAEnabled) {
			assert(!doc.bufferACode.empty());
			assert(hasGlslFunction(doc.bufferACode, "mainImage"));
			++twoPassCount;
		}
		if (!doc.cvCode.empty()) {
			assert(hasGlslFunction(doc.cvCode, "mainCV"));
			++cvCount;
		}
		if (!doc.soundCode.empty()) {
			assert(hasGlslFunction(doc.soundCode, "mainSound"));
			++soundCount;
		}
	}
	assert(twoPassCount >= 2);
	assert(cvCount >= 2);
	assert(soundCount >= 2);

	// 2. UTF-8 sanitization (BOM, CRLF, NUL, invalid Latin-1 umlaut, valid multi-byte UTF-8)
	{
		bool invalid = false;
		std::string latin1 = "\xef\xbb\xbf// Gr\xf6\xdf" "e\r\n";
		latin1.push_back('\0');
		latin1 += "vec3 c = vec3(1.0); // \xc3\xa4\xc3\xb6\xc3\xbc\n";
		std::string clean = sanitizeShaderUtf8(latin1, &invalid);
		assert(invalid);
		assert(clean.find('\r') == std::string::npos);
		assert(clean.find('\0') == std::string::npos);
		assert(clean.find("// Gr??e\n") != std::string::npos);
		assert(clean.find("\xc3\xa4\xc3\xb6\xc3\xbc") != std::string::npos); // valid UTF-8 preserved
	}

	// 3. GLSL preprocessor strips #version & precision while keeping exact line count
	{
		const std::string src = "#version 300 es\n  precision highp float;\nvoid mainImage(out vec4 c, in vec2 p) {\n    c = vec4(1.0);\n}\n";
		const std::string pre = preprocessUserGlsl(src);
		assert(std::count(src.begin(), src.end(), '\n') == std::count(pre.begin(), pre.end(), '\n'));
		assert(pre.find("// #version 300 es\n") == 0);
		assert(pre.find("//   precision highp float;\n") != std::string::npos);
		assert(hasGlslFunction(pre, "mainImage"));
		assert(!hasGlslFunction(pre, "main"));
	}

	// 4. Comment-safe function detection (Shadertoy shaders with "main" in comments or variables!)
	{
		const std::string withComments =
			"// main entry point for Shadertoy\n"
			"/* calls main() internally */\n"
			"float main = 1.0;\n"
			"void my_mainImage(out vec4 c) {}\n"
			"void mainImage(out vec4 fragColor, in vec2 fragCoord) { fragColor = vec4(main); }\n";
		assert(!hasGlslFunction(withComments, "main"));
		assert(hasGlslFunction(withComments, "mainImage"));
		assert(hasGlslFunction("void main ( ) { gl_FragColor = vec4(1.0); }", "main"));
		assert(!hasGlslFunction("float domain = 1.0;", "main"));
		assert(hasGlslFunction("float mainCV(int ch) { return 0.5; }", "mainCV"));
	}

	// 5. Multi-pass round-trip (Buffer A + Image + CV + Sound)
	{
		ShaderCultDoc orig = shaderCultDocFromPreset(3);
		orig.soundCode = "vec2 mainSound(int samp, float time) { return vec2(0.0); }\n";
		const std::string text = serializeShaderCultFile(orig);
		assert(text.find("//@bufferA") != std::string::npos);
		assert(text.find("//@image") != std::string::npos);
		assert(text.find("//@cv") != std::string::npos);
		assert(text.find("//@sound") != std::string::npos);

		ShaderCultDoc parsed;
		parseShaderCultFile(text, parsed);
		assert(parsed.bufferAEnabled);
		assert(hasGlslFunction(parsed.bufferACode, "mainImage"));
		assert(hasGlslFunction(parsed.imageCode, "mainImage"));
		assert(hasGlslFunction(parsed.cvCode, "mainCV"));
		assert(hasGlslFunction(parsed.soundCode, "mainSound"));
	}

	// 6. Lock-free audio ring wraparound, clamping & reset
	{
		TestAudioRing ring;
		std::vector<float> block(1024 * 4, 0.f);
		for (int i = 0; i < 1024; ++i) {
			block[i * 4 + 0] = (i == 0) ? 5.f : (i == 1 ? NAN : float(i) / 1024.f);
			block[i * 4 + 1] = -float(i) / 1024.f;
		}
		for (int rep = 0; rep < 20; ++rep) {
			ring.pushStereo(block.data(), 1024);
			assert(ring.available() == 1024);
			for (int i = 0; i < 1024; ++i) {
				float l = 99.f, r = 99.f;
				assert(ring.popStereo(l, r));
				if (i == 0) assert(l == 1.f);
				else if (i == 1) assert(l == 0.f);
				else assert(std::fabs(l - float(i) / 1024.f) < 1e-6f);
				assert(std::fabs(r + float(i) / 1024.f) < 1e-6f);
			}
			assert(ring.available() == 0);
		}
		ring.pushStereo(block.data(), 512);
		ring.requestClear();
		float l = 1.f, r = 1.f;
		assert(!ring.popStereo(l, r));
		assert(ring.available() == 0);
	}

	std::cout << "PASS: ShaderCult unit tests (presets, UTF-8, GLSL preprocess, comments, multi-pass, audio ring)\n";
	return 0;
}
