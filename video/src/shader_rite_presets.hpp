#pragma once

#include "telemetry.glsl.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <chrono>

namespace video {

// Lock-free SPSC stereo ring buffer for GPU mainSound() -> audio thread playback.
// Kept header-only without Rack dependencies so production code is directly unit-tested.
struct ShaderRiteAudioRing {
	static constexpr uint32_t kCap = 32768; // enough for a 100 ms frame at 192 kHz plus jitter
	static constexpr uint32_t kMask = kCap - 1;
	float left[kCap]{};
	float right[kCap]{};
	std::atomic<uint32_t> writePos{0};
	std::atomic<uint32_t> readPos{0};
	std::atomic<uint32_t> generation{0}, acknowledged{0};
	// Each published slot carries its generation, including a write that races a clear.
	uint32_t tags[kCap]{};
	static constexpr uint32_t chunk = 1024;
	static uint32_t target(float rate, double interval) {
		const double seconds = std::clamp(interval * 1.4, .085, .5);
		return std::clamp(uint32_t(std::ceil(rate * seconds)), 4096u, kCap - chunk);
	}

	// Producer-side queries (GL thread owns writePos, acquires consumer's readPos).
	uint32_t available() const {
		return writePos.load(std::memory_order_relaxed) - readPos.load(std::memory_order_acquire);
	}
	uint32_t freeSpace() const {
		return kCap - available();
	}
	bool isClearPending() const {
		return generation.load(std::memory_order_acquire) != acknowledged.load(std::memory_order_acquire);
	}
	void requestClear() {
		generation.fetch_add(1, std::memory_order_release);
	}
	bool consumeClearIfPending() {
		const auto gen = generation.load(std::memory_order_acquire);
		if (acknowledged.load(std::memory_order_relaxed) == gen) return false;
		readPos.store(writePos.load(std::memory_order_acquire), std::memory_order_release);
		acknowledged.store(gen, std::memory_order_release);
		return true;
	}
	bool pushStereo(const float* rgbaPixels, uint32_t count, uint32_t gen) {
		if (gen != generation.load(std::memory_order_acquire) ||
			gen != acknowledged.load(std::memory_order_acquire)) return false;
		uint32_t w = writePos.load(std::memory_order_relaxed);
		const uint32_t r = readPos.load(std::memory_order_acquire);
		const uint32_t space = kCap - (w - r);
		const uint32_t n = std::min(count, space);
		for (uint32_t i = 0; i < n; ++i) {
			float l = rgbaPixels[i * 4 + 0];
			float rv = rgbaPixels[i * 4 + 1];
			if (!std::isfinite(l)) l = 0.f;
			if (!std::isfinite(rv)) rv = 0.f;
			tags[(w + i) & kMask] = gen;
			left[(w + i) & kMask] = std::clamp(l, -1.f, 1.f);
			right[(w + i) & kMask] = std::clamp(rv, -1.f, 1.f);
		}
		if (gen != generation.load(std::memory_order_acquire)) return false;
		writePos.store(w + n, std::memory_order_release);
		return n == count;
	}
	// Consumer acknowledges clears once per engine step, including hold and bypass.
	bool popStereo(float& l, float& r) {
		const uint32_t rp = readPos.load(std::memory_order_relaxed);
		const uint32_t wp = writePos.load(std::memory_order_acquire);
		if (rp == wp) return false;
		if (tags[rp & kMask] != generation.load(std::memory_order_acquire)) {
			readPos.store(rp + 1, std::memory_order_release);
			return false;
		}
		l = left[rp & kMask];
		r = right[rp & kMask];
		readPos.store(rp + 1, std::memory_order_release);
		return true;
	}
};

// Sanitize arbitrary bytes to valid UTF-8 (strips BOM, CR, NUL and replaces invalid sequences with '?')
// so Jansson json_string() can never return NULL and drop shader code on patch save.
inline std::string sanitizeShaderUtf8(const std::string& raw, bool* hadInvalid = nullptr) {
	if (hadInvalid) *hadInvalid = false;
	size_t i = 0;
	if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
		static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF) {
		i = 3;
	}
	std::string out;
	out.reserve(raw.size() - i);
	const size_t n = raw.size();
	while (i < n) {
		const unsigned char c = static_cast<unsigned char>(raw[i]);
		if (c == '\r') { ++i; continue; }
		if (c == 0) {
			if (hadInvalid) *hadInvalid = true;
			++i;
			continue;
		}
		if (c < 0x80) {
			out.push_back(static_cast<char>(c));
			++i;
			continue;
		}
		// Decode multi-byte UTF-8 sequence (RFC 3629)
		int len = 0;
		uint32_t cp = 0;
		uint32_t minCp = 0;
		if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; minCp = 0x80; }
		else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; minCp = 0x800; }
		else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; minCp = 0x10000; }
		bool valid = len > 0 && i + size_t(len) <= n;
		for (int k = 1; valid && k < len; ++k) {
			const unsigned char cc = static_cast<unsigned char>(raw[i + size_t(k)]);
			if ((cc & 0xC0) != 0x80) valid = false;
			else cp = (cp << 6) | (cc & 0x3F);
		}
		if (valid && (cp < minCp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) valid = false;
		if (valid) {
			out.append(raw, i, size_t(len));
			i += size_t(len);
		} else {
			if (hadInvalid) *hadInvalid = true;
			out.push_back('?');
			++i;
		}
	}
	return out;
}

