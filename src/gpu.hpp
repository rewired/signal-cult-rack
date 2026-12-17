#pragma once

#include "resolution.hpp"

namespace video {

struct Texture {
	GLuint id = 0;
	Size size;
};

struct RenderTarget {
	Texture texture;
	GLuint fbo = 0;
	GLint internalFormat = 0;

	~RenderTarget() { release(); }
	RenderTarget() = default;
	RenderTarget(const RenderTarget&) = delete;
	RenderTarget& operator=(const RenderTarget&) = delete;

	void release() {
		if (fbo)
			glDeleteFramebuffers(1, &fbo);
		if (texture.id)
			glDeleteTextures(1, &texture.id);
		fbo = 0;
		internalFormat = 0;
		texture = {};
	}

	bool resize(Size size, GLint format = GL_RGBA16F) {
		if (texture.size == size && internalFormat == format)
			return true;
		release();
		GLint limit = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
		if (size.width < 1 || size.height < 1 || size.width > limit || size.height > limit)
			return false;

		glActiveTexture(GL_TEXTURE0);
		glGenTextures(1, &texture.id);
		glBindTexture(GL_TEXTURE_2D, texture.id);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, format, size.width, size.height, 0, GL_RGBA, GL_UNSIGNED_SHORT, nullptr);
		glGenFramebuffers(1, &fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture.id, 0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			release();
			return false;
		}
		texture.size = size;
		internalFormat = format;
		return true;
	}
};

// Rack and NanoVG share the context with the video passes.
struct ScopedGlState {
	GLint drawFramebuffer = 0;
	GLint readFramebuffer = 0;
	GLint program = 0;
	GLint activeTexture = 0;

	ScopedGlState() {
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
		glGetIntegerv(GL_CURRENT_PROGRAM, &program);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
		glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_ENABLE_BIT
			| GL_TEXTURE_BIT | GL_VIEWPORT_BIT | GL_SCISSOR_BIT);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_STENCIL_TEST);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_CULL_FACE);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	}

	~ScopedGlState() {
		glUseProgram(program);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, readFramebuffer);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFramebuffer);
		glPopAttrib();
		glActiveTexture(activeTexture);
	}
};

enum class Pass { Pattern, Warp, Feedback, Preview, Palette, Blend, Key, Transform, ChannelSplit, ChannelJoin, ReadRow = 11, Grade, ReadRaster, BrokenFm, BrokenFmSeed, ScanPrefix, Coordinates, TransferFunction, FieldOscillator, OscillatorScan, OscillatorClock, ColorSynth, DistanceField, Noise, FmHistory, FmHistoryTap, FmPersistence, FmMix, InterferenceField, BlendPlus, MediaResize, ScatterResolve, Curves, ColorRamp, ColorCenter, NvencPlanes, BucketMix, BucketDamage, ScopeTrail, Pixelate, DistanceTransform, TimeStore, TimeRead, Filter, Composite, SdfBoolean, SdfBounds };

struct BrokenFmDraw {
	std::array<float, 4> modulation{1.f, 0.f, 2.5f, 4.f}; // Luma gain, bias, edges, local contrast
	std::array<float, 4> phase{0.f, 1.f, 0.f, .1f}; // Carrier phase, gain, threshold, threshold softness
	std::array<float, 4> carrier{.75f, .5f, .035f, 1.f}; // Line softness, pulse width, RGB offset, wet mix
	std::array<float, 4> grade{0.f, 1.f, 1.f, 1.f}; // Black level, contrast, gamma, brightness
	std::array<float, 3> waveform{2.f, 0.f, 0.f}; // Noise detail, seed, wavetable
	std::array<float, 4> fm{0.f, 0.f, 1.f, 0.f}; // Scan atlas width, height, pixel step, deviation
	std::array<float, 3> audio{0.f, 0.f, 0.f}; // Texture width, height, demo time
	std::array<GLint, 4> modes{0, 0, 0, 0}; // Modulation source, render, carrier shape, color
	std::array<float, 4> instability{0.f, 0.f, 0.f, 0.f}; // Time, amount, phase jitter, broadband noise
	std::array<float, 4> drift{0.f, 0.f, 0.f, .22f}; // Frequency, horizontal, vertical, rate
	std::array<float, 4> jitter{0.f, 2.f, 7.f, 0.f}; // Line jitter, scale, speed, time jitter
	std::array<float, 3> cuts{0.f, 0.f, 0.f}; // Dropout, dropout angle, line tear
	std::array<float, 4> feedback{0.f, 0.f, 0.f, 0.f}; // Amount, phase, x and y history displacement
	std::array<GLint, 3> routing{1, 0, 0}; // Dropout stage, modulation injection, finite mode
	Texture history;
};

struct SignalDraw {
	Texture table,audioTable;
	std::array<Texture,4> fields{};
	std::array<GLint,53> source{};
	std::array<std::array<float,4>,53> parameters{},routing{};
	std::array<float, 4> controls{};
	std::array<Texture, 3> auxiliary{};
	std::array<float, 4> values{};
	std::array<float, 4> details{};
	std::array<GLint, 4> options{};
};

constexpr const char* vertexSource = R"GLSL(
#version 120
varying vec2 uv;
void main() {
	gl_Position = gl_Vertex;
	uv = gl_Vertex.xy * 0.5 + 0.5;
}
)GLSL";

constexpr const char* fragmentSource = R"GLSL(
#version 120
varying vec2 uv;
uniform sampler2D image;
uniform sampler2D secondary;
uniform sampler2D maskImage;
uniform sampler2D fourth;
uniform int mode;
uniform int shape;
uniform bool hasImage;
uniform bool hasSecondary;
uniform bool hasMask;
uniform bool hasFourth;
uniform vec2 size;
uniform vec3 controls;
uniform float extra;
uniform vec2 pmTexel;
uniform ivec4 pmModes;
uniform vec4 pmModulation;
uniform vec4 pmPhase;
uniform vec4 pmCarrier;
uniform vec4 pmGrade;
uniform vec3 pmWaveform;
uniform vec4 pmFm;
uniform vec3 pmAudio;
uniform sampler2D fifth;
uniform sampler2D sixth;
uniform sampler2D seventh;
uniform ivec3 signalHasAux;
uniform vec4 signalValues;
uniform vec4 signalDetails;
uniform ivec4 signalOptions;
uniform sampler2D fieldImage,fieldB,fieldC,fieldD, waveTable, audioTable;
uniform bool hasTable,hasAudioTable;
uniform ivec4 fieldActive;
uniform int fieldSource[53];
vec4 sampleField(int channel,vec2 coord){
	if(channel==1)return fieldActive.y!=0?texture2D(fieldB,coord):vec4(0.);
	if(channel==2)return fieldActive.z!=0?texture2D(fieldC,coord):vec4(0.);
	if(channel==3)return fieldActive.w!=0?texture2D(fieldD,coord):vec4(0.);
	return fieldActive.x!=0?texture2D(fieldImage,coord):vec4(0.);
}
uniform vec4 fieldParams[53], fieldWeights[53];
vec4 fieldSample[4];
float knob(int i) {
	vec4 p=fieldParams[i];
	return clamp(p.x+p.y*dot(fieldSample[fieldSource[i]],fieldWeights[i]),p.z,p.w);
}
uniform vec4 pmInstability;
uniform vec4 pmDrift;
uniform vec4 pmJitter;
uniform vec3 pmCuts;
uniform vec4 pmFeedback;
uniform ivec3 pmRouting;
uniform bool pmHasHistory;

vec2 rotate(vec2 p, float angle) {
	float c = cos(angle);
	float s = sin(angle);
	return mat2(c, s, -s, c) * p;
}

vec3 palette(float value, float hue) {
	vec3 phase = vec3(0.0, 0.33, 0.67);
	vec3 color = 0.55 + 0.45 * cos(6.2831853 * (phase + hue + value * 0.3));
	return color * (0.12 + 0.88 * value);
}

float luminance(vec3 color) {
	return dot(color, vec3(0.2126, 0.7152, 0.0722));
}

vec4 mixRgba(vec4 a, vec4 b, float weight) {
	float opacity = mix(a.a, b.a, weight);
	vec3 premultiplied = mix(a.rgb * a.a, b.rgb * b.a, weight);
	return vec4(opacity > 0.000001 ? premultiplied / opacity : vec3(0.0), opacity);
}

vec4 toneLookup(float value, float row) {
	float texel = (clamp(value, 0.0, 1.0) * (controls.y - 1.0) + 0.5) / controls.y;
	return texture2D(secondary, vec2(texel, row));
}

vec4 rampEntry(int index, float row) {
	return texture2D(secondary, vec2((float(index) + 0.5) / controls.y, row));
}

float rampLevel(vec4 pixel) {
	if (shape == 1) return pixel.r;
	if (shape == 2) return pixel.g;
	if (shape == 3) return pixel.b;
	if (shape == 4) return pixel.a;
	return luminance(pixel.rgb);
}

vec4 mapRamp(float level) {
	int lo = 0;
	int hi = int(controls.y) - 1;
	if (level <= rampEntry(lo, 0.75).r)
		return rampEntry(lo, 0.25);
	if (level >= rampEntry(hi, 0.75).r)
		return rampEntry(hi, 0.25);
	for (int step = 0; step < 4; ++step) {
		if (hi - lo <= 1)
			break;
		int mid = (lo + hi) / 2;
		if (level < rampEntry(mid, 0.75).r)
			hi = mid;
		else
			lo = mid;
	}
	vec4 left = rampEntry(lo, 0.25);
	if (extra == 2.0)
		return left;
	float a = rampEntry(lo, 0.75).r;
	float b = rampEntry(hi, 0.75).r;
	float t = clamp((level - a) / max(b - a, 0.000001), 0.0, 1.0);
	if (extra == 1.0)
		t = t * t * (3.0 - 2.0 * t);
	return mix(left, rampEntry(hi, 0.25), t);
}

float linearSrgb(float channel) {
	channel = clamp(channel, 0.0, 1.0);
	return channel <= 0.04045 ? channel / 12.92 : pow((channel + 0.055) / 1.055, 2.4);
}

