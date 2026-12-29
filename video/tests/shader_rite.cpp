#include <cassert>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <memory>

#include "../src/shader_rite_presets.hpp"

// Standalone unit test for production ShaderRiteAudioRing, presets (GLSL 1.20/1.30 compat),
// UTF-8 sanitizer, GLSL preprocessor, comment/#if-0/#define-safe entry-point detection,
// multi-pass .glsl parser/serializer, and bounded file reader.

int main() {
	using namespace video;

	// 1. Presets sanity + GLSL 1.20 compatibility (no integer % or ivec4 comparisons)
	const auto& presets = shaderRitePresets();
	assert(presets.size() == 10);
	const auto hud = shaderRiteDocFromPreset(8);
	ShaderRiteDoc imported;
	parseShaderRiteFile(serializeShaderRiteFile(hud), imported);
	assert(imported.imageCode == telemetryImage && imported.cvCode == telemetryCV);
	int twoPassCount = 0, cvCount = 0, soundCount = 0;
	for (int i = 0; i < int(presets.size()); ++i) {
		auto doc = shaderRiteDocFromPreset(i);
		assert(!doc.name.empty());
		assert(!doc.imageCode.empty());
		assert(hasGlslFunction(doc.imageCode, "mainImage"));
		assert(!hasGlslFunction(doc.imageCode, "main"));
		assert(doc.imageCode.find(" % ") == std::string::npos);
		assert(doc.imageCode.find("clamp(int(") == std::string::npos);
		if (doc.enabled[0]) {
			assert(!doc.bufferCode[0].empty());
			assert(hasGlslFunction(doc.bufferCode[0], "mainImage"));
			assert(doc.bufferCode[0].find(" % ") == std::string::npos);
			assert(doc.bufferCode[0].find("clamp(int(") == std::string::npos);
			++twoPassCount;
		}
		if (!doc.cvCode.empty()) {
			assert(hasGlslFunction(doc.cvCode, "mainCV"));
			assert(doc.cvCode.find(" % ") == std::string::npos);
			assert(doc.cvCode.find("clamp(int(") == std::string::npos);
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
		assert(clean.find("\xc3\xa4\xc3\xb6\xc3\xbc") != std::string::npos);
	}

	// 3. GLSL preprocessor: #version, #  version, #extension, standalone precision, NOT commenting out */ or inline code
	{
		const std::string src =
			"#  version 300 es /* inline */\n"
			"#extension GL_OES_standard_derivatives : enable\n"
			"  precision highp float; // comment\n"
			"precision mediump float; /* WebGL */\n"
			"/* precision highp float; */\n"
			"precision highp float; void helper() {}\n"
			"#version 300 es /* multi-line\n"
			"still inside comment */\n"
			"void/*entry*/mainImage(out vec4 c, in vec2 p) {\n"
			"    c = vec4(1.0);\n"
			"}\n";
		const std::string pre = preprocessUserGlsl(src);
		assert(std::count(src.begin(), src.end(), '\n') == std::count(pre.begin(), pre.end(), '\n'));
		assert(pre.find("// #  version 300 es /* inline */\n") == 0);
		assert(pre.find("// #extension GL_OES_standard_derivatives : enable\n") != std::string::npos);
		assert(pre.find("//   precision highp float; // comment\n") != std::string::npos);
		assert(pre.find("// precision mediump float; /* WebGL */\n") != std::string::npos);
		assert(pre.find("/* precision highp float; */\n") != std::string::npos);
		assert(pre.find("\nprecision highp float; void helper() {}\n") != std::string::npos);
		assert(pre.find("\n/* multi-line\nstill inside comment */\n") != std::string::npos);
		assert(hasGlslFunction(pre, "mainImage"));
		assert(!hasGlslFunction(pre, "main"));
	}

	// 4. Comment, #define, and #if 0 safe function detection
	{
		const std::string tricky =
			"// main() in line comment\n"
			"/* main() in block comment */\n"
			"#define FAKE main()\n"
			"#if 0\n"
			"void main() { gl_FragColor = vec4(0.0); }\n"
			"#endif\n"
			"float main = 1.0;\n"
			"void my_mainImage(out vec4 c) {}\n"
			"void mainImage(out vec4 fragColor, in vec2 fragCoord) { fragColor = vec4(main); }\n";
		assert(!hasGlslFunction(tricky, "main"));
		assert(hasGlslFunction(tricky, "mainImage"));
		assert(hasGlslFunction("void/*sep*/mainImage(out vec4 c, in vec2 p) {}", "mainImage"));
		assert(hasGlslFunction("void/*c*/main(){}", "main"));
		assert(hasGlslFunction("void main ( ) { gl_FragColor = vec4(1.0); }", "main"));
		assert(!hasGlslFunction("float domain = 1.0;", "main"));
		assert(hasGlslFunction("float mainCV(int ch) { return 0.5; }", "mainCV"));
	}

	// 5. Multi-pass parser: clears stale passes, handles mixed case, trailing comments, ignores /* //@cv */
	{
		ShaderRiteDoc doc = shaderRiteDocFromPreset(3); // has BufferA + CV
		doc.imageFeedback = true;
		doc.soundCode = "vec2 mainSound(int s, float t) { return vec2(0.0); }";

		// Importing a 1-pass Shadertoy file MUST clear Buffer A, CV, Sound and imageFeedback!
		parseShaderRiteFile("/*\n//@cv\n*/\nvoid mainImage(out vec4 c, in vec2 p){ c=vec4(1.0); }\n", doc);
		assert(!doc.enabled[0]);
		assert(doc.bufferCode[0].empty());
		assert(doc.cvCode.empty());
		assert(doc.soundCode.empty());
		assert(!doc.imageFeedback);
		assert(hasGlslFunction(doc.imageCode, "mainImage"));

		// Mixed-case & trailing-comment directives
		const std::string multi =
			"//@BufferA // persistent state\n"
			"void mainImage(out vec4 c, in vec2 p){ c=vec4(0.5); }\n"
			"//@Image - final pass\n"
			"void mainImage(out vec4 c, in vec2 p){ c=texture(iBufferA, p/iResolution.xy); }\n"
			"//@CV\n"
			"float mainCV(int ch){ return 0.25; }\n";
		parseShaderRiteFile(multi, doc);
		assert(doc.enabled[0]);
		assert(hasGlslFunction(doc.bufferCode[0], "mainImage"));
		assert(hasGlslFunction(doc.imageCode, "mainImage"));
		assert(hasGlslFunction(doc.cvCode, "mainCV"));
		assert(doc.soundCode.empty());

		// Deleting //@cv on disk clears doc.cvCode on reload
		const std::string withoutCv =
			"//@Image\n"
			"void mainImage(out vec4 c, in vec2 p){ c=vec4(1.0); }\n";
		parseShaderRiteFile(withoutCv, doc);
		assert(!doc.enabled[0]);
		assert(doc.bufferCode[0].empty());
		assert(doc.cvCode.empty());
		assert(hasGlslFunction(doc.imageCode, "mainImage"));
	}

	{
		auto d = shaderRiteDocFromPreset(9);
		assert(d.passes() == 5 && !d.commonCode.empty());
		d.enabled[1] = false;
		d.feedback = {true, false, false, true};
		d.imageFeedback = true;
		d.cvProbeSource = 3;
		auto saved = serializeShaderRiteFile(d);
		ShaderRiteDoc reloaded;
		reloaded.name = d.name;
		parseShaderRiteFile(saved, reloaded);
		assert(d == reloaded);
		parseShaderRiteFile("//@COMMON\nfloat f;\n//@bufferB\nb\n//@BufferD\nd\n//@image\nimg", d, nullptr, true);
		assert(d.commonCode == "float f;\n" && d.bufferCode[1] == "b\n" && !d.enabled[1]);
		assert(d.passes() == 2 && d.active(3) && d.imageFeedback && !d.feedback[2]);
		auto draft = d, live = d;
		draft.bufferCode[2] = "new C";
		draft.commonCode = "changed";
		live.feedback[3] = false;
		assert(mergeShaderEdits(d, draft, live) && live.active(2) && !live.feedback[3]);
		live.bufferCode[2] = "external C";
		assert(!mergeShaderEdits(d, draft, live));
		parseShaderRiteFile("//@shadercult 101\n//@bufferA\na\n//@image\nimg", live);
		assert(live.active(0) && !live.imageFeedback && live.cvProbeSource == 1 && live.feedback[0]);
		assert(live.commonCode.empty() && live.bufferCode[3].empty() && live.passes() == 2);
	}
	// 6. Bounded file loader: rejects missing file & oversized pass (> 64 KiB) without wiping doc
	{
		ShaderRiteDoc doc = shaderRiteDocFromPreset(0);
		std::string err;
		assert(!readShaderRiteFileBounded("nonexistent_shader_12345.glsl", doc, err));
		assert(!err.empty());
		assert(hasGlslFunction(doc.imageCode, "mainImage")); // untouched

		const auto tmpOversize = std::filesystem::temp_directory_path() / "sc_test_oversize.glsl";
		{
			std::ofstream f(tmpOversize, std::ios::binary);
			std::string big(70000, ' ');
			big += "void mainImage(out vec4 c, in vec2 p){ c=vec4(1.0); }\n";
			f.write(big.data(), std::streamsize(big.size()));
		}
		assert(!readShaderRiteFileBounded(tmpOversize.u8string(), doc, err));
		assert(err.find("64 KiB") != std::string::npos);
		assert(hasGlslFunction(doc.imageCode, "mainImage")); // untouched
		std::error_code ec;
		std::filesystem::remove(tmpOversize, ec);
	}

	// 7. Production ShaderRiteAudioRing wraparound, clamping, reset handshake
	{
		ShaderRiteAudioRing ring;
		std::vector<float> block(1024 * 4, 0.f);
		for (int i = 0; i < 1024; ++i) {
			block[i * 4 + 0] = (i == 0) ? 5.f : (i == 1 ? NAN : float(i) / 1024.f);
			block[i * 4 + 1] = -float(i) / 1024.f;
		}
		for (int rep = 0; rep < 40; ++rep) {
			ring.pushStereo(block.data(), 1024, ring.generation.load());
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
		ring.pushStereo(block.data(), 512, ring.generation.load());
		ring.requestClear();
		// Producer must not push until the consumer acknowledges the new generation
		ring.pushStereo(block.data(), 128, ring.generation.load());
		assert(ring.available() == 512);
		assert(ring.consumeClearIfPending());
		assert(ring.available() == 0);
		// Now producer can push fresh post-reset audio cleanly
		ring.pushStereo(block.data(), 256, ring.generation.load());
		assert(ring.available() == 256);
	}

	// Round trips must preserve every byte, including missing final newlines.
	for (int i = 0; i < int(presets.size()); ++i) {
		auto original = shaderRiteDocFromPreset(i);
		for (int variant = 0; variant < 2; ++variant) {
			if (variant) {
				original.enabled[0] = false;
				original.cvProbeSource = 1;
				original.imageCode += "// no newline";
			}
			auto raw = serializeShaderRiteFile(original);
			ShaderRiteDoc result;
			result.name = original.name;
			for (int round = 0; round < 4; ++round) {
				parseShaderRiteFile(raw, result);
				assert(result == original);
				assert(serializeShaderRiteFile(result) == raw);
			}
		}
	}
	{
		auto d = shaderRiteDocFromPreset(3);
		d.enabled[0] = false;
		d.imageFeedback = true;
		parseShaderRiteFile("//@bufferA\nx\n//@image\ny", d, nullptr, true);
		assert(!d.enabled[0] && d.imageFeedback);
		auto base = d, draft = d;
		draft.imageCode = "changed";
		d.cvCode = "external";
		assert(mergeShaderEdits(base, draft, d));
		assert(d.imageCode == "changed" && d.cvCode == "external");
		d.imageCode = "conflict";
		assert(!mergeShaderEdits(base, draft, d) && d.imageCode == "conflict");
	}
	{
		const auto path = std::filesystem::temp_directory_path() /
			("sc-roundtrip-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".glsl");
		std::string err;
		ShaderRiteDoc doc, loaded;
		doc.imageCode.assign(kShaderPassBytes, 'x');
		doc.cvCode = "sample";
		assert(writeShaderRiteFile(path.u8string(), doc, err));
		assert(readShaderRiteFileBounded(path.u8string(), loaded, err) && loaded == doc);
		doc.cvCode.assign(kShaderPassBytes, 'y');
		doc.soundCode = doc.commonCode = doc.cvCode;
		doc.bufferCode.fill(doc.cvCode);
		doc.enabled.fill(true);
		doc.feedback = {true, false, true, false};
		doc.cvProbeSource = 4;
		assert(writeShaderRiteFile(path.u8string(), doc, err));
		auto tooBig = doc;
		tooBig.cvCode += 'z';
		assert(!writeShaderRiteFile(path.u8string(), tooBig, err));
		tooBig.cvCode.clear();
		tooBig.imageCode += 'z';
		assert(!writeShaderRiteFile(path.u8string(), tooBig, err));
		assert(readShaderRiteFileBounded(path.u8string(), loaded, err) && loaded == doc);
		std::filesystem::remove(path);
	}
	assert(hasGlslFunction("#if 0 || 1\nvoid mainImage(){}\n#endif", "mainImage"));
	{
		ShaderRiteAudioRing ring;
		float samples[4] = { .25f, -.25f };
		auto old = ring.generation.load();
		ring.requestClear();
		assert(ring.consumeClearIfPending());
		assert(!ring.pushStereo(samples, 1, old));
		assert(!ring.available());
		// Simulate a clear between the producer's final check and publication.
		ring.tags[0] = old;
		ring.writePos.store(1);
		float l, r;
		assert(!ring.popStereo(l, r));
		assert(ring.pushStereo(samples, 1, ring.generation.load()));
		assert(ring.popStereo(l, r) && l == .25f && r == -.25f);
		for (int rate : {44100, 48000, 96000, 192000})
			for (int fps : {10, 15, 24, 30, 60}) {
				const auto target = ring.target(float(rate), 1. / fps);
				assert(target >= uint32_t(std::ceil(double(rate) / fps)));
				assert(target + ring.chunk <= ring.kCap);
			}
	}
	// Race real in-flight blocks against repeated resets. Each generation carries
	// a distinct, exactly representable stereo pair.
	{
		auto ring = std::make_unique<ShaderRiteAudioRing>();
		std::atomic<bool> stop{false};
		std::thread producer([&] {
			float block[4096]{};
			while (!stop.load()) {
				const auto gen = ring->generation.load();
				if (ring->isClearPending() || ring->freeSpace() < 1024) {
					std::this_thread::yield();
					continue;
				}
				for (int i = 0; i < 1024; ++i) {
					block[4*i] = float(gen % 997) / 1024;
					block[4*i+1] = -block[4*i];
				}
				ring->pushStereo(block, 1024, gen);
			}
		});
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
		for (unsigned gen = 0; gen < 1000; ++gen) {
			if (gen) {
				ring->requestClear();
				const bool cleared = ring->consumeClearIfPending();
				assert(cleared);
			}
			for (int n = 0; n < 1131;) {
				float l, r;
				if (!ring->popStereo(l, r)) {
					if (std::chrono::steady_clock::now() > deadline) std::abort();
					std::this_thread::yield();
					continue;
				}
				assert(l == float(gen % 997) / 1024 && r == -l);
				++n;
			}
		}
		stop.store(true);
		producer.join();
	}
	std::cout << "PASS: Shader Rite presets, GLSL, file round trips, conflicts, bounds, reset generations and refill targets\n";
	return 0;
}