// Comment out standalone #version, #extension, and precision directives while preserving the user source line count.
inline std::string preprocessUserGlsl(const std::string& src) {
	std::string out;
	out.reserve(src.size() + 32);
	bool inBlock = false;
	size_t pos = 0;
	while (pos <= src.size()) {
		size_t nl = src.find('\n', pos);
		std::string line = nl == std::string::npos ? src.substr(pos) : src.substr(pos, nl - pos);
		bool nextInBlock = inBlock;
		size_t unclosedBlockPos = std::string::npos;
		for (size_t i = 0; i < line.size(); ++i) {
			if (!nextInBlock && i + 1 < line.size() && line[i] == '/' && line[i + 1] == '/') break;
			if (!nextInBlock && i + 1 < line.size() && line[i] == '/' && line[i + 1] == '*') {
				nextInBlock = true;
				unclosedBlockPos = i;
				++i;
			} else if (nextInBlock && i + 1 < line.size() && line[i] == '*' && line[i + 1] == '/') {
				nextInBlock = false;
				unclosedBlockPos = std::string::npos;
				++i;
			}
		}
		bool commentOut = false;
		bool stripBeforeUnclosedBlock = false;
		if (!inBlock) {
			size_t first = 0;
			while (first < line.size() && (line[first] == ' ' || line[first] == '\t')) ++first;
			if (first < line.size() && line[first] == '#') {
				size_t p = first + 1;
				while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p;
				auto matchDir = [&](const char* kw) {
					const size_t klen = std::strlen(kw);
					return line.compare(p, klen, kw) == 0 &&
						(p + klen == line.size() || line[p + klen] == ' ' || line[p + klen] == '\t');
				};
				if (matchDir("version") || matchDir("extension")) {
					if (!nextInBlock) commentOut = true;
					else if (unclosedBlockPos != std::string::npos) stripBeforeUnclosedBlock = true;
				}
			} else if (!nextInBlock && line.compare(first, 9, "precision") == 0 &&
				first + 9 < line.size() && (line[first + 9] == ' ' || line[first + 9] == '\t')) {
				// Comment out standalone `precision <qual> <type>;` lines (allowing trailing whitespace, // or closed /* */ comments).
				size_t semi = line.find(';', first + 9);
				if (semi != std::string::npos) {
					size_t tail = semi + 1;
					bool trailingOnlyComments = true;
					while (tail < line.size()) {
						if (line[tail] == ' ' || line[tail] == '\t') { ++tail; continue; }
						if (tail + 1 < line.size() && line[tail] == '/' && line[tail + 1] == '/') break;
						if (tail + 1 < line.size() && line[tail] == '/' && line[tail + 1] == '*') {
							size_t close = line.find("*/", tail + 2);
							if (close == std::string::npos) { trailingOnlyComments = false; break; }
							tail = close + 2;
							continue;
						}
						trailingOnlyComments = false;
						break;
					}
					if (trailingOnlyComments) commentOut = true;
				}
			}
		}
		if (commentOut) {
			out += "// ";
			out += line;
		} else if (stripBeforeUnclosedBlock) {
			out += line.substr(unclosedBlockPos);
			inBlock = true;
		} else {
			out += line;
			inBlock = nextInBlock;
		}
		if (nl != std::string::npos) out += '\n';
		else break;
		pos = nl + 1;
	}
	return out;
}

// Strip // comments, /* */ comments, #define lines, and #if 0 blocks while preserving newlines.
inline std::string stripGlslComments(const std::string& src) {
	std::string noComments;
	noComments.reserve(src.size());
	const size_t n = src.size();
	size_t i = 0;
	while (i < n) {
		if (i + 1 < n && src[i] == '/' && src[i + 1] == '/') {
			i += 2;
			while (i < n && src[i] != '\n') ++i;
		} else if (i + 1 < n && src[i] == '/' && src[i + 1] == '*') {
			noComments.push_back(' ');
			i += 2;
			while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) {
				if (src[i] == '\n') noComments.push_back('\n');
				++i;
			}
			i = (i + 1 < n) ? (i + 2) : n;
		} else {
			noComments.push_back(src[i++]);
		}
	}
	// Filter #define lines and #if 0 ... #endif inactive blocks
	std::string out;
	out.reserve(noComments.size());
	int skipDepth = 0;
	bool prevBackslash = false;
	size_t pos = 0;
	while (pos <= noComments.size()) {
		size_t nl = noComments.find('\n', pos);
		std::string line = nl == std::string::npos ? noComments.substr(pos) : noComments.substr(pos, nl - pos);
		bool dropLine = prevBackslash;
		prevBackslash = !line.empty() && line.back() == '\\';
		if (!dropLine) {
			size_t f = 0;
			while (f < line.size() && (line[f] == ' ' || line[f] == '\t')) ++f;
			if (f < line.size() && line[f] == '#') {
				size_t p = f + 1;
				while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p;
				if (line.compare(p, 6, "define") == 0 && (p + 6 == line.size() || line[p + 6] == ' ' || line[p + 6] == '\t')) {
					dropLine = true;
				} else if (line.compare(p, 2, "if") == 0 && (p + 2 < line.size() && (line[p + 2] == ' ' || line[p + 2] == '\t'))) {
					size_t arg = p + 2;
					while (arg < line.size() && (line[arg] == ' ' || line[arg] == '\t')) ++arg;
					if (skipDepth > 0 || (arg < line.size() && line[arg] == '0' &&
						line.find_first_not_of(" \t", arg + 1) == std::string::npos)) {
						++skipDepth;
						dropLine = true;
					}
				} else if (skipDepth > 0 && (line.compare(p, 5, "ifdef") == 0 || line.compare(p, 6, "ifndef") == 0)) {
					++skipDepth;
					dropLine = true;
				} else if (skipDepth > 0 && line.compare(p, 5, "endif") == 0) {
					--skipDepth;
					dropLine = true;
				} else if (skipDepth == 1 && (line.compare(p, 4, "else") == 0 || line.compare(p, 4, "elif") == 0)) {
					skipDepth = 0;
					dropLine = true;
				}
			}
		}
		if (!dropLine && skipDepth == 0) out += line;
		if (nl != std::string::npos) out += '\n';
		else break;
		pos = nl + 1;
	}
	return out;
}

// Detect a GLSL function definition/declaration `name(` outside comments.
inline bool hasGlslFunction(const std::string& code, const char* name) {
	const std::string stripped = stripGlslComments(code);
	size_t pos = 0;
	const size_t len = std::strlen(name);
	while ((pos = stripped.find(name, pos)) != std::string::npos) {
		const bool leftOk = pos == 0 ||
			(!std::isalnum(static_cast<unsigned char>(stripped[pos - 1])) && stripped[pos - 1] != '_');
		size_t after = pos + len;
		const bool rightBoundary = after >= stripped.size() ||
			(!std::isalnum(static_cast<unsigned char>(stripped[after])) && stripped[after] != '_');
		if (leftOk && rightBoundary) {
			while (after < stripped.size() && (stripped[after] == ' ' || stripped[after] == '\t' || stripped[after] == '\n'))
				++after;
			if (after < stripped.size() && stripped[after] == '(') return true;
		}
		pos += len;
	}
	return false;
}

struct ShaderRiteDoc {
	std::string name = "Signal Plasma";
	std::string filePath;
	std::string imageCode;
	std::string commonCode;
	std::array<std::string, 4> bufferCode;
	std::string cvCode;
	std::string soundCode;
	std::array<bool, 4> enabled{};
	std::array<bool, 4> feedback{{true, true, true, true}};