float labCurve(float value) {
	return value > 0.0088564517 ? pow(value, 1.0 / 3.0) : (903.2962963 * value + 16.0) / 116.0;
}

vec3 labChannels(vec3 srgb) {
	vec3 linear = vec3(linearSrgb(srgb.r), linearSrgb(srgb.g), linearSrgb(srgb.b));
	float fx = labCurve(dot(linear, vec3(0.4124564, 0.3575761, 0.1804375)) / 0.95047);
	float fy = labCurve(dot(linear, vec3(0.2126729, 0.7151522, 0.0721750)));
	float fz = labCurve(dot(linear, vec3(0.0193339, 0.1191920, 0.9503041)) / 1.08883);
	return vec3((116.0 * fy - 16.0) / 100.0, 0.5 + 500.0 * (fx - fy) / 256.0, 0.5 + 200.0 * (fy - fz) / 256.0);
}

float inverseLabCurve(float t) {
	return t > 6.0 / 29.0 ? t * t * t : (116.0 * t - 16.0) / 903.2962963;
}

float encodeSrgb(float value) {
	value = clamp(value, 0.0, 1.0);
	return value <= 0.0031308 ? 12.92 * value : 1.055 * pow(value, 1.0 / 2.4) - 0.055;
}

vec3 joinLabChannels(vec3 channels) {
	float fy = (channels.x * 100.0 + 16.0) / 116.0;
	vec2 ab = (channels.yz - 0.5) * 256.0;
	vec3 xyz = vec3(0.95047 * inverseLabCurve(fy + ab.x / 500.0),
		inverseLabCurve(fy), 1.08883 * inverseLabCurve(fy - ab.y / 200.0));
	return vec3(encodeSrgb(dot(xyz, vec3(3.2404542, -1.5371385, -0.4985314))),
		encodeSrgb(dot(xyz, vec3(-0.9692660, 1.8760108, 0.0415560))),
		encodeSrgb(dot(xyz, vec3(0.0556434, -0.2040259, 1.0572252))));
}

vec3 toHsv(vec3 color) {
	float hi = max(max(color.r, color.g), color.b);
	float lo = min(min(color.r, color.g), color.b);
	float range = hi - lo;
	float hue = 0.0;
	if (range > 0.000001) {
		if (hi == color.r)
			hue = (color.g - color.b) / range;
		else if (hi == color.g)
			hue = 2.0 + (color.b - color.r) / range;
		else
			hue = 4.0 + (color.r - color.g) / range;
	}
	return vec3(fract(hue / 6.0), hi > 0.0 ? range / hi : 0.0, hi);
}

