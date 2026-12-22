#include <cassert>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "../src/shader_cult_presets.hpp"

// Standalone unit test for production ShaderCultAudioRing, presets (GLSL 1.20/1.30 compat),
// UTF-8 sanitizer, GLSL preprocessor, comment/#if-0/#define-safe entry-point detection,
// multi-pass .glsl parser/serializer, and bounded file reader.

int main() {
	using namespace video;

	// 1. Presets sanity + GLSL 1.20 compatibility (no integer % or ivec4 comparisons)
	const auto& presets = shaderCultPresets();
	assert(presets.size() == 8);
	int twoPassCount = 0, cvCount = 0, soundCount = 0;
	for (int i = 0; i < int(presets.size()); ++i) {
		auto doc = shaderCultDocFromPreset(i);
		assert(!doc.name.empty());
		assert(!doc.imageCode.empty());
		assert(hasGlslFunction(doc.imageCode, "mainImage"));
		assert(!hasGlslFunction(doc.imageCode, "main"));
		assert(doc.imageCode.find(" % ") == std::string::npos);
		assert(doc.imageCode.find("clamp(int(") == std::string::npos);
		if (doc.bufferAEnabled) {
			assert(!doc.bufferACode.empty());
			assert(hasGlslFunction(doc.bufferACode, "mainImage"));
			assert(doc.bufferACode.find(" % ") == std::string::npos);
			assert(doc.bufferACode.find("clamp(int(") == std::string::npos);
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
		ShaderCultDoc doc = shaderCultDocFromPreset(3); // has BufferA + CV
		doc.imageFeedback = true;
		doc.soundCode = "vec2 mainSound(int s, float t) { return vec2(0.0); }";

		// Importing a 1-pass Shadertoy file MUST clear Buffer A, CV, Sound and imageFeedback!
		parseShaderCultFile("/*\n//@cv\n*/\nvoid mainImage(out vec4 c, in vec2 p){ c=vec4(1.0); }\n", doc);
		assert(!doc.bufferAEnabled);
		assert(doc.bufferACode.empty());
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
		parseShaderCultFile(multi, doc);
		assert(doc.bufferAEnabled);
		assert(hasGlslFunction(doc.bufferACode, "mainImage"));
		assert(hasGlslFunction(doc.imageCode, "mainImage"));
		assert(hasGlslFunction(doc.cvCode, "mainCV"));
		assert(doc.soundCode.empty());

		// Deleting //@cv on disk clears doc.cvCode on reload
		const std::string withoutCv =
			"//@Image\n"
			"void mainImage(out vec4 c, in vec2 p){ c=vec4(1.0); }\n";
		parseShaderCultFile(withoutCv, doc);
		assert(!doc.bufferAEnabled);
		assert(doc.bufferACode.empty());
		assert(doc.cvCode.empty());
		assert(hasGlslFunction(doc.imageCode, "mainImage"));
	}

	// 6. Bounded file loader: rejects missing file & oversized pass (> 64 KiB) without wiping doc
	{
		ShaderCultDoc doc = shaderCultDocFromPreset(0);
		std::string err;
		assert(!readShaderCultFileBounded("nonexistent_shader_12345.glsl", doc, err));
		assert(!err.empty());
		assert(hasGlslFunction(doc.imageCode, "mainImage")); // untouched

		const auto tmpOversize = std::filesystem::temp_directory_path() / "sc_test_oversize.glsl";
		{
			std::ofstream f(tmpOversize, std::ios::binary);
			std::string big(70000, ' ');
			big += "void mainImage(out vec4 c, in vec2 p){ c=vec4(1.0); }\n";
			f.write(big.data(), std::streamsize(big.size()));
		}
		assert(!readShaderCultFileBounded(tmpOversize.u8string(), doc, err));
		assert(err.find("64 KiB") != std::string::npos);
		assert(hasGlslFunction(doc.imageCode, "mainImage")); // untouched
		std::error_code ec;
		std::filesystem::remove(tmpOversize, ec);
	}

	// 7. Production ShaderCultAudioRing wraparound, clamping, clearPending race guard
	{
		ShaderCultAudioRing ring;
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
		// Producer must not push while clearPending is armed
		ring.pushStereo(block.data(), 128);
		assert(ring.available() == 512);
		assert(ring.consumeClearIfPending());
		assert(ring.available() == 0);
		// Now producer can push fresh post-reset audio cleanly
		ring.pushStereo(block.data(), 256);
		assert(ring.available() == 256);
	}

	std::cout << "PASS: ShaderCult Round-3 unit tests (GLSL 1.20/1.30, UTF-8, preprocessor, block-comment tokens, directives, bounded I/O, production audio ring)\n";
	return 0;
}