	bool active(int i) const { return enabled[i] && !bufferCode[i].empty(); }
	int passes() const {
		int count = 1;
		for (int i = 0; i < 4; ++i) if (active(i)) ++count;
		return count;
	}
	bool imageFeedback = false;
	int cvProbeSource = 0; // 0 = Image, 1..4 = Buffer A..D (used when cvCode is empty)

	bool operator==(const ShaderRiteDoc& o) const {
		return name == o.name && filePath == o.filePath &&
			imageCode == o.imageCode && commonCode == o.commonCode && bufferCode == o.bufferCode &&
			cvCode == o.cvCode && soundCode == o.soundCode &&
			enabled == o.enabled && feedback == o.feedback && imageFeedback == o.imageFeedback &&
			cvProbeSource == o.cvProbeSource;
	}
};

struct ShaderRitePreset {
	const char* name;
	const char* subtitle;
	bool bufferAEnabled;
	bool imageFeedback;
	const char* imageCode;
	const char* bufferACode;
	const char* cvCode;
	const char* soundCode;
	const char* common = "";
	std::array<const char*, 3> extra{{"", "", ""}};
};

inline const std::array<ShaderRitePreset, 10>& shaderRitePresets() {
	static const std::array<ShaderRitePreset, 10> presets{{
		{
			"Signal Plasma",
			"1-Pass · Domain-warped interference + optional CH 0 warp",
			false, false,
R"GLSL(// Signal Cult · Signal Plasma
// P1: Scale  P2: Warp  P3: Hue  P4: Contrast
// P5: Detail P6: Glow  P7: CH0 Mix  P8: Vignette
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec2 p = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;

    float scale  = mix(1.5, 9.0, iParam[0]);
    float warp   = mix(0.0, 2.2, iParam[1]);
    float hue    = iParam[2] * 6.2831853;
    float contr  = mix(0.5, 2.4, iParam[3]);
    float detail = mix(1.0, 5.0, iParam[4]);
    float glow   = mix(0.2, 1.8, iParam[5]);
    float chMix  = iParam[6];
    float vigAmt = iParam[7];

    vec2 q = p * scale;
    float t = iTime;
    for (int i = 0; i < 4; ++i) {
        float fi = float(i) + 1.0;
        q += warp * 0.35 * vec2(
            sin(q.y * fi * 0.7 + t * (0.6 + 0.15 * fi)),
            cos(q.x * fi * 0.7 - t * (0.5 + 0.12 * fi))
        ) / fi;
    }

    float v = sin(q.x * detail + t) * cos(q.y * detail - t * 0.7);
    v += 0.5 * sin(length(q) * (1.5 + detail * 0.4) - t * 1.3);
    v = 0.5 + 0.5 * sin(v * 3.14159 * contr);

    vec3 col = 0.5 + 0.5 * cos(hue + vec3(0.0, 2.094, 4.188) + v * 4.2);
    col = pow(max(col, vec3(0.0)), vec3(1.1)) * glow;

    if (iChannelConnected.x > 0.5) {
        vec2 wuv = clamp(uv + (q * 0.03 * warp), 0.0, 1.0);
        vec4 src = texture(iChannel0, wuv);
        col = mix(col, src.rgb * (0.4 + 1.2 * col), chMix);
    }

    float vig = 1.0 - vigAmt * 0.75 * dot(p, p);
    fragColor = vec4(clamp(col * max(vig, 0.0), 0.0, 1.0), 1.0);
}
)GLSL",
			"",
			"",
R"GLSL(// Optional stereo FM drone matching Signal Plasma (patch L/R to Audio)
vec2 mainSound(int samp, float time) {
    float freq = mix(55.0, 220.0, iParam[0]);
    float modIdx = mix(0.2, 6.0, iParam[1]);
    float ratio = mix(1.0, 4.0, iParam[4]);
    float detune = 1.0 + 0.004 * (0.5 + iParam[2]);
    float l = sin(6.2831853 * freq * time + modIdx * sin(6.2831853 * freq * ratio * time));
    float r = sin(6.2831853 * freq * detune * time + modIdx * sin(6.2831853 * freq * ratio * time + 0.7));
    return 0.28 * vec2(l, r);
}
)GLSL"
		},
		{
			"Raymarching Monolith",
			"1-Pass · 3D SDF monolith with twist, morph & reflective floor",
			false, false,
R"GLSL(// Signal Cult · Raymarching Monolith
// P1: Twist  P2: Morph  P3: Orbit  P4: Height
// P5: Roughness  P6: Hue  P7: Glow  P8: FOV
mat2 rot(float a) { float c = cos(a), s = sin(a); return mat2(c, -s, s, c); }

float sdBox(vec3 p, vec3 b) {
    vec3 q = abs(p) - b;
    return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0);
}

vec2 map(vec3 p) {
    float floorD = p.y + 1.15;
    vec3 q = p;
    float twist = (iParam[0] - 0.5) * 3.5;
    q.xz *= rot(q.y * twist + iTime * 0.45);
    float boxD = sdBox(q, vec3(0.55, 1.05, 0.55)) - 0.06;
    float sphD = length(q) - 0.85;
    float objD = mix(boxD, sphD, iParam[1]);
    objD -= 0.05 * sin(q.x * 8.0 + iTime) * sin(q.y * 8.0) * sin(q.z * 8.0) * iParam[4];
    return objD < floorD ? vec2(objD, 1.0) : vec2(floorD, 2.0);
}