vec3 hueRamps(float hue) {
	return clamp(abs(fract(hue + vec3(0.0, 0.6666667, 0.3333333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
}

vec3 fromHsv(vec3 hsv) {
	return hsv.z * mix(vec3(1.0), hueRamps(hsv.x), hsv.y);
}

vec3 toHsl(vec3 rgb) {
	vec3 hsv = toHsv(rgb);
	float chroma = hsv.y * hsv.z;
	float lightness = hsv.z - chroma * 0.5;
	float span = 2.0 * min(lightness, 1.0 - lightness);
	return vec3(hsv.x, span > 0.0 ? chroma / span : 0.0, lightness);
}

vec3 fromHsl(vec3 hsl) {
	float chroma = (1.0 - abs(2.0 * hsl.z - 1.0)) * hsl.y;
	return hsl.z + chroma * (hueRamps(hsl.x) - 0.5);
}

// PM carrier, modulation sources and line rendering adapted from SIGNAL CULT Broken FM.
// Copyright (c) 2026, rewired-vfx and contributors. See licenses/Signal-Cult.txt.
float pmLuma(vec2 p) {
	vec4 sampleColor = hasSecondary ? texture2D(secondary, p) : texture2D(image, p);
	return luminance(sampleColor.rgb) * sampleColor.a;
}

float pmNeighborhood(vec2 position, vec2 radius, bool contrast, float center) {
	vec2 x = vec2(radius.x, 0.0);
	vec2 y = vec2(0.0, radius.y);
	float left = pmLuma(position - x);
	float right = pmLuma(position + x);
	float down = pmLuma(position - y);
	float up = pmLuma(position + y);
	return contrast ? abs(center - 0.25 * (left + right + down + up))
		: length(vec2(right - left, up - down));
}

float pmModulator(vec2 position) {
	float raw = pmLuma(position);
	float luma = clamp(raw * pmModulation.x + pmModulation.y, 0.0, 1.0);
	float value = luma;
	if (pmModes.x == 1) {
		value = 1.0 - luma;
	} else if (pmModes.x == 3) {
		value = clamp(pmNeighborhood(position, 6.0 * pmTexel, true, raw) * pmModulation.w, 0.0, 1.0);
	} else if (pmModes.x == 2 || pmModes.x == 4) {
		float edge = clamp(pmNeighborhood(position, pmTexel, false, raw) * pmModulation.z, 0.0, 1.0);
		value = pmModes.x == 2 ? edge : clamp(luma * 0.72 + edge * 0.65, 0.0, 1.0);
	}
	if (pmPhase.z > 0.0) {
		float halfSoftness = 0.5 * pmPhase.w;
		value = halfSoftness > 0.000005
			? smoothstep(pmPhase.z - halfSoftness, pmPhase.z + halfSoftness, value)
			: step(pmPhase.z, value);
	}
	return value;
}

// The atlas follows the rotated scan axis. Its prefix sum integrates centered
// modulation from the entrance of each scanline, with zero padding outside the frame.
float pmHash(vec2 p);
float pmNoise(vec2 p);

float pmDropout(vec2 pixel, float time) {
	if (pmCuts.x == 0.0)
		return 1.0;
	vec2 direction = vec2(-sin(pmCuts.y), cos(pmCuts.y));
	vec2 seed = pmWaveform.y * vec2(0.754877666, 0.569840296);
	vec2 cell = vec2(floor(dot(pixel, direction) / 12.0), floor(time * 5.0));
	return 1.0 - step(1.0 - pmCuts.x * 0.45, pmHash(cell + seed + vec2(17.0, 53.0)));
}

vec2 pmDisplacedHistory(sampler2D history, vec2 offset) {
	vec2 position = uv - offset / size;
	if (any(lessThan(position, vec2(0.0))) || any(greaterThan(position, vec2(1.0))))
		return vec2(0.0);
	return texture2D(history, position).rg;
}

float pmHistorySignal(vec2 position) {
	if (!pmHasHistory || pmFeedback.x == 0.0)
		return 0.0;
	float angle = 6.28318530718 * pmFeedback.y;
	return dot(texture2D(fifth, position).rg, vec2(cos(angle), sin(angle))) * pmFeedback.x;
}

vec2 fmSeed() {
	vec2 scan = (gl_FragCoord.xy - 0.5 * pmFm.xy) * pmFm.z;
	vec2 pixel = rotate(scan, controls.z);
	vec2 position = pixel / size + 0.5;
	if (any(lessThan(position, vec2(0.0))) || any(greaterThan(position, vec2(1.0))))
		return vec2(0.0);
	float modulation = pmModulator(position) - 0.5;
	float feedback = pmRouting.y == 1 ? pmHistorySignal(position) : 0.0;
	float gate = pmRouting.x == 0 ? pmDropout(pixel, pmInstability.x) : 1.0;
	return vec2(modulation, modulation + feedback) * (gate * pmFm.z);
}

vec2 scanPrefix() {
	vec2 value = texture2D(image, gl_FragCoord.xy / size).rg;
	if (gl_FragCoord.x > extra) {
		vec2 prior = texture2D(image, (gl_FragCoord.xy - vec2(extra, 0.0)) / size).rg;
		value = vec2(value.x + prior.x, shape == 1 ? value.y + prior.y : max(value.y, prior.y));
	}
	return value;
}

float pmPolyBlep(float cycle, float width) {
	if (cycle < width) {
		float t = cycle / width;
		return t + t - t * t - 1.0;
	}
	if (cycle > 1.0 - width) {
		float t = (cycle - 1.0) / width;
		return t * t + t + t + 1.0;
	}
	return 0.0;
}

float pmHash(vec2 p) {
	vec3 value = fract(p.xyx * 0.1031);
	value += dot(value, value.yzx + 33.33);
	return fract((value.x + value.y) * value.z);
}

float pmNoise(vec2 p) {
	vec2 cell = floor(p);
	vec2 local = fract(p);
	vec2 t = local * local * (3.0 - 2.0 * local);
	return mix(mix(pmHash(cell), pmHash(cell + vec2(1.0, 0.0)), t.x),
		mix(pmHash(cell + vec2(0.0, 1.0)), pmHash(cell + vec2(1.0, 1.0)), t.x), t.y);
}

float fmAudioTexel(float sampleIndex) {
	vec2 pixel = vec2(mod(sampleIndex, pmAudio.x), floor(sampleIndex / pmAudio.x));
	return texture2D(fourth, (pixel + 0.5) / pmAudio.xy).r;
}

float fmAudioSignal(float cycles) {
	float spatialSample = cycles * 100.0 / max(abs(controls.x), 0.05);
	if (hasFourth) {
		float count = pmAudio.x * pmAudio.y;
		float position = mod(0.5 * count + spatialSample, count);
		float first = floor(position);
		return mix(fmAudioTexel(first), fmAudioTexel(mod(first + 1.0, count)), fract(position));
	}

	// The original four-second demo carrier is the normalled source for AUDIO IN.
	const float tau = 6.28318530718;
	float t = mod(pmAudio.z + spatialSample / 48000.0, 4.0);
	float sweep = 55.0 + 420.0 * (0.5 + 0.5 * sin(t * tau * 0.25));
	float pulse = sin(t * tau * 1.5) > 0.72 ? 0.35 : 0.0;
	float sampleValue = 0.58 * sin(tau * sweep * t) + 0.22 * sin(tau * 97.0 * t)
		+ pulse * sin(tau * 1800.0 * t);
	return 0.5 + 0.5 * clamp(sampleValue, -1.0, 1.0);
}

float pmWave(float phase, float scanNormal) {
	if (pmModes.z == 6)
		return fmAudioSignal(phase / 6.28318530718);
	float cycles = phase / 6.28318530718;
	float cycle = fract(cycles);
	float pwm = pmCarrier.y;
	float warped = cycle < pwm ? 0.5 * cycle / pwm : 0.5 + 0.5 * (cycle - pwm) / (1.0 - pwm);
	if (pmModes.z == 1)
		return 1.0 - 2.0 * abs(warped - 0.5);
	if (pmModes.z == 2) {
		float width = clamp(0.5 * fwidth(cycles) / min(pwm, 1.0 - pwm), 0.00001, 0.25);
		return warped - 0.5 * pmPolyBlep(warped, width);
	}
	if (pmModes.z == 3) {
		float width = clamp(fwidth(cycles), 0.00001, 0.25);
		return 0.5 * ((cycle < pwm ? 1.0 : -1.0) + pmPolyBlep(cycle, width)
			- pmPolyBlep(fract(cycle - pwm), width)) + 0.5;
	}
	if (pmModes.z == 4)
		return pmNoise(vec2(cycles * pmWaveform.x, scanNormal / 96.0 + pmWaveform.y * 0.071));
	if (pmModes.z == 5) {
		if (pmWaveform.z == 1.0)
			return 0.5 + 0.5 * sin(phase + 1.15 * sin(phase * 3.0));
		if (pmWaveform.z == 2.0)
			return 0.5 + 0.5 * (0.55 * sin(phase) + 0.3 * sin(phase * 4.0) + 0.15 * sin(phase * 9.0));
		return 0.5 + 0.5 * (0.72 * sin(phase) + 0.2 * sin(phase * 2.0) + 0.08 * sin(phase * 5.0));
	}
	return 0.5 + 0.5 * sin(phase);
}

float pmSignal(float phase, float scanNormal) {
	if (pmModes.y != 0 || pmModes.z == 6)
		return pmWave(phase, scanNormal);
	float angularDistance = abs(atan(sin(phase), cos(phase)));
	float phasePerPixel = max(length(vec2(dFdx(phase), dFdy(phase))), 0.0001);
	float distancePx = angularDistance / phasePerPixel;
	float halfWidth = 0.5 * extra;
	float softness = max(0.0001, max(pmCarrier.x, 0.5 * fwidth(distancePx)));
	return 1.0 - smoothstep(halfWidth, halfWidth + softness, distancePx);
}

// x/y are the dry and routed phases in radians; z is the cross-scan coordinate.
vec4 brokenFmPhase() {
	const float tau = 6.28318530718;
	vec2 axis = vec2(cos(controls.z), sin(controls.z));
	vec2 pixel = gl_FragCoord.xy - 0.5 * size;
	float time = pmInstability.x;
	float amount = pmInstability.y;
	vec2 seed = pmWaveform.y * vec2(0.754877666, 0.569840296);
	if (pmJitter.w > 0.0)
		time += (2.0 * pmHash(vec2(floor(time * 60.0), 51.7) + seed) - 1.0) * pmJitter.w / 60.0;
	float driftTime = time * pmDrift.w;
	float frequency = controls.x;
	if (amount > 0.0) {
		vec2 noise = vec2(pmNoise(vec2(driftTime, 41.73) + seed), pmNoise(vec2(driftTime, 83.19) + seed));
		pixel -= (2.0 * noise - 1.0) * pmDrift.yz * amount;
		frequency += (2.0 * pmNoise(vec2(driftTime, 19.37) + seed) - 1.0) * pmDrift.x * amount;
	}
	float scan = dot(pixel, axis);
	float scanNormal = dot(pixel, vec2(-axis.y, axis.x));
	float phaseJitter = 0.0;
	if (amount > 0.0) {
		float row = floor(scanNormal / max(pmJitter.y, 1.0));
		scan += (2.0 * pmNoise(vec2(row, time * pmJitter.z) + seed) - 1.0) * pmJitter.x * amount;
		float slow = 2.0 * pmNoise(vec2(scan / 84.0 + time * 1.1, scanNormal / 36.0 - time * 0.65) + seed) - 1.0;
		float broadband = 2.0 * pmNoise(pixel / 3.5 + vec2(time * 17.0, -time * 11.0) + seed * 31.0) - 1.0;
		phaseJitter = (slow * pmInstability.z + broadband * pmInstability.w) * amount;
	}
	if (pmCuts.z > 0.0) {
		vec2 band = vec2(floor(scanNormal / 18.0), floor(time * 8.0)) + seed;
		float tear = step(1.0 - pmCuts.z / 120.0 * 0.35, pmHash(band + vec2(71.0, 13.0)));
		scan += tear * (2.0 * pmHash(band + vec2(102.0, 13.0)) - 1.0) * pmCuts.z;
	}
	float available = pmDropout(pixel, time);
	vec2 modulation = vec2(0.0);
	float routed = pmHistorySignal(uv);
	if (shape == 0) {
		float value = pmModulator(uv) - 0.5;
		modulation = controls.y * vec2(value, value + (pmRouting.y == 1 ? routed : 0.0));
		if (pmRouting.x == 0)
			modulation *= available;
	} else if (hasMask) {
		vec2 atlasUv = vec2(scan, scanNormal) / (pmFm.xy * pmFm.z) + 0.5;
		vec2 integral = texture2D(maskImage, atlasUv).rg;
		if (!pmHasHistory || pmRouting.y == 0)
			integral.y = integral.x;
		modulation = pmFm.w * integral / 100.0;
	}
	vec2 phases = vec2(frequency * scan / 100.0 + pmPhase.x + phaseJitter) + modulation * pmPhase.y;
	if (pmRouting.y == 0)
		phases.y += routed;
	return vec4(tau * phases, scanNormal, available);
}

vec3 brokenFm(vec3 source) {
	const float tau = 6.28318530718;
	vec4 state = brokenFmPhase();
	float phase = state.y;
	float scanNormal = state.z;
	vec3 value = vec3(pmSignal(phase, scanNormal));
	if (pmModes.w == 2) {
		value.r = pmSignal(phase + tau * pmCarrier.z, scanNormal);
		value.b = pmSignal(phase - tau * pmCarrier.z, scanNormal);
	} else if (pmModes.w == 1) {
		float peak = max(source.r, max(source.g, source.b));
		if (peak > 0.0001)
			value *= source / peak;
	}
	if (pmRouting.x != 0)
		value *= state.w;
	value = clamp(value + pmGrade.x, 0.0, 1.0);
	value = clamp((value - 0.5) * pmGrade.y + 0.5, 0.0, 1.0);
	value = pow(value, vec3(1.0 / pmGrade.z));
	return mix(source, clamp(value * pmGrade.w, 0.0, 1.0), pmCarrier.w);
}

vec2 fmHistory() {
	vec4 state = brokenFmPhase();
	float phase = pmRouting.z != 0 ? state.x : state.y;
	vec2 signal = 2.0 * vec2(pmWave(phase, state.z), pmWave(phase + 1.570796327, state.z)) - 1.0;
	if (pmRouting.x == 1)
		signal *= state.w;
	if (pmRouting.z == 0 && pmHasHistory)
		signal = mix(signal, pmDisplacedHistory(fifth, pmFeedback.zw), extra);
	return signal;
}

bool insideFrame(vec2 p) {
	return all(greaterThanEqual(p, vec2(0.0))) && all(lessThanEqual(p, vec2(1.0)));
}

float videoLevel(sampler2D source, vec2 p) {
	vec4 sampleColor = texture2D(source, p);
	return clamp(luminance(sampleColor.rgb) * sampleColor.a, 0.0, 1.0);
}

float oscillatorCoordinate(vec2 p, float scan) {
	if (hasImage)
		return videoLevel(image, p);
	if (signalOptions.x == 0)
		return p.x;
	if (signalOptions.x == 1)
		return 1.0 - p.y;
	if (signalOptions.x == 2)
		return scan / size.y + 0.5;
	return 0.0;
}

vec2 oscillatorScan() {
	vec2 scan = (gl_FragCoord.xy - 0.5 * signalDetails.xy) * signalDetails.z;
	vec2 position = rotate(scan, controls.z) / size + 0.5;
	if (!insideFrame(position))
		return vec2(0.0);
	vec2 before = rotate(scan - vec2(signalDetails.z, 0.0), controls.z) / size + 0.5;
	float fm = 0.0;
	if (hasMask) {
		float step = oscillatorCoordinate(position, scan.x)
			- oscillatorCoordinate(before, scan.x - signalDetails.z);
		fm = step * (2.0 * videoLevel(maskImage, position) - 1.0);
	}
	float edge = 0.0;
	if (hasSecondary && videoLevel(secondary, position) >= 0.5
		&& (!insideFrame(before) || videoLevel(secondary, before) < 0.5))
		edge = gl_FragCoord.x + 0.5;
	return vec2(fm, edge);
}

vec2 oscillatorClock() {
	vec2 previous = signalHasAux.z != 0 ? texture2D(seventh, uv).rg : vec2(signalValues.w, 0.0);
	float high = hasSecondary ? step(0.5, videoLevel(secondary, uv)) : 0.0;
	float speed = hasMask ? 2.0 * videoLevel(maskImage, uv) : 1.0;
	float phase = fract(previous.x + signalDetails.w * speed);
	return vec2(high > previous.y ? 0.0 : phase, high);
}

float oscillatorPhase() {
	vec2 pixel = (uv - 0.5) * size;
	vec2 scan = rotate(pixel, -controls.z);
	float coordinate = oscillatorCoordinate(uv, scan.x);
	float roll = signalValues.w;
	if (signalHasAux.z != 0) {
		if (signalOptions.x == 3) {
			roll = texture2D(seventh, uv).r;
		} else {
			vec2 scanUv = scan / (signalDetails.xy * signalDetails.z) + 0.5;
			vec2 scanPixel = clamp(floor(scanUv * signalDetails.xy), vec2(0.0), signalDetails.xy - 1.0);
			// Interpolate only the integral. The most recent reset is a discrete atlas index.
			float edge = texture2D(seventh, (scanPixel + 0.5) / signalDetails.xy).g;
			coordinate += texture2D(seventh, scanUv).r;
			if (edge >= 1.0) {
				vec2 edgePixel = vec2(edge - 0.5, scanPixel.y + 0.5);
				vec2 edgeScan = (edgePixel - 0.5 * signalDetails.xy) * signalDetails.z;
				vec2 position = rotate(edgeScan, controls.z) / size + 0.5;
				coordinate -= oscillatorCoordinate(position, edgeScan.x)
					+ texture2D(seventh, edgePixel / signalDetails.xy).r;
				roll = 0.0;
			}
		}
	}
	float pm = hasFourth ? (videoLevel(fourth, uv) - 0.5) * knob(7) : 0.0;
	return coordinate * max(.01,knob(0)+knob(1)) + knob(3) + roll + pm;
}

float oscillatorWave(float cycle, int wave) {
	float pwm = knob(6);
	if(wave==7)return hasTable?videoLevel(waveTable,vec2(cycle,knob(17))):0.;
	if(wave==8)return hasAudioTable?texture2D(audioTable,vec2(cycle,.5)).r:0.;
	if (wave == 0)
		return cycle < pwm ? 1.0 : 0.0;
	float bent = cycle < pwm ? 0.5 * cycle / pwm : 0.5 + 0.5 * (cycle - pwm) / (1.0 - pwm);
	if (wave == 1)
		return clamp(exp(-34.0 * (bent - 0.22) * (bent - 0.22))
			+ 0.6 * exp(-95.0 * (bent - 0.51) * (bent - 0.51)), 0.0, 1.0);
	if (wave == 2)
		return bent;
	if (wave == 3)
		return 1.0 - abs(2.0 * bent - 1.0);
	if (wave == 4)
		return 0.5 + 0.5 * sin(6.28318530718 * bent);
	if (wave == 5)
		return 1.0 - bent;
	return log(1.0 + 15.0 * bent) / log(16.0);
}

float oscVoice(float phase){
	float x=fract(phase), pivot=.5+.5*knob(9);
	x=x<pivot?.5*x/pivot:.5+.5*(x-pivot)/(1.-pivot);
	x=fract(x+knob(10)*sin(6.2831853*x)*.15915494);
	float wave=mix(oscillatorWave(x,signalOptions.y),oscillatorWave(x,signalOptions.w),knob(8));
	return mix(wave,.5+.5*sin(3.14159265*phase),knob(11));
}
vec3 oscillatorOutput(){
	float phase=oscillatorPhase();
	if(signalOptions.z==1)return vec3(.5+.5*sin(6.2831853*phase));
	if(signalOptions.z==2)return vec3(fract(phase)<knob(6)?1.:0.);
	if(signalOptions.z==3)return vec3(fract(phase));
	vec3 wave=vec3(0);
	float voices=floor(knob(13)+.5);
	for(int i=0;i<5;i++){
		if(float(i)>=voices)break;
		float x=phase*(1.+knob(12)*(float(i)-.5*(voices-1.))*.1);
		wave+=vec3(oscVoice(x+knob(14)),oscVoice(x+knob(15)),oscVoice(x+knob(16)));
	}
	wave*=knob(5)*(signalHasAux.x!=0?videoLevel(fifth,uv):1.)/voices;
	return signalHasAux.y!=0?mix(wave,vec3(videoLevel(sixth,uv)),.5):wave;
}

float remapComponent(float code,vec4 inputs,vec4 rgba,float factor,float gamma,float levels){
	int i=int(mod(code,8.));
	float v=factor;
	if(i>=4)v=rgba[i-4];
	else if((i==0&&hasImage)||(i==1&&hasSecondary)||(i==2&&hasMask)||(i==3&&hasFourth)){
		float x=inputs[i]*(1.+7.*factor);
		v=i==0?fract(x):1.-abs(2.*fract(.5*x)-1.);
	}
	v=pow(clamp(v,0.,1.),gamma);
	float n=floor(levels+.5)-1.;
	if(n>0.)v=floor(v*n+.5)/n;
	return code>=8.?1.-v:v;
}
vec4 composeColor(){
	vec4 channels=vec4(videoLevel(image,uv),videoLevel(secondary,uv),videoLevel(maskImage,uv),videoLevel(fourth,uv));
	vec4 rgba=signalHasAux.z!=0?texture2D(seventh,uv):vec4(knob(0),knob(1),knob(2),knob(3));
	vec3 c=vec3(remapComponent(controls.x,channels,rgba,knob(0),knob(8),knob(12)),
		remapComponent(controls.y,channels,rgba,knob(1),knob(9),knob(13)),
		remapComponent(controls.z,channels,rgba,knob(2),knob(10),knob(14)));
	float opacity=remapComponent(extra,channels,rgba,knob(3),knob(11),knob(15));
	if(signalOptions.x==2)return vec4(vec3(opacity),1.);
	if(shape==2)c=toHsv(c);
	if(shape==3)c=toHsv(joinLabChannels(c));
	float hue=c.x*knob(5)+knob(4)+signalDetails.w;
	if(signalHasAux.y!=0)hue+=(videoLevel(sixth,uv)-.5)*texture2D(sixth,uv).a;
	float band=floor(hue*32.);
	if(pmHash(vec2(band,27.1))<abs(knob(6)))hue+=sign(knob(6))*pmHash(vec2(band,6.4));
	c.x=fract(hue);
	vec3 rgb=shape==1?fromHsl(c):fromHsv(c);
	if(signalOptions.x==1)return vec4(rgb,1.);
	vec4 back=signalHasAux.x!=0?texture2D(fifth,uv):vec4(0.);
	float alpha=opacity+(1.-opacity)*back.a;
	return vec4(alpha>0.?(rgb*opacity+back.rgb*back.a*(1.-opacity))/alpha:rgb,alpha);
}

float signedBox(vec2 p,vec2 b){
	vec2 q=abs(p)-b;
	return length(max(q,0.0))+min(max(q.x,q.y),0.0);
}
)GLSL"
#include "distance.glsl.hpp"
#include "studio.glsl.hpp"
R"GLSL(
float noiseHash(vec3 cell, float channel) {
	// Periodic y and time let the generator retain precision during long sessions.
	cell.yz = mod(cell.yz, 512.0);
	vec3 p = fract((cell + channel * vec3(31.7, 17.3, 43.1)) * vec3(0.1031, 0.1099, 0.1213));
	p += dot(p, p.yzx + 33.33);
	return fract((p.x + p.y) * p.z);
}

vec3 noiseWeight(vec3 t) {
	return t * t * (3.0 - 2.0 * t);
}

float smoothNoise(vec2 p, float time, float channel) {
	vec3 cell = floor(vec3(p, time));
	vec3 w = noiseWeight(fract(vec3(p, time)));
	float a = mix(noiseHash(cell, channel), noiseHash(cell + vec3(1, 0, 0), channel), w.x);
	float b = mix(noiseHash(cell + vec3(0, 1, 0), channel), noiseHash(cell + vec3(1, 1, 0), channel), w.x);
	float c = mix(noiseHash(cell + vec3(0, 0, 1), channel), noiseHash(cell + vec3(1, 0, 1), channel), w.x);
	float d = mix(noiseHash(cell + vec3(0, 1, 1), channel), noiseHash(cell + vec3(1, 1, 1), channel), w.x);
	return mix(mix(a, b, w.y), mix(c, d, w.y), w.z);
}

float cellNoise(vec2 p, float time, float channel) {
	vec2 cell = floor(p);
	vec2 local = fract(p);
	float closest = 2.0, second = 2.0;
	float tick = floor(time);
	float blend = smoothstep(0.0, 1.0, fract(time));
	for (int y = -1; y <= 1; ++y) {
		for (int x = -1; x <= 1; ++x) {
			vec2 neighbor = vec2(float(x), float(y));
			vec3 address = vec3(cell + neighbor, tick);
			vec3 next = address + vec3(0, 0, 1);
			vec2 seed = mix(vec2(noiseHash(address, channel), noiseHash(address, channel + 11.0)),
				vec2(noiseHash(next, channel), noiseHash(next, channel + 11.0)), blend);
			vec2 delta = neighbor + seed - local;
			float distance2 = dot(delta, delta);
			second = min(second, max(closest, distance2));
			closest = min(closest, distance2);
		}
	}
	if (shape == 8)
		return 1.0 - smoothstep(0.0, 0.15, sqrt(second) - sqrt(closest));
	return sqrt(closest);
}

float gradientDot(vec2 cell, vec2 delta, float time, float channel) {
	float angle = 6.2831853 * (noiseHash(vec3(cell, 0.0), channel) + time);
	return dot(vec2(cos(angle), sin(angle)), delta);
}

float gradientNoise(vec2 p, float time, float channel) {
	vec2 cell = floor(p);
	vec2 d = fract(p);
	vec2 w = d * d * d * (d * (d * 6.0 - 15.0) + 10.0);
	vec2 dx = vec2(1.0, 0.0);
	vec2 dy = vec2(0.0, 1.0);
	float low = mix(gradientDot(cell, d, time, channel), gradientDot(cell + dx, d - dx, time, channel), w.x);
	float high = mix(gradientDot(cell + dy, d - dy, time, channel), gradientDot(cell + 1.0, d - 1.0, time, channel), w.x);
	return mix(low, high, w.y);
}

float simplex2(vec2 p,float t,float ch){
	vec2 cell=floor(p+.3660254*(p.x+p.y));
	vec2 x=p-cell+.21132487*(cell.x+cell.y);
	vec2 side=x.x>x.y?vec2(1,0):vec2(0,1);
	float sum=0.;
	for(int j=0;j<3;j++){
		vec2 k=j==0?vec2(0):(j==1?side:vec2(1));
		vec2 q=x-k+.21132487*float(j);
		float w=max(0.,.5-dot(q,q));
		float a=6.2831853*(t+noiseHash(vec3(cell+k,0),ch));
		sum+=w*w*w*w*dot(q,vec2(cos(a),sin(a)));
	}
	return sum*95.;
}
float newNoise(vec2 p,float t,float ch){
	if(shape==15)return .5+.5*simplex2(p,t,ch);
	if(shape==16){
		float v=0.;
		for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
			vec2 cell=floor(p)+vec2(float(i),float(j));
			vec2 q=p-cell-vec2(noiseHash(vec3(cell,0),ch),noiseHash(vec3(cell,1),ch));
			float a=6.2831853*(noiseHash(vec3(cell,2),ch)+t);
			v+=exp(-4.*dot(q,q))*cos(6.2831853*knob(16)*dot(q,vec2(cos(a),sin(a))));
		}
		return .5+.45*v;
	}
	if(shape==17){
		vec2 h=vec2(.01,0);
		vec2 curl=vec2(simplex2(p+h.yx,t,ch)-simplex2(p-h.yx,t,ch),simplex2(p-h,t,ch)-simplex2(p+h,t,ch))/.02;
		return signalOptions.x==0?length(curl)*.2:.5+.1*(ch<2.?curl.x:ch<5.?curl.y:length(curl));
	}
	float amp=1.,v=0.,w=0.,product=1.,hybrid=1.;
	for(int i=0;i<8;i++){
		if(float(i)>=floor(knob(1)+.5))break;
		float n=simplex2(p,t,ch+float(i));
		w+=amp;
		v+=amp*(shape==20?abs(n):(.5+.5*n)*hybrid);
		hybrid=clamp((1.+n)*knob(17),0.,1.);
		product*=1.+.5*n*amp*knob(17);
		p*=knob(9);amp*=knob(10);
	}
	return shape==19?.5*product:v/w;
}
float noiseTime;
float fractalNoise(vec2 p, float footprint, float channel, int kind) {
	float weight = 1.0;
	float sum = 0.0;
	float weights = 0.0;
	for (int i = 0; i < 8; ++i) {
		if (float(i) >= floor(knob(1)+.5) || (i > 0 && footprint >= 1.5))
			break;
		float layer = channel + float(i);
		float value;
		if (kind == 7)
			value = abs(gradientNoise(p, noiseTime, layer)) * 2.0;
		else {
			value = smoothNoise(p, noiseTime, layer);
			if (kind == 2)
				value = 1.0 - abs(2.0 * value - 1.0);
		}
		sum += weight * value;
		weights += weight;
		weight *= knob(10);
		footprint *= knob(9);
		p *= knob(9);
	}
	return sum / weights;
}

float noiseChannel(vec2 p, float footprint, float channel) {
	float time = noiseTime;
	channel += floor(knob(7)+.5) * 0.137;
	float distortion = 0.0;
	if (knob(11) > 0.0)
		distortion = knob(11) * (fractalNoise(p * knob(12), footprint * knob(12), channel + 17.0, 1) - 0.5);
	if (shape >= 15) return newNoise(p+vec2(distortion,-distortion),time,channel);
	if (shape >= 9) {
		float coordinate = shape < 12 ? p.x : length(p);
		float phase = fract(coordinate + time + distortion + channel / 9.0);
		int profile = shape < 12 ? shape - 9 : shape - 12;
		if (profile == 1)
			return phase;
		if (profile == 2)
			return 1.0 - abs(phase * 2.0 - 1.0);
		return 0.5 + 0.5 * sin(phase * 6.2831853);
	}
	p += vec2(distortion, -distortion);
	if (shape == 0)
		return smoothNoise(p, time, channel);
	if (shape == 1 || shape == 2 || shape == 7)
		return fractalNoise(p, footprint, channel, shape);
	if (shape == 3 || shape == 8)
		return cellNoise(p, time, channel);
	if (shape == 6)
		return 0.5 + 0.7071068 * gradientNoise(p, time, channel);
	float frame = floor(time * 30.0);
	float grain = noiseHash(vec3(floor(p), frame), channel);
	if (shape == 4)
		return grain;
	float row = noiseHash(vec3(29.0, floor(p.y), frame), channel);
	float band = noiseHash(vec3(13.0, floor(p.y / 6.0), frame), channel);
	return grain * 0.69 + row * 0.19 + band * 0.12;
}

vec3 noiseOutput(){
	vec2 warp=vec2(0);
	if(hasImage)warp.x=(videoLevel(image,uv)-.5)*texture2D(image,uv).a;
	if(hasSecondary)warp.y=(.5-videoLevel(secondary,uv))*texture2D(secondary,uv).a;
	noiseTime=signalDetails.x+knob(13);
	float freq=knob(0)*((shape==4||shape==5)?max(1.,size.y/128.):1.);
	vec2 scale=freq*exp2(vec2(knob(3),-knob(3))*2.);
	vec2 aspect=vec2(size.x/size.y,1.);
	vec2 pos=(uv-.5)*aspect+warp*knob(5);
	vec2 transform=vec2(signalDetails.y,signalDetails.z*scale.y);
	vec2 p=rotate(pos,radians(knob(8)))*scale+transform;
	float footprint=max(length(dFdx(p)),length(dFdy(p)));
	vec3 field=vec3(0);
	vec2 fade=smoothstep(vec2(0),vec2(1),uv);
	for(int i=0;i<4;i++){
		if(i>0&&signalOptions.z==0)break;
		vec2 side=vec2(i==1||i==3?1.:0.,i>=2?1.:0.);
		vec2 q=p-rotate(side*aspect,radians(knob(8)))*scale;
		if(knob(14)>0.){
			float seed=floor(knob(7)+.5);
			q+=knob(14)*(vec2(smoothNoise(q*knob(12),noiseTime,seed),smoothNoise(q*knob(12),noiseTime,seed+21.))-.5);
		}
		vec2 w=mix(1.-fade,fade,side);
		float weight=signalOptions.z==0?1.:w.x*w.y;
		for(int j=0;j<3;j++){
			if(j>0&&signalOptions.x==0)break;
			float ch=j==0?0.:j==1?3.:7.;
			field[j]+=weight*noiseChannel(q,footprint,ch);
		}
	}
	if(signalOptions.x==0)field=field.rrr;
	return clamp((field-.5)*knob(4)+.5,0.,1.);
}

float ringProfile(float cycles) {
	float width = max(fwidth(cycles), 0.0001);
	float value = 0.5 + 0.5 * cos(6.28318530718 * cycles);
	if (shape == 1) {
		float distance = abs(fract(cycles + 0.5) - 0.5);
		value = 1.0 - smoothstep(0.25 - width * 0.5, 0.25 + width * 0.5, distance);
	}
	return mix(value, 0.5, smoothstep(0.48, 1.0, width));
}

float fieldCoordinate(vec2 p,int kind,float angle,float freq){
	p=rotate(p,radians(angle));
	float a=dot(p,p)<1e-10?0.:atan(p.y,p.x);
	if(kind==1)return p.x*freq;
	if(kind==2)return length(p)*freq+a*knob(11)/6.2831853;
	float s=6.2831853/floor(knob(10)+.5);
	if(kind==3)return length(p)*cos(mod(a,s)-s*.5)*freq;
	if(kind==4)return (length(p-vec2(.24,0))-length(p+vec2(.24,0)))*freq;
	return length(p)*freq;
}
float interferenceMix(float a,float b){
	float x=ringProfile(a), y=ringProfile(b);
	if(signalOptions.x==1)return x;
	if(signalOptions.x==2)return y;
	if(signalOptions.x==3)return ringProfile(a-b);
	if(signalOptions.w==1)return .5*(x+y);
	if(signalOptions.w==2)return .5+.5*(x-y);
	return .5+.5*(2.*x-1.)*(2.*y-1.);
}
vec3 interferenceOutput(){
	vec2 p=(uv-.5)*vec2(size.x/size.y,1.);
	float rotation=signalDetails.x*6.2831853;
	vec2 offset=knob(1)*vec2(cos(rotation),sin(rotation));
	if(hasImage)offset.x+=(videoLevel(image,uv)-.5)*texture2D(image,uv).a;
	if(hasSecondary)offset.y-=(videoLevel(secondary,uv)-.5)*texture2D(secondary,uv).a;
	float a=fieldCoordinate(p,signalOptions.y,knob(7),knob(0))+knob(6)+signalDetails.y;
	float b=fieldCoordinate(p-offset,signalOptions.z,knob(8),knob(5)*(1.+knob(3)))+knob(4)+signalDetails.z;
	return vec3(interferenceMix(a,b-knob(9)),interferenceMix(a,b),interferenceMix(a,b+knob(9)));
}

vec3 blendLayer(vec3 back, vec3 front) {
	if (shape == 1) return min(back + front, 1.0);
	if (shape == 2) return back * front;
	if (shape == 3) return 1.0 - (1.0 - back) * (1.0 - front);
	if (shape == 4) return mix(2.0 * back * front, 1.0 - 2.0 * (1.0 - back) * (1.0 - front), step(0.5, back));
	if (shape == 5) {
		vec3 curve = mix(((16.0 * back - 12.0) * back + 4.0) * back, sqrt(back), step(0.25, back));
		return mix(back - (1.0 - 2.0 * front) * back * (1.0 - back),
			back + (2.0 * front - 1.0) * (curve - back), step(0.5, front));
	}
	if (shape == 6) return min(back, front);
	if (shape == 7) return max(back, front);
	if (shape == 8) return abs(back - front);
	if (shape == 9) return back + front - 2.0 * back * front;
	if (shape == 10) return mix(2.0 * back * front, 1.0 - 2.0 * (1.0 - back) * (1.0 - front), step(0.5, front));
	return front;
}

float blendMask() {
	if (!hasMask) return 1.0;
	vec4 matte = texture2D(maskImage, uv);
	return luminance(matte.rgb) * matte.a;
}

vec4 blendRgba(vec4 source, vec4 layer, float weight) {
	if (shape != 0) {
		vec3 mixed = blendLayer(clamp(source.rgb, 0.0, 1.0), clamp(layer.rgb, 0.0, 1.0));
		layer.rgb = mix(layer.rgb, mixed, source.a);
	}
	return mixRgba(source, layer, weight);
}

vec4 compositeLayer() {
	vec4 back = hasImage ? clamp(texture2D(image, uv), 0.0, 1.0) : vec4(0.0);
	vec2 layerUv = (uv - 0.5) * controls.yz + 0.5;
	if (!hasSecondary || any(lessThan(layerUv, vec2(0.0))) || any(greaterThan(layerUv, vec2(1.0))))
		return vec4(back.rgb, back.a * extra);

	vec4 front = clamp(texture2D(secondary, layerUv), 0.0, 1.0);
	float mask = 1.0;
	if (hasMask) {
		vec4 matte = clamp(texture2D(maskImage, layerUv), 0.0, 1.0);
		mask = luminance(matte.rgb) * matte.a;
	}
	float frontAlpha = front.a * controls.x * mask;
	float backCoverage = back.a * (1.0 - frontAlpha);
	float opacity = frontAlpha + backCoverage;
	vec3 mixed = mix(front.rgb, blendLayer(back.rgb, front.rgb), back.a);
	vec3 result = opacity > 0.0 ? (mixed * frontAlpha + back.rgb * backCoverage) / opacity : vec3(0.0);
	return vec4(result, opacity * extra);
}

// Four adjacent pixels per fragment. Stack Y, Cb and Cr vertically in the
// order FFmpeg reads them, with the ten significant bits left aligned.
vec4 sampleStage(vec2 p) {
 if (hasSecondary) return texture2D(secondary, clamp(p,vec2(0.),vec2(1.)));
 return shape==1 ? vec4(0.,0.,0.,1.) : texture2D(image,p);
}
float bucketRegion(float cell){
 float areaScale=signalDetails.y;
 vec2 center=vec2(mod(cell,8.),floor(cell/8.));
 vec2 lower=clamp(center-vec2((areaScale-1.)*.5),vec2(0),vec2(8.-areaScale))/8.;
 vec2 upper=lower+areaScale/8.;vec2 point=vec2(uv.x,1.-uv.y);
 return step(lower.x,point.x)*step(point.x,upper.x)*step(lower.y,point.y)*step(point.y,upper.y);
}
vec4 bucketDamage(){
 float slot=signalValues.x,carrier=signalValues.y,wave=signalValues.z,damage=signalValues.w;
 float tick=signalDetails.x,carrierCell=signalDetails.z,waveCell=signalDetails.w;
 float c=carrier*damage*bucketRegion(carrierCell),w=wave*damage*bucketRegion(waveCell);
 float row=floor(uv.y*36.);
 float tear=sin(row*7.13+slot*1.7)*c*.07;
 float ripple=sin(row*.71+tick*.27)*w*.035;
 vec2 p=uv+vec2(tear+ripple,c*.015*sin(slot));
 float chroma=c*.014+w*.009;
 vec4 base=sampleStage(p);
 vec3 rgb=vec3(sampleStage(p+vec2(chroma,0)).r,base.g,sampleStage(p-vec2(chroma,0)).b);
 float levels=mix(256.,8.,clamp(c+w,0.,1.));
 rgb=mix(rgb,floor(rgb*levels+.5)/levels,clamp(c+w,0.,1.));
 return vec4(rgb,base.a);
}

float captureComponent(vec2 point, vec3 weights, float bias) {
	vec4 c = clamp(texture2D(image, point), 0.0, 1.0);
	return floor(bias + dot(c.rgb * c.a, weights) + 0.5) * (64.0 / 65535.0);
}

vec4 capturePlanes() {
	float plane = floor(gl_FragCoord.y / size.y);
	vec2 p = vec2(4.0 * floor(gl_FragCoord.x) + 0.5, size.y - mod(gl_FragCoord.y, size.y)) / size;
	vec2 dx = vec2(1.0 / size.x, 0.0);
	vec3 weights = plane < 0.5 ? vec3(0.2126, 0.7152, 0.0722) * 876.0 :
		(plane < 1.5 ? vec3(-0.114572, -0.385428, 0.5) : vec3(0.5, -0.454153, -0.045847)) * 896.0;
	float bias = plane < 0.5 ? 64.0 : 512.0;
	return vec4(captureComponent(p, weights, bias), captureComponent(p + dx, weights, bias),
		captureComponent(p + dx * 2.0, weights, bias), captureComponent(p + dx * 3.0, weights, bias));
}

void main() {
	for(int j=0;j<4;j++)fieldSample[j]=sampleField(j,uv);

	vec3 color;
	float alpha = 1.0;
	if (mode == 0) {
		vec2 p = (uv - 0.5) * size / min(size.x, size.y);
		float frequency = controls.x;
		float phase = controls.y;
		float rings = cos(6.2831853 * (length(p) * frequency - phase));
		vec2 stripePosition = rotate(p, phase * 6.2831853);
		vec2 grid = cos(6.2831853 * (stripePosition * frequency));
		float wave = shape == 0 ? rings : (shape == 1 ? grid.x : grid.x * grid.y);
		color = palette(0.5 + 0.5 * wave, controls.z);
	} else if (mode == 1) {
		gl_FragColor=warpFrame();return;
	} else if(mode==42){
		gl_FragColor=hasSecondary?mixRgba(texture2D(image,uv),texture2D(secondary,uv),knob(6)):texture2D(image,uv);return;
	} else if(mode==43){
		gl_FragColor=timeFieldFrame();return;
	} else if(mode==44){
		gl_FragColor=filterFrame();return;
	} else if(mode==47){
		gl_FragColor=sdfBounds();return;
	} else if(mode==46){
		color=vec3(booleanOutput());
	} else if(mode==45){
		gl_FragColor=compositeFrame();return;
	} else if (mode == 41) {
		gl_FragColor=distancePass();return;
	} else if (mode == 2) {
		vec2 aspect = size / min(size.x, size.y);
		vec2 historyUv = rotate((uv - 0.5) * aspect, controls.y) / (aspect * controls.z) + 0.5;
		vec4 history = vec4(0.0);
		if (hasSecondary && all(greaterThanEqual(historyUv, vec2(0.0))) && all(lessThanEqual(historyUv, vec2(1.0))))
			history = texture2D(secondary, historyUv);
		vec4 result = blendRgba(texture2D(image, uv), history, controls.x * blendMask());
		color = result.rgb;
		alpha = result.a;
	} else if (mode == 4) {
		vec4 source = texture2D(image, uv);
		float value = clamp((rampLevel(source) - 0.5) * controls.y + 0.5 + extra, 0.0, 1.0);
		color = mix(source.rgb, palette(signalOptions.x != 0 ? 1.0 - value : value, controls.x), controls.z);
		alpha = source.a;
	} else if (mode == 5) {
		vec4 source = texture2D(image, uv);
		vec4 layer = texture2D(secondary, uv);
		vec4 result = blendRgba(source, layer, controls.x * blendMask());
		color = result.rgb;
		alpha = result.a;
	} else if (mode == 6) {
		vec4 source = texture2D(image, uv);
		float value = luminance(source.rgb) * source.a;
		float edge = controls.y * 0.5;
		float key = edge > 0.0 ? smoothstep(controls.x - edge, controls.x + edge, value) : step(controls.x, value);
		color = vec3(controls.z > 0.5 ? 1.0 - key : key);
	} else if (mode == 7) {
		vec2 aspect = size / min(size.x, size.y);
		vec2 shifted = uv - 0.5 - vec2(controls.z, extra);
		vec2 sourceUv = rotate(shifted * aspect, -controls.x) / (aspect * controls.y) + 0.5;
		if (shape == 1 || shape == 3)
			sourceUv.x = 1.0 - sourceUv.x;
		if (shape >= 2)
			sourceUv.y = 1.0 - sourceUv.y;
		vec4 source = vec4(0.0);
		if (all(greaterThanEqual(sourceUv, vec2(0.0))) && all(lessThanEqual(sourceUv, vec2(1.0))))
			source = texture2D(image, sourceUv);
		color = source.rgb;
		alpha = source.a;
	} else if (mode == 8) {
		vec4 source = texture2D(image, uv);
		int space = int(controls.x);
		if (space == 1)
			source.rgb = labChannels(source.rgb);
		else if (space == 2)
			source.rgb = toHsv(source.rgb);
		else if (space == 3)
			source.rgb = toHsl(source.rgb);
		float channel = shape == 0 ? source.r : (shape == 1 ? source.g : (shape == 2 ? source.b : source.a));
		color = vec3(channel);
	} else if (mode == 9) {
		vec4 r = texture2D(image, uv);
		vec4 g = texture2D(secondary, uv);
		vec4 b = texture2D(maskImage, uv);
		vec4 a = texture2D(fourth, uv);
		int space = int(controls.x);
		float neutral = space == 1 ? 0.5 : 0.0;
		color = vec3(hasImage ? luminance(r.rgb) : 0.0, hasSecondary ? luminance(g.rgb) : neutral,
			hasMask ? luminance(b.rgb) : neutral);
		if (space == 1)
			color = joinLabChannels(color);
		else if (space == 2)
			color = fromHsv(color);
		else if (space == 3)
			color = fromHsl(color);
		alpha = hasFourth ? luminance(a.rgb) : 1.0;
	} else if (mode == 11) {
		vec4 source = texture2D(image, vec2(uv.x, 1.0 - controls.x));
		color = vec3(luminance(source.rgb) * source.a);
	} else if (mode == 12) {
		vec4 source = texture2D(image, uv);
		vec3 hsv = toHsv(clamp(source.rgb, 0.0, 1.0));
		hsv.x += controls.y;
		vec3 adjusted = fromHsv(hsv);
		vec3 gray = vec3(luminance(adjusted));
		adjusted = mix(gray, adjusted, controls.z);
		adjusted = mix(adjusted, gray, controls.x);
		color = clamp((adjusted - 0.5) * extra + 0.5, 0.0, 1.0);
		if (shape != 0)
			color = 1.0 - color;
		alpha = source.a;
	} else if (mode == 13) {
		vec4 source = texture2D(image, uv);
		color = vec3(luminance(source.rgb) * source.a);
	} else if (mode == 14) {
		vec4 source = texture2D(image, uv);
		color = brokenFm(source.rgb);
		alpha = source.a;
	} else if (mode == 15) {
		color = vec3(fmSeed(), 0.0);
	} else if (mode == 16) {
		color = vec3(scanPrefix(), 0.0);
	} else if (mode == 17) {
		float aspect=size.x/size.y;
		vec2 p=(uv-.5)*size/max(size-1.,vec2(1.));
		p=rotate((p-vec2(knob(0),-knob(1)))*vec2(aspect,1.),-radians(knob(2)))*knob(3);
		p/=max(.05,1.+dot(p,vec2(knob(7),knob(8))));
		float a=dot(p,p)>1e-12?atan(-p.y,p.x):0.;
		float r=length(p)/(.5*length(vec2(aspect,1.)));
		float k=max(.00001,knob(9));
		if(shape==4){
			float sector=6.2831853/floor(knob(6)+.5);
			a=abs(mod(a+sector*.5,sector)-sector*.5);
			p=length(p)*vec2(cos(a),-sin(a));
		}
		vec2 xy=vec2(p.x/aspect,-p.y);
		if(shape==3)xy=sign(xy)*.5*log(1.+2.*abs(xy)*k)/log(1.+k);
		xy+=.5;
		if(shape==2)r=log(1.+k*r)/log(1.+k);
		if(shape==1||shape==2)xy=vec2(r,.5+a/6.2831853);
		vec4 v=vec4(xy,r,.5+a/6.2831853)*vec2(knob(4),knob(5)).xyxy;
		if(signalOptions.y==1)v=fract(v);
		if(signalOptions.y==2)v=1.-abs(2.*fract(.5*v)-1.);
		color=vec3(clamp(v[signalOptions.x],0.,1.));
	} else if (mode == 18) {
		vec4 source=texture2D(image,uv);
		float amount=knob(0);
		vec3 x=source.rgb*vec3(knob(3),knob(4),knob(5))+knob(1);
		vec3 v=clamp(x,0.,1.),d=x*amount;
		vec3 outColor=1.-abs(2.*fract(.5*d)-1.);
		float levels=max(1.,floor(2.*amount+.5)-1.);
		if(shape==1)outColor=.5-.5*cos(3.14159265*d);
		if(shape==2)outColor=fract(d);
		if(shape==3)outColor=floor(v*levels+.5)/levels;
		if(shape==4)outColor=pow(v,vec3(amount));
		if(shape==5)outColor=log(1.+amount*v)/log(1.+amount);
		if(shape==6)outColor=1./(1.+exp((.5-v)*amount*2.));
		if(shape==7)outColor=min(floor(v*(levels+1.)),vec3(levels))/levels;
		if(shape==8)outColor=floor(v*amount+.5)/amount;
		if(shape==9)outColor=mix(v,1.-v,step(vec3(amount/16.),v));
		if(shape==10)outColor=abs(v*2.-1.);
		if(shape==11){
			vec3 p=(v*1023.+.5)/1024.;
			outColor=vec3(texture2D(secondary,vec2(p.r,.5)).r,texture2D(secondary,vec2(p.g,.5)).g,texture2D(secondary,vec2(p.b,.5)).b);
		}
		color=mix(source.rgb,outColor,knob(2));alpha=source.a;
	} else if (mode == 19) {
		color = oscillatorOutput();
	} else if (mode == 20) {
		color = vec3(oscillatorScan(), 0.0);
	} else if (mode == 21) {
		color = vec3(oscillatorClock(), 0.0);
	} else if (mode == 22) {
		vec4 result = composeColor();
		color = result.rgb;
		alpha = result.a;
	} else if (mode == 23) {
		color = vec3(shapeOutput());
	} else if (mode == 24) {
		color = noiseOutput();
	} else if (mode == 25) {
		color = vec3(fmHistory(), 0.0);
	} else if (mode == 26) {
		vec2 tap = pmDisplacedHistory(image, controls.xy);
		vec2 sum = hasSecondary ? texture2D(secondary, uv).rg : vec2(0.0);
		color = vec3(sum + tap * extra, 0.0);
	} else if (mode == 27) {
		vec4 source = texture2D(image, uv);
		vec3 past = hasSecondary ? texture2D(secondary, uv).rgb : vec3(0.0);
		color = max(source.rgb, past * extra);
		alpha = source.a;
	} else if (mode == 28) {
		vec4 source = texture2D(image, uv);
		color = mix(source.rgb, texture2D(secondary, uv).rgb, extra);
		alpha = source.a;
	} else if (mode == 29) {
		color = interferenceOutput();
	} else if (mode == 30) {
		gl_FragColor = compositeLayer();
		return;
	} else if (mode == 31) {
		vec2 sampleUv = (uv - 0.5) * controls.xy + vec2(0.5 + controls.z, 0.5 + extra);
		bool inside = all(greaterThanEqual(sampleUv, vec2(0.0))) && all(lessThanEqual(sampleUv, vec2(1.0)));
		vec4 source = inside ? texture2D(image, sampleUv) : vec4(0.0);
		if (inside && hasSecondary)
			source = mixRgba(source, texture2D(secondary, sampleUv), float(shape) / 65535.0);
		gl_FragColor = source;
		return;
	} else if (mode == 32) {
		vec4 source = texture2D(image, uv);
		gl_FragColor = source.a > 0.0 ? vec4(source.rgb / source.a, source.a) : vec4(0.0);
		return;
	} else if (mode == 33) {
		vec4 source = texture2D(image, uv);
		vec4 graded = vec4(toneLookup(source.r, 0.5).r, toneLookup(source.g, 0.5).g, toneLookup(source.b, 0.5).b, toneLookup(source.a, 0.5).a);
		gl_FragColor = mix(source, graded, controls.x);
		return;
	} else if (mode == 34) {
		vec4 source = texture2D(image, uv);
		float level = clamp(rampLevel(source) + controls.z, 0.0, 1.0);
		vec4 graded = mapRamp(signalOptions.x != 0 ? 1.0 - level : level);
		graded.a *= source.a;
		gl_FragColor = mixRgba(source, graded, controls.x);
		return;
	} else if (mode == 40) {
		vec2 block=floor(vec2(knob(0),controls.x>.5?knob(1):knob(0))+.5);
		float angle=radians(knob(4));
		vec2 offset=vec2(knob(2),knob(3)+controls.y);
		vec2 cell=floor(rotate((uv-.5)*size,-angle)/block-offset)+offset;
		int side=shape==0?1:shape==1?2:4;
		vec4 sum=vec4(0);
		for(int j=0;j<16;j++){
			if(j>=side*side)break;
			vec2 local=(vec2(mod(float(j),float(side)),float(j/side))+.5)/float(side);
			vec2 tap=.5+rotate((cell+local)*block,angle)/size;
			vec4 px=texture2D(image,clamp(tap,0.,1.));
			sum+=vec4(px.rgb*px.a,px.a);
		}
		vec4 mosaic=vec4(sum.rgb/max(sum.a,1e-7),sum.a/float(side*side));
		vec4 result=mixRgba(texture2D(image,uv),mosaic,knob(6));
		color=result.rgb;alpha=result.a;
	} else if (mode == 39) {
		color=max(texture2D(image,uv).rgb*knob(17),hasSecondary?texture2D(secondary,uv).rgb*controls.x:vec3(0));
	} else if (mode == 37) {
		gl_FragColor = hasSecondary ? mix(texture2D(image, uv), texture2D(secondary, uv), controls.x) : texture2D(image, uv);
		return;
	} else if (mode == 38) {
		gl_FragColor = bucketDamage();
		return;
	} else if (mode == 36) {
		gl_FragColor = capturePlanes();
		return;
	} else if (mode == 35) {
		gl_FragColor = texture2D(image, vec2(0.5));
		return;
	} else {
		vec4 source = texture2D(image, uv);
		color = source.rgb * source.a;
	}
	gl_FragColor = vec4(color, alpha);
}
)GLSL";

struct VideoProgram {
	GLint fieldUnits[4]{},fieldSource=-1,fieldEnabled=-1,fieldParams=-1,fieldWeights=-1,hasTable=-1,hasAudioTable=-1;
	GLuint id = 0;
	bool failed = false;
	GLint mode = -1;
	GLint shape = -1;
	GLint hasImage = -1;
	GLint hasSecondary = -1;
	GLint hasMask = -1;
	GLint hasFourth = -1;
	GLint size = -1;
	GLint controls = -1;
	GLint extra = -1;
	GLint pmTexel = -1;
	GLint pmModes = -1;
	GLint pmModulation = -1;
	GLint pmPhase = -1;
	GLint pmCarrier = -1;
	GLint pmGrade = -1;
	GLint pmWaveform = -1;
	GLint pmFm = -1;
	GLint pmAudio = -1;
	GLint signalHasAux = -1;
	GLint signalValues = -1;
	GLint signalDetails = -1;
	GLint signalOptions = -1;
	GLint pmInstability = -1;
	GLint pmDrift = -1;
	GLint pmJitter = -1;
	GLint pmCuts = -1;
	GLint pmFeedback = -1;
	GLint pmRouting = -1;
	GLint pmHasHistory = -1;

	~VideoProgram() { release(); }

	void release() {
		if (id)
			glDeleteProgram(id);
		id = 0;
		failed = false;
	}

	static GLuint compile(GLenum type, const char* source) {
		GLuint shader = glCreateShader(type);
		glShaderSource(shader, 1, &source, nullptr);
		glCompileShader(shader);
		GLint ok = GL_FALSE;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
		if (ok)
			return shader;
		char log[1024] = {};
		glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
		WARN("Signal Cult shader: %s", log);
		glDeleteShader(shader);
		return 0;
	}

	static GLuint link(const char* vertexCode, const char* fragmentCode) {
		const GLuint vertex = compile(GL_VERTEX_SHADER, vertexCode);
		const GLuint fragment = compile(GL_FRAGMENT_SHADER, fragmentCode);
		GLuint program = 0;
		if (vertex && fragment) {
			program = glCreateProgram();
			glAttachShader(program, vertex);
			glAttachShader(program, fragment);
			glLinkProgram(program);
			GLint ok = GL_FALSE;
			glGetProgramiv(program, GL_LINK_STATUS, &ok);
			if (!ok) {
				char log[1024] = {};
				glGetProgramInfoLog(program, sizeof(log), nullptr, log);
				WARN("Signal Cult shader program: %s", log);
				glDeleteProgram(program);
				program = 0;
			}
		}
		if (vertex)
			glDeleteShader(vertex);
		if (fragment)
			glDeleteShader(fragment);
		return program;
	}

	bool initialize() {
		if (id || failed)
			return id != 0;

		id = link(vertexSource, fragmentSource);
		failed = !id;
		if (failed)
			return false;

		glUseProgram(id);
		glUniform1i(glGetUniformLocation(id,"waveTable"),8);
		glUniform1i(glGetUniformLocation(id,"audioTable"),9);
		hasTable=glGetUniformLocation(id,"hasTable");
		hasAudioTable=glGetUniformLocation(id,"hasAudioTable");
		const char* labels[]={"fieldImage","fieldB","fieldC","fieldD"};
		for(int j=0;j<4;j++)fieldUnits[j]=glGetUniformLocation(id,labels[j]);
		fieldSource=glGetUniformLocation(id,"fieldSource[0]");
		fieldEnabled=glGetUniformLocation(id,"fieldActive");
		fieldParams=glGetUniformLocation(id,"fieldParams[0]");
		fieldWeights=glGetUniformLocation(id,"fieldWeights[0]");
		glUniform1i(glGetUniformLocation(id, "image"), 0);
		glUniform1i(glGetUniformLocation(id, "secondary"), 1);
		glUniform1i(glGetUniformLocation(id, "maskImage"), 2);
		glUniform1i(glGetUniformLocation(id, "fourth"), 3);
		glUniform1i(glGetUniformLocation(id, "fifth"), 4);
		glUniform1i(glGetUniformLocation(id, "sixth"), 5);
		glUniform1i(glGetUniformLocation(id, "seventh"), 6);
		mode = glGetUniformLocation(id, "mode");
		shape = glGetUniformLocation(id, "shape");
		hasImage = glGetUniformLocation(id, "hasImage");
		hasSecondary = glGetUniformLocation(id, "hasSecondary");
		hasMask = glGetUniformLocation(id, "hasMask");
		hasFourth = glGetUniformLocation(id, "hasFourth");
		size = glGetUniformLocation(id, "size");
		controls = glGetUniformLocation(id, "controls");
		extra = glGetUniformLocation(id, "extra");
		pmTexel = glGetUniformLocation(id, "pmTexel");
		pmModes = glGetUniformLocation(id, "pmModes");
		pmModulation = glGetUniformLocation(id, "pmModulation");
		pmPhase = glGetUniformLocation(id, "pmPhase");
		pmCarrier = glGetUniformLocation(id, "pmCarrier");
		pmGrade = glGetUniformLocation(id, "pmGrade");
		pmWaveform = glGetUniformLocation(id, "pmWaveform");
		pmFm = glGetUniformLocation(id, "pmFm");
		pmAudio = glGetUniformLocation(id, "pmAudio");
		signalHasAux = glGetUniformLocation(id, "signalHasAux");
		signalValues = glGetUniformLocation(id, "signalValues");
		signalDetails = glGetUniformLocation(id, "signalDetails");
		signalOptions = glGetUniformLocation(id, "signalOptions");
		pmInstability = glGetUniformLocation(id, "pmInstability");
		pmDrift = glGetUniformLocation(id, "pmDrift");
		pmJitter = glGetUniformLocation(id, "pmJitter");
		pmCuts = glGetUniformLocation(id, "pmCuts");
		pmFeedback = glGetUniformLocation(id, "pmFeedback");
		pmRouting = glGetUniformLocation(id, "pmRouting");
		pmHasHistory = glGetUniformLocation(id, "pmHasHistory");
		return true;
	}

	void draw(Pass pass, Size dimensions, Texture image = {}, Texture secondary = {},
		int pattern = 0, float x = 0.f, float y = 0.f, float z = 0.f, float w = 0.f,
		Texture mask = {}, Texture fourth = {}, const BrokenFmDraw* pm = nullptr, const SignalDraw* signal = nullptr) const {
		glUseProgram(id);
		if(pass==Pass::FieldOscillator && signal){
			glActiveTexture(GL_TEXTURE8);glBindTexture(GL_TEXTURE_2D,signal->table.id);
			glActiveTexture(GL_TEXTURE9);glBindTexture(GL_TEXTURE_2D,signal->audioTable.id);
			glUniform1i(hasTable,signal->table.id!=0);
			glUniform1i(hasAudioTable,signal->audioTable.id!=0);
		}
		GLint activeFields[4]{};
		if(signal && (pass==Pass::Filter || pass==Pass::Composite || pass==Pass::TimeStore || pass==Pass::TimeRead ||
			pass==Pass::Warp || pass==Pass::DistanceTransform || pass==Pass::Pixelate || pass==Pass::ScopeTrail || pass==Pass::Coordinates || pass==Pass::TransferFunction || pass==Pass::FieldOscillator ||
			pass==Pass::ColorSynth || pass==Pass::DistanceField || pass==Pass::SdfBoolean || pass==Pass::Noise || pass==Pass::InterferenceField)){
			for(int j=0;j<4;j++){
				int unit=j?9+j:7;
				glUniform1i(fieldUnits[j],unit);
				if(signal->fields[j].id){
					activeFields[j]=1;
					glActiveTexture(GL_TEXTURE0+unit);
					glBindTexture(GL_TEXTURE_2D,signal->fields[j].id);
				}
			}
			glUniform1iv(fieldSource,53,signal->source.data());
			glUniform4fv(fieldParams,53,signal->parameters[0].data());
			glUniform4fv(fieldWeights,53,signal->routing[0].data());
		}
		glUniform4iv(fieldEnabled,1,activeFields);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, image.id);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, secondary.id);
		glActiveTexture(GL_TEXTURE2);
		glBindTexture(GL_TEXTURE_2D, mask.id);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, fourth.id);
		glUniform1i(mode, static_cast<int>(pass));
		glUniform1i(shape, pattern);
		glUniform1i(hasImage, image.id != 0);
		glUniform1i(hasSecondary, secondary.id != 0);
		glUniform1i(hasMask, mask.id != 0);
		glUniform1i(hasFourth, fourth.id != 0);
		glUniform2f(size, dimensions.width, dimensions.height);
		glUniform3f(controls, x, y, z);
		glUniform1f(extra, w);
		if (pm) {
			const Size modulationSize = secondary.id ? secondary.size : image.size;
			glUniform2f(pmTexel, 1.f / modulationSize.width, 1.f / modulationSize.height);
			glUniform4iv(pmModes, 1, pm->modes.data());
			glUniform4fv(pmModulation, 1, pm->modulation.data());
			glUniform4fv(pmPhase, 1, pm->phase.data());
			glUniform4fv(pmCarrier, 1, pm->carrier.data());
			glUniform4fv(pmGrade, 1, pm->grade.data());
			glUniform3fv(pmWaveform, 1, pm->waveform.data());
			glUniform4fv(pmFm, 1, pm->fm.data());
			glUniform3fv(pmAudio, 1, pm->audio.data());
			glUniform4fv(pmInstability, 1, pm->instability.data());
			glUniform4fv(pmDrift, 1, pm->drift.data());
			glUniform4fv(pmJitter, 1, pm->jitter.data());
			glUniform3fv(pmCuts, 1, pm->cuts.data());
			glUniform4fv(pmFeedback, 1, pm->feedback.data());
			glUniform3iv(pmRouting, 1, pm->routing.data());
			glUniform1i(pmHasHistory, pm->history.id != 0);
			glActiveTexture(GL_TEXTURE4);
			glBindTexture(GL_TEXTURE_2D, pm->history.id);
		}
		if (signal) {
			for (size_t i = 0; i < signal->auxiliary.size(); ++i) {
				glActiveTexture(GL_TEXTURE4 + i);
				glBindTexture(GL_TEXTURE_2D, signal->auxiliary[i].id);
			}
			glUniform3i(signalHasAux, signal->auxiliary[0].id != 0, signal->auxiliary[1].id != 0, signal->auxiliary[2].id != 0);
			glUniform4fv(signalValues, 1, signal->values.data());
			glUniform4fv(signalDetails, 1, signal->details.data());
			glUniform4iv(signalOptions, 1, signal->options.data());
		}
		glBegin(GL_TRIANGLE_STRIP);
		glVertex2f(-1.f, -1.f);
		glVertex2f(1.f, -1.f);
		glVertex2f(-1.f, 1.f);
		glVertex2f(1.f, 1.f);
		glEnd();
	}
};