vec3 calcNormal(vec3 p) {
    vec2 e = vec2(0.0015, 0.0);
    return normalize(vec3(
        map(p + e.xyy).x - map(p - e.xyy).x,
        map(p + e.yxy).x - map(p - e.yxy).x,
        map(p + e.yyx).x - map(p - e.yyx).x
    ));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;
    float angle = iParam[2] * 6.2831853 + iTime * 0.25;
    float camY  = mix(-0.3, 1.8, iParam[3]);
    float fov   = mix(1.0, 2.4, 1.0 - iParam[7]);

    vec3 ro = vec3(cos(angle) * 3.2, camY, sin(angle) * 3.2);
    vec3 ta = vec3(0.0, 0.0, 0.0);
    vec3 ww = normalize(ta - ro);
    vec3 uu = normalize(cross(ww, vec3(0.0, 1.0, 0.0)));
    vec3 vv = cross(uu, ww);
    vec3 rd = normalize(uv.x * uu + uv.y * vv + fov * ww);

    float t = 0.0;
    float matId = 0.0;
    float glowAcc = 0.0;
    for (int i = 0; i < 72; ++i) {
        vec3 p = ro + rd * t;
        vec2 h = map(p);
        glowAcc += 0.012 / (0.04 + abs(h.x));
        if (h.x < 0.0015 || t > 18.0) { matId = h.y; break; }
        t += h.x * 0.85;
    }

    vec3 accent = 0.5 + 0.5 * cos(iParam[5] * 6.2831853 + vec3(0.0, 2.1, 4.2));
    vec3 col = vec3(0.03, 0.035, 0.045) * (1.0 - 0.4 * length(uv));

    if (t < 18.0) {
        vec3 p = ro + rd * t;
        vec3 n = calcNormal(p);
        vec3 l = normalize(vec3(0.7, 0.9, 0.5));
        float diff = max(dot(n, l), 0.0);
        float spec = pow(max(dot(reflect(-l, n), -rd), 0.0), mix(8.0, 64.0, 1.0 - iParam[4]));
        float rim  = pow(1.0 - max(dot(n, -rd), 0.0), 3.0);

        vec3 base = matId < 1.5 ? mix(vec3(0.14), accent, 0.55) : vec3(0.07) * (0.7 + 0.3 * step(0.0, sin(p.x * 4.0) * sin(p.z * 4.0)));
        if (iChannelConnected.x > 0.5 && matId < 1.5) {
            vec2 tuv = fract(p.xy * 0.45 + 0.5);
            base = mix(base, texture(iChannel0, tuv).rgb, 0.75);
        }
        col = base * (0.2 + 0.9 * diff) + accent * (spec * 0.9 + rim * 0.6);
        col = mix(col, vec3(0.03, 0.035, 0.045), 1.0 - exp(-0.04 * t * t));
    }

    col += accent * glowAcc * 0.025 * iParam[6];
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL",
			"",
			"",
			""
		},
		{
			"Buffer A · Ink Trails",
			"2-Pass · Persistent advected ink buffer + graded Image pass",
			true, false,
R"GLSL(// Image Pass · Colorize and sharpen Buffer A
// P5: Hue  P6: Contrast  P7: Edge Glow  P8: CH0 Blend
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec4 buf = texture(iBufferA, uv);
    vec2 px = 1.0 / iResolution.xy;
    float dx = texture(iBufferA, uv + vec2(px.x, 0.0)).r - texture(iBufferA, uv - vec2(px.x, 0.0)).r;
    float dy = texture(iBufferA, uv + vec2(0.0, px.y)).r - texture(iBufferA, uv - vec2(0.0, px.y)).r;
    float edge = clamp(length(vec2(dx, dy)) * 6.0, 0.0, 1.0);

    float hue = iParam[4] * 6.2831853;
    vec3 pal = 0.5 + 0.5 * cos(hue + vec3(0.0, 1.8, 3.6) + buf.r * 3.5);
    vec3 col = mix(vec3(0.02), pal, pow(clamp(buf.r, 0.0, 1.0), mix(1.8, 0.45, iParam[5])));
    col += vec3(1.0, 0.24, 0.34) * edge * iParam[6] * 1.2;

    if (iChannelConnected.x > 0.5 && iParam[7] > 0.001) {
        vec3 src = texture(iChannel0, uv).rgb;
        col = mix(col, max(col, src), iParam[7]);
    }
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL",
R"GLSL(// Buffer A Pass · Persistent advected trails (reads previous frame via iBufferA)
// P1: Decay  P2: Swirl  P3: Zoom  P4: Brush Size
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec2 p = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;

    if (uReset > 0 || iFrame == 0) {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float decay = mix(0.88, 0.994, iParam[0]);
    float swirl = (iParam[1] - 0.5) * 0.06;
    float zoom  = 1.0 + (iParam[2] - 0.5) * 0.03;
    float brush = mix(0.015, 0.14, iParam[3]);

    vec2 c = uv - 0.5;
    float a = swirl * (1.2 - length(c));
    mat2 m = mat2(cos(a), -sin(a), sin(a), cos(a));
    vec2 prevUv = (m * c) / zoom + 0.5;
    prevUv += 0.0025 * vec2(sin(uv.y * 12.0 + iTime), cos(uv.x * 12.0 - iTime * 0.8));

    vec4 prev = texture(iBufferA, clamp(prevUv, 0.0, 1.0)) * decay;

    vec2 emitter = vec2(sin(iTime * 1.7) * 0.55, cos(iTime * 1.13) * 0.35);
    float d = smoothstep(brush, brush * 0.15, length(p - emitter));

    if (iChannelConnected.x > 0.5) {
        vec4 src = texture(iChannel0, uv);
        float luma = dot(src.rgb, vec3(0.2126, 0.7152, 0.0722)) * src.a;
        d = max(d * 0.35, smoothstep(0.25, 0.85, luma) * 0.65);
    }

    float next = clamp(max(prev.r, d), 0.0, 1.0);
    fragColor = vec4(next, prev.r, d, 1.0);
}
)GLSL",
			"",
			""
		},
		{
			"Buffer A · Wave Tank + CV",
			"2-Pass + Custom CV · 2D wave simulation outputting 8 ripple CVs",
			true, false,
R"GLSL(// Image Pass · Water heightfield shading from Buffer A
// P5: Hue  P6: Specular  P7: Normal Depth  P8: Caustic Glow
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec2 px = 1.0 / iResolution.xy;

    float hL = texture(iBufferA, uv - vec2(px.x, 0.0)).r;
    float hR = texture(iBufferA, uv + vec2(px.x, 0.0)).r;
    float hD = texture(iBufferA, uv - vec2(0.0, px.y)).r;
    float hU = texture(iBufferA, uv + vec2(0.0, px.y)).r;

    float depth = mix(1.0, 10.0, iParam[6]);
    vec3 n = normalize(vec3((hL - hR) * depth, (hD - hU) * depth, 1.0));
    vec3 l = normalize(vec3(0.5, 0.7, 0.8));
    float diff = max(dot(n, l), 0.0);
    float spec = pow(max(dot(reflect(-l, n), vec3(0.0, 0.0, 1.0)), 0.0), 32.0);

    vec3 tint = 0.5 + 0.5 * cos(iParam[4] * 6.2831853 + vec3(0.0, 2.0, 4.0));
    vec3 col = tint * (0.15 + 0.85 * diff) + vec3(1.0) * spec * mix(0.2, 2.0, iParam[5]);
    col += tint * abs(hL + hR + hD + hU - 4.0 * texture(iBufferA, uv).r) * 6.0 * iParam[7];

    if (iChannelConnected.x > 0.5) {
        vec2 ruv = clamp(uv + n.xy * 0.06, 0.0, 1.0);
        col = mix(texture(iChannel0, ruv).rgb * (0.6 + 0.6 * diff), col, 0.45) + spec * 0.6;
    }

    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL",
R"GLSL(// Buffer A Pass · 2D Wave Equation (R = current height, G = previous height)
// P1: Damping  P2: Drop X  P3: Drop Y  P4: Excite (patch a trigger/envelope!)
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec2 px = 1.0 / iResolution.xy;

    if (uReset > 0 || iFrame == 0) {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec2 state = texture(iBufferA, uv).rg;
    float cur = state.r;
    float old = state.g;

    float avg = 0.25 * (
        texture(iBufferA, uv + vec2(px.x, 0.0)).r +
        texture(iBufferA, uv - vec2(px.x, 0.0)).r +
        texture(iBufferA, uv + vec2(0.0, px.y)).r +
        texture(iBufferA, uv - vec2(0.0, px.y)).r
    );

    float damp = mix(0.94, 0.996, iParam[0]);
    float next = (2.0 * avg - old) * damp;

    vec2 dropPos = vec2(mix(0.15, 0.85, iParam[1]), mix(0.15, 0.85, iParam[2]));
    float pulse = iParam[3] > 0.55 ? 1.0 : 0.0;
    float autoPulse = smoothstep(0.96, 1.0, sin(iTime * 4.5));
    float amp = max(pulse, autoPulse * 0.7);
    float d = length((uv - dropPos) * vec2(iResolution.x / iResolution.y, 1.0));
    next += smoothstep(0.045, 0.0, d) * 0.45 * amp;

    if (iChannelConnected.x > 0.5) {
        float l = dot(texture(iChannel0, uv).rgb, vec3(0.299, 0.587, 0.114));
        next += (l - 0.5) * 0.08;
    }

    next = clamp(next, -1.0, 1.0);
    fragColor = vec4(next, cur, 0.0, 1.0);
}
)GLSL",
R"GLSL(// Custom CV Pass · Samples 8 wave heights across the tank for Shader Rite CV outputs
float mainCV(int ch) {
    int colIdx = ch - (ch / 8) * 8;
    float x = (float(colIdx) + 0.5) / 8.0;
    float y = (float(ch / 8) + 0.5) / 4.0;
    float h = texture(iBufferA, vec2(x, y)).r;
    return clamp(0.5 + 0.5 * h, 0.0, 1.0);
}
)GLSL",
			""
		},
		{
			"Chroma Warp & Glitch",
			"1-Pass · Video processor with RGB dispersion, warp & scan tear",
			false, false,
R"GLSL(// Signal Cult · Chroma Warp & Glitch (connect CH 0, optional CH 1 warp map)
// P1: Warp Amt  P2: Chroma Split  P3: Scan Tear  P4: Posterize
// P5: Zoom      P6: Rotate        P7: Hue Shift  P8: Mix
vec3 hueShift(vec3 c, float a) {
    const vec3 k = vec3(0.57735);
    float cs = cos(a);
    return c * cs + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cs);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec2 centered = uv - 0.5;
    float ang = (iParam[5] - 0.5) * 6.2831853;
    float zm  = mix(0.5, 2.0, iParam[4]);
    mat2 R = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));
    vec2 p = (R * centered) / zm + 0.5;

    float tear = (sin(floor(uv.y * 48.0) * 19.1 + floor(iTime * 12.0) * 3.7)) * 0.08 * iParam[2];
    vec2 disp = vec2(tear, 0.0);

    if (iChannelConnected.y > 0.5) {
        vec2 m = texture(iChannel1, uv).rg * 2.0 - 1.0;
        disp += m * 0.14 * iParam[0];
    } else {
        disp += vec2(sin(uv.y * 14.0 + iTime * 2.0), cos(uv.x * 11.0 - iTime * 1.5)) * 0.06 * iParam[0];
    }

    vec2 off = (uv - 0.5) * 0.08 * iParam[1];
    vec3 col;
    if (iChannelConnected.x > 0.5) {
        col.r = texture(iChannel0, clamp(p + disp + off, 0.0, 1.0)).r;
        col.g = texture(iChannel0, clamp(p + disp, 0.0, 1.0)).g;
        col.b = texture(iChannel0, clamp(p + disp - off, 0.0, 1.0)).b;
    } else {
        vec2 g = fract((p + disp) * 6.0);
        col = vec3(step(0.1, g.x) * step(0.1, g.y)) * vec3(0.9, 0.2 + 0.6 * uv.x, 0.3 + 0.6 * uv.y);
    }

    if (iParam[3] > 0.02) {
        float steps = mix(24.0, 2.0, iParam[3]);
        col = floor(col * steps + 0.5) / steps;
    }
    col = hueShift(col, iParam[6] * 6.2831853);

    vec3 dry = iChannelConnected.x > 0.5 ? texture(iChannel0, uv).rgb : col;
    fragColor = vec4(clamp(mix(dry, col, mix(0.2, 1.0, iParam[7])), 0.0, 1.0), 1.0);
}
)GLSL",
			"",
			"",
			""
		},
		{
			"Kaleidoscope Tunnel",
			"1-Pass · Polar-folded infinite tunnel + CH 0 texture mapping",
			false, false,
R"GLSL(// Signal Cult · Kaleidoscope Tunnel
// P1: Segments  P2: Depth Speed  P3: Twist  P4: Radial Freq
// P5: Hue       P6: Contrast     P7: Glow   P8: CH0 Mix
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;
    float r = max(length(p), 0.001);
    float a = atan(p.y, p.x);

    float segs = floor(mix(3.0, 16.0, iParam[0]));
    float sector = 6.2831853 / segs;
    a = mod(a + iTime * 0.2, sector);
    a = abs(a - sector * 0.5);

    float depth = 0.6 / r + iTime * mix(0.2, 2.5, iParam[1]);
    float twist = (iParam[2] - 0.5) * 3.0;
    vec2 tuv = vec2(a / sector + depth * twist * 0.15, depth * mix(0.3, 2.0, iParam[3]));

    float grid = sin(tuv.x * 18.8495) * sin(tuv.y * 12.566);
    float bands = 0.5 + 0.5 * sin(depth * 6.0 + grid * mix(0.5, 4.0, iParam[5]));
    vec3 col = 0.5 + 0.5 * cos(iParam[4] * 6.2831853 + vec3(0.0, 2.094, 4.188) + bands * 4.0);

    if (iChannelConnected.x > 0.5) {
        vec3 tex = texture(iChannel0, fract(tuv)).rgb;
        col = mix(col, tex, iParam[7]);
    }

    float fog = smoothstep(0.02, 0.55, r);
    col = col * fog + vec3(1.0, 0.2, 0.3) * (0.04 / (r + 0.03)) * iParam[6];
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL",
			"",
			"",
			""
		},
		{
			"1-Frame Feedback Mirror",
			"1-Pass + iFeedback · Recursive optical zoom/rotate loop",
			false, true,
R"GLSL(// Signal Cult · 1-Frame Feedback Mirror (uses iFeedback on Image pass)
// P1: Feedback  P2: Zoom  P3: Rotate  P4: Hue Drift
// P5: Seed Size P6: Shift X  P7: Shift Y  P8: Contrast
vec3 rotHue(vec3 c, float a) {
    const vec3 k = vec3(0.57735);
    return c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec2 p = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;

    float fb   = mix(0.5, 0.985, iParam[0]);
    float zm   = mix(0.92, 1.08, iParam[1]);
    float ang  = (iParam[2] - 0.5) * 0.12;
    float hDr  = (iParam[3] - 0.5) * 0.25;
    vec2 shift = (vec2(iParam[5], iParam[6]) - 0.5) * 0.04;

    mat2 R = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));
    vec2 fuv = (R * (uv - 0.5)) / zm + 0.5 + shift;
    vec3 prev = (uReset > 0 || iFrame == 0) ? vec3(0.0) : texture(iFeedback, clamp(fuv, 0.0, 1.0)).rgb;
    prev = rotHue(prev, hDr) * fb;

    vec3 seed;
    if (iChannelConnected.x > 0.5) {
        seed = texture(iChannel0, uv).rgb;
    } else {
        float rad = mix(0.06, 0.35, iParam[4]);
        float ring = smoothstep(0.025, 0.0, abs(length(p) - rad));
        float spokes = 0.5 + 0.5 * sin(atan(p.y, p.x) * 6.0 + iTime * 2.5);
        seed = vec3(0.95, 0.22, 0.35) * ring * (0.4 + 0.6 * spokes);
    }

    vec3 col = max(seed, prev);
    col = clamp((col - 0.5) * mix(0.85, 1.35, iParam[7]) + 0.5, 0.0, 1.0);
    fragColor = vec4(col, 1.0);
}
)GLSL",
			"",
			"",
			""
		},
		{
			"CV & Sound Synth Lab",
			"1-Pass + Custom CV + Sound · GPU modulator & stereo wavetable synth",
			false, false,
R"GLSL(// Signal Cult · CV & Sound Synth Lab
// Visualizes the 8 harmonic CV waves (dock Shader Rite CV to tap OUT 1..8)
// and drives stereo audio on L/R via the Sound tab!
// P1: Base Freq  P2: Spread  P3: Warp  P4: Phase
// P5: Mod Depth  P6: Stereo  P7: Brightness  P8: Harmonics
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    int lane = int(clamp(floor(uv.y * 8.0), 0.0, 7.0));
    float ly = fract(uv.y * 8.0) * 2.0 - 1.0;

    float f = mix(0.4, 6.0, iParam[0]) * (1.0 + float(lane) * iParam[1] * 0.5);
    float ph = iTime * f + iParam[3] * 6.2831853 + float(lane) * 0.75;
    float w = sin(ph + uv.x * 6.2831853 + iParam[2] * 3.0 * sin(ph * 0.5 + uv.x * 3.14159));
    float line = smoothstep(0.14, 0.02, abs(ly - w * 0.75));
    float bar = smoothstep(0.02, 0.0, abs(uv.x - (0.5 + 0.45 * sin(ph))));

    vec3 tint = 0.5 + 0.5 * cos(float(lane) * 0.78 + vec3(0.0, 2.1, 4.2));
    vec3 col = vec3(0.03) + tint * (line * 0.9 + bar * 0.35) * mix(0.5, 1.6, iParam[6]);
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL",
			"",
R"GLSL(// Custom CV Pass · Outputs 8..32 phase-locked harmonic/warped LFOs
float mainCV(int ch) {
    float f = mix(0.4, 6.0, iParam[0]) * (1.0 + float(ch) * iParam[1] * 0.5);
    float ph = iTime * f + iParam[3] * 6.2831853 + float(ch) * 0.75;
    float w = sin(ph + iParam[2] * 3.0 * sin(ph * 0.5));
    return clamp(0.5 + 0.5 * w, 0.0, 1.0);
}
)GLSL",
R"GLSL(// Stereo Audio Pass · Harmonic additive + FM synth controlled by P1..P8
vec2 mainSound(int samp, float time) {
    float base = mix(45.0, 330.0, iParam[0]);
    float spread = mix(0.0, 0.04, iParam[5]);
    float fmAmt = mix(0.0, 5.0, iParam[4]);
    float harm = mix(1.0, 6.0, iParam[7]);
    vec2 acc = vec2(0.0);
    for (int k = 1; k <= 4; ++k) {
        float fk = float(k);
        float w = smoothstep(fk - 0.5, fk + 0.5, harm + 0.8);
        float modL = fmAmt * sin(6.2831853 * base * (1.0 + iParam[1]) * time);
        float fL = base * fk * (1.0 - spread * fk);
        float fR = base * fk * (1.0 + spread * fk);
        acc.x += w * sin(6.2831853 * fL * time + modL + iParam[3] * 6.2831853) / fk;
        acc.y += w * sin(6.2831853 * fR * time + modL * 1.03) / fk;
    }
    return clamp(acc * 0.25, -1.0, 1.0);
}
)GLSL"
		},
		{
			"Telemetry · Stereo HUD", "Shader Rite Audio · Stereo, FFT, gates and 40 CV parameters",
			false, false, telemetryImage, "", telemetryCV, ""
		},
		{
			"Four Echoes", "Common + A/B/C/D / P1-P4 decay / P5 orbit / P6 width / P7 twist / P8 glow",
			true, false,
R"GLSL(void mainImage(out vec4 color, in vec2 px) {
    vec2 uv = px / iResolution.xy;
    vec4 trails = vec4(texture(iBufferA,uv).r, texture(iBufferB,uv).r,
                       texture(iBufferC,uv).r, texture(iBufferD,uv).r);
    vec3 light = trails.x*vec3(1.,.07,.15) + trails.y*vec3(.09,.82,.73)
               + trails.z*vec3(.35,.38,1.) + trails.w*vec3(1.,.69,.32);
    color = vec4(1.-exp(-light*(1.+3.*iParam[7])),1.);
}
)GLSL",
"void mainImage(out vec4 c, in vec2 p) { c = echoTrail(p,0.,iParam[0]); }", "", "",
R"GLSL(// Shared by A-D. Each pass samples only its own previous frame.
vec4 echoTrail(vec2 px, float layer, float decay) {
    vec2 p = (px-.5*iResolution.xy)/iResolution.y;
    float t = iTime*(.75+.13*layer)+1.5707963*layer;
    float radius = .11+.23*iParam[4]+.08*sin(t*2.+layer);
    vec2 head = radius*vec2(cos(t),sin(t));
    float ink = exp(-length(p-head)/(.003+.026*iParam[5]));
    float angle = (.12+.7*iParam[6])*iTimeDelta*(mod(layer,2.)*2.-1.);
    vec2 q = mat2(cos(angle),sin(angle),-sin(angle),cos(angle))*p;
    vec2 uv = .5+q*iResolution.y/iResolution.xy;
    float old = uReset != 0 ? 0. : texture(iFeedback,uv).r;
    float value = max(ink,old*exp(-abs(iTimeDelta)*mix(7.,.25,decay)));
    return vec4(vec3(value),1.);
}
)GLSL",
			{{"void mainImage(out vec4 c, in vec2 p) { c = echoTrail(p,1.,iParam[1]); }",
			  "void mainImage(out vec4 c, in vec2 p) { c = echoTrail(p,2.,iParam[2]); }",
			  "void mainImage(out vec4 c, in vec2 p) { c = echoTrail(p,3.,iParam[3]); }"}}
		}
	}};
	return presets;
}

inline ShaderRiteDoc shaderRiteDocFromPreset(int index) {
	const auto& list = shaderRitePresets();
	const auto& p = list[size_t(index >= 0 && index < int(list.size()) ? index : 0)];
	ShaderRiteDoc doc;
	doc.name = p.name;
	doc.imageCode = p.imageCode;
	doc.commonCode = p.common;
	for (int i = 1; i < 4; ++i) {
		doc.bufferCode[i] = p.extra[i-1];
		doc.enabled[i] = !doc.bufferCode[i].empty();
	}
	doc.bufferCode[0] = p.bufferACode;
	doc.cvCode = p.cvCode;
	doc.soundCode = p.soundCode;
	doc.enabled[0] = p.bufferAEnabled;
	doc.imageFeedback = p.imageFeedback;
	return doc;
}

inline constexpr const char* riteBufferNames[] = {"Buffer A", "Buffer B", "Buffer C", "Buffer D"};
inline constexpr const char* riteBufferMarkers[] = {"//@bufferA", "//@bufferB", "//@bufferC", "//@bufferD"};

// Keep section indices in editor order. Match whole tokens outside block comments.
inline int matchShaderRiteDirective(const std::string& line) {
	size_t p = 0;
	while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) ++p;
	if (line.compare(p, 3, "//@") != 0) return -1;
	p += 3;
	size_t end = p;
	while (end < line.size() && std::isalnum(static_cast<unsigned char>(line[end]))) ++end;
	if (end < line.size() && line[end] != ' ' && line[end] != '\t' && line[end] != '/') return -1;
	std::string tok;
	tok.reserve(end - p);
	for (size_t k = p; k < end; ++k) tok.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(line[k]))));
	if (tok == "image") return 0;
	if (tok == "common") return 1;
	if (tok.size() == 7 && tok.compare(0, 6, "buffer") == 0 && tok[6] >= 'a' && tok[6] <= 'd')
		return 2 + tok[6] - 'a';
	if (tok == "cv") return 6;
	if (tok == "sound") return 7;
	return -1;
}