struct ScanField {
	Size size;
	float step = 1.f;
};

inline ScanField scanField(Size size, float angle, bool stable) {
	const float cosine = std::abs(std::cos(angle));
	const float sine = std::abs(std::sin(angle));
	const float diagonal = std::hypot(static_cast<float>(size.width), static_cast<float>(size.height));
	const float width = stable ? diagonal : cosine * size.width + sine * size.height;
	const float height = stable ? diagonal : sine * size.width + cosine * size.height;
	GLint limit = 0;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
	if (limit < 3)
		return {};
	constexpr float scanPixelBudget = 8.f * 1024.f * 1024.f;
	const float step = std::max({1.f, std::sqrt(width * height / scanPixelBudget), std::max(width, height) / (limit - 2)});
	return {{std::min(limit, static_cast<int>(std::ceil(width / step - .001f)) + 2),
		std::min(limit, static_cast<int>(std::ceil(height / step - .001f)) + 2)}, step};
}

inline Texture runScanPrefix(const VideoProgram& program, RenderTarget* front, RenderTarget* back, bool sumBoth = false) {
	const Size atlas = front->texture.size;
	for (int offset = 1; offset < atlas.width; offset *= 2) {
		glBindFramebuffer(GL_FRAMEBUFFER, back->fbo);
		program.draw(Pass::ScanPrefix, atlas, front->texture, {}, sumBoth, 0.f, 0.f, 0.f, offset);
		std::swap(front, back);
	}
	return front->texture;
}

} // namespace video