inline constexpr size_t kShaderPassBytes = 65536;
inline constexpr size_t kShaderFileBytes = 8 * kShaderPassBytes + 1024; // section markers and settings

inline bool validShaderPassSizes(const ShaderRiteDoc& d) {
	return d.imageCode.size() <= kShaderPassBytes && d.commonCode.size() <= kShaderPassBytes &&
		std::all_of(d.bufferCode.begin(), d.bufferCode.end(), [](const auto& code) { return code.size() <= kShaderPassBytes; }) &&
		d.cvCode.size() <= kShaderPassBytes && d.soundCode.size() <= kShaderPassBytes;
}

inline bool mergeShaderEdits(const ShaderRiteDoc& base, const ShaderRiteDoc& draft, ShaderRiteDoc& live) {
	auto next = live;
	for (auto field : {&ShaderRiteDoc::imageCode, &ShaderRiteDoc::commonCode,
			&ShaderRiteDoc::cvCode, &ShaderRiteDoc::soundCode}) {
		if (draft.*field == base.*field) continue;
		if (live.*field != base.*field && live.*field != draft.*field) return false;
		next.*field = draft.*field;
	}
	for (int i = 0; i < 4; ++i) {
		if (draft.bufferCode[i] == base.bufferCode[i]) continue;
		if (live.bufferCode[i] != base.bufferCode[i] && live.bufferCode[i] != draft.bufferCode[i]) return false;
		next.bufferCode[i] = draft.bufferCode[i];
		if (next.bufferCode[i].empty()) next.enabled[i] = false;
		else if (live.bufferCode[i].empty()) next.enabled[i] = true;
	}
	live = std::move(next);
	return true;
}

// Replace the pass set on import. A linked file without flags inherits the live switches.
inline void parseShaderRiteFile(const std::string& raw, ShaderRiteDoc& doc, bool* hadInvalidUtf8 = nullptr, bool reload = false) {
	std::string text = sanitizeShaderUtf8(raw, hadInvalidUtf8);
	std::array<bool, 4> enabled;
	for (int i = 0; i < 4; ++i)
		enabled[i] = !reload || doc.bufferCode[i].empty() || doc.enabled[i];
	if (!reload) {
		doc.feedback.fill(true);
		doc.imageFeedback = false;
		doc.cvProbeSource = 0;
	}
	// Legacy header: A, image feedback, probe. Extended: append BCD and four feedback bits.
	const std::string prefix = "//@shadercult ";
	if (text.compare(0, prefix.size(), prefix) == 0) {
		const auto nl = text.find('\n');
		if (nl == prefix.size() + 3 || nl == prefix.size() + 10) {
			auto flags = text.substr(prefix.size(), nl - prefix.size());
			const int probe = flags[2] - '0';
			flags[2] = '0';
			if (probe >= 0 && probe <= 4 && flags.find_first_not_of("01") == std::string::npos) {
				enabled[0] = flags[0] == '1';
				doc.imageFeedback = flags[1] == '1';
				doc.cvProbeSource = probe;
				doc.feedback.fill(true);
				if (flags.size() == 10) {
					for (int i = 1; i < 4; ++i) enabled[i] = flags[i+2] == '1';
					for (int i = 0; i < 4; ++i) doc.feedback[i] = flags[i+6] == '1';
				}
				text.erase(0, nl + 1);
			}
		}
	}

	auto updateBlockComment = [](const std::string& line, bool& inBlock) {
		for (size_t i = 0; i < line.size(); ++i) {
			if (!inBlock && i + 1 < line.size() && line[i] == '/' && line[i + 1] == '/') break;
			if (!inBlock && i + 1 < line.size() && line[i] == '/' && line[i + 1] == '*') { inBlock = true; ++i; }
			else if (inBlock && i + 1 < line.size() && line[i] == '*' && line[i + 1] == '/') { inBlock = false; ++i; }
		}
	};

	bool hasDirectives = false;
	{
		bool inBlock = false;
		size_t pos = 0;
		while (pos <= text.size()) {
			size_t nl = text.find('\n', pos);
			std::string line = nl == std::string::npos ? text.substr(pos) : text.substr(pos, nl - pos);
			if (!inBlock && matchShaderRiteDirective(line) >= 0) {
				hasDirectives = true;
				break;
			}
			updateBlockComment(line, inBlock);
			if (nl == std::string::npos) break;
			pos = nl + 1;
		}
	}

	// Reset all pass slots so removed passes or 1-pass imports never leave stale shaders active.
	doc.imageCode.clear();
	doc.commonCode.clear();
	doc.bufferCode = {};
	doc.enabled.fill(false);
	doc.cvCode.clear();
	doc.soundCode.clear();

	if (!hasDirectives) {
		doc.imageCode = text;
		return;
	}

	std::string* sections[] = {&doc.imageCode, &doc.commonCode, &doc.bufferCode[0], &doc.bufferCode[1],
		&doc.bufferCode[2], &doc.bufferCode[3], &doc.cvCode, &doc.soundCode};
	int target = 0;
	bool inBlock = false;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t nl = text.find('\n', pos);
		std::string line = nl == std::string::npos ? text.substr(pos) : text.substr(pos, nl - pos);
		const int dir = !inBlock ? matchShaderRiteDirective(line) : -1;
		if (dir >= 0) {
			// A separator newline belongs to the marker only for an unterminated previous pass.
			if (line.size() >= 10 && line.compare(line.size()-10, 10, " // sc-eol") == 0) {
				auto& prev = *sections[target];
				if (!prev.empty() && prev.back() == '\n') prev.pop_back();
			}
			target = dir;
		} else {
			std::string* dst = sections[target];
			*dst += line;
			if (nl != std::string::npos) *dst += '\n';
			updateBlockComment(line, inBlock);
		}
		if (nl == std::string::npos) break;
		pos = nl + 1;
	}

	for (int i = 0; i < 4; ++i) doc.enabled[i] = enabled[i] && !doc.bufferCode[i].empty();
}

inline bool readShaderRiteFileBounded(const std::string& path, ShaderRiteDoc& doc, std::string& errOut, bool* hadInvalidUtf8 = nullptr, bool reload = false) {
	std::error_code ec;
	const auto fpath = std::filesystem::u8path(path);
	if (!std::filesystem::is_regular_file(fpath, ec)) {
		errOut = "File missing or not readable";
		return false;
	}
	const auto sz = std::filesystem::file_size(fpath, ec);
	if (!ec && sz > kShaderFileBytes) {
		errOut = "File exceeds 513 KiB limit";
		return false;
	}
	std::ifstream f(fpath, std::ios::binary);
	if (!f.is_open()) {
		errOut = "File locked or unreadable";
		return false;
	}
	std::string buf(kShaderFileBytes + 1, '\0');
	f.read(buf.data(), std::streamsize(buf.size()));
	const size_t got = size_t(std::max<std::streamsize>(0, f.gcount()));
	if (f.bad()) {
		errOut = "Read error";
		return false;
	}
	if (got > kShaderFileBytes) {
		errOut = "File exceeds 513 KiB limit";
		return false;
	}
	buf.resize(got);

	ShaderRiteDoc parsed = doc;
	parseShaderRiteFile(buf, parsed, hadInvalidUtf8, reload);
	if (!validShaderPassSizes(parsed)) {
		errOut = "Shader pass exceeds 64 KiB limit";
		return false;
	}
	doc = std::move(parsed);
	errOut.clear();
	return true;
}

inline std::string serializeShaderRiteFile(const ShaderRiteDoc& doc) {
	std::string out;
	const bool extra = !doc.bufferCode[1].empty() || !doc.bufferCode[2].empty() || !doc.bufferCode[3].empty();
	const bool extended = extra || doc.cvProbeSource > 1 ||
		std::find(doc.feedback.begin(), doc.feedback.end(), false) != doc.feedback.end();
	if (extended || doc.imageFeedback || doc.cvProbeSource || !doc.bufferCode[0].empty()) {
		out = "//@shadercult ";
		out += doc.enabled[0] ? '1' : '0';
		out += doc.imageFeedback ? '1' : '0';
		out += char('0' + doc.cvProbeSource);
		if (extended) {
			for (int i = 1; i < 4; ++i) out += doc.enabled[i] ? '1' : '0';
			for (bool fb : doc.feedback) out += fb ? '1' : '0';
		}
		out += '\n';
	}
	if (!extra && doc.commonCode.empty() && doc.bufferCode[0].empty() && doc.cvCode.empty() && doc.soundCode.empty())
		return out + doc.imageCode;
	auto append = [&](const char* marker, const std::string& code) {
		const bool join = !out.empty() && out.back() != '\n';
		if (join) out += '\n';
		out += marker;
		out += join ? " // sc-eol\n" : "\n";
		out += code;
	};
	if (!doc.commonCode.empty()) append("//@common", doc.commonCode);
	for (int i = 0; i < 4; ++i)
		if (!doc.bufferCode[i].empty()) append(riteBufferMarkers[i], doc.bufferCode[i]);
	append("//@image", doc.imageCode);
	if (!doc.cvCode.empty()) append("//@cv", doc.cvCode);
	if (!doc.soundCode.empty()) append("//@sound", doc.soundCode);
	return out;
}

bool writeShaderRiteFile(const std::string& path, const ShaderRiteDoc& doc, std::string& error);

} // namespace video
