#pragma once

#include "image_operations.hpp"

namespace video::pointwise {

static_assert(int(BlendMode::HardLight) + 1 == blendModeLabels.size());

#ifdef SC_PERF_TEST
// Select only between independent graphs, before the first cached evaluation.
inline thread_local bool useReference = false;
#else
inline constexpr bool useReference = false;
#endif

inline void draw(const VideoProgram& program, Texture source, Grade op) {
	program.draw(Pass::Grade, source.size, source, {}, int(op.invert),
		op.monochrome, op.hueTurns, op.saturation, op.contrast);
}

inline void draw(const VideoProgram& program, Texture source, Key op) {
	program.draw(Pass::Key, source.size, source, {}, 0,
		op.threshold, op.softness, float(op.invert));
}

inline void draw(const VideoProgram& program, Texture a, Texture b, Texture mask, Blend op) {
	const Size canvas = a.size;
	if (op.swap) std::swap(a, b);
	program.draw(Pass::Blend, canvas, a, b, int(op.mode), op.mix, 0.f, 0.f, 0.f, mask);
}

template<class Operation>
constexpr GLint format() {
	return Operation::storage == Storage::UNorm16 ? GL_RGBA16 : GL_RGBA16F;
}

inline void clear(ColorSource op) {
	glClearColor(op.red, op.green, op.blue, op.opacity);
	glClear(GL_COLOR_BUFFER_BIT);
}

inline void draw(const VideoProgram& program, Size size, ChannelSplit op, Texture source) {
	program.draw(Pass::ChannelSplit, size, source, {}, int(op.component), float(op.space));
}

inline void draw(const VideoProgram& program, Size size, ChannelJoin op, const std::array<Texture, 4>& channels) {
	program.draw(Pass::ChannelJoin, size, channels[0], channels[1], 0,
		float(op.space), 0.f, 0.f, 0.f, channels[2], channels[3]);
}

inline void draw(const VideoProgram& program, Size size, Curves op, Texture source, Texture table) {
	program.draw(Pass::Curves, size, source, table, 0, op.mix, table.size.width);
}

inline void draw(const VideoProgram& program, Size size, ColorRamp op, Texture source, Texture table) {
	SignalDraw mapping;
	mapping.options[0] = op.reverse;
	program.draw(Pass::ColorRamp, size, source, table, int(op.source), op.mix, table.size.width,
		op.offset, float(op.interpolation), {}, {}, nullptr, &mapping);
}

inline void draw(const VideoProgram& program, Size size, Palette op, Texture source) {
	SignalDraw mapping;
	mapping.options[0] = op.reverse;
	program.draw(Pass::Palette, size, source, {}, int(op.source), op.hueTurns, op.contrast,
		op.mix, op.offset, {}, {}, nullptr, &mapping);
}

inline void draw(const VideoProgram& program, Size canvas, BlendPlusLayer op,
		Texture background, Texture layer, Texture mask) {
	program.draw(Pass::BlendPlus, canvas, background, layer, int(op.mode),
		op.opacity, op.scaleX, op.scaleY, op.outputLevel, mask);
}

inline void draw(const VideoProgram& program, Size size, Pattern op) {
	program.draw(Pass::Pattern, size, {}, {}, int(op.shape), op.frequency, op.phaseTurns, op.hueTurns);
}

inline void draw(const VideoProgram& program, Size size, Transfer op,
		Texture source, Texture table, const SignalDraw& fields) {
	program.draw(Pass::TransferFunction, size, source, table, int(op.mode), 0, 0, 0, 0, {}, {}, nullptr, &fields);
}

inline void draw(const VideoProgram& program, Size size, Oscillator op, Texture ramp,
		Texture sync, Texture fm, Texture pm, SignalDraw& fields) {
	fields.options = {op.mode, op.waveA, op.output, op.waveB};
	program.draw(Pass::FieldOscillator, size, ramp, sync, 0, op.frequency,
		op.phaseTurns, op.angleRadians, 0.f, fm, pm, nullptr, &fields);
}

// Pack the frame settings before attaching field textures and any fit result.
inline int configure(SignalDraw& s, Coordinates op) {
	s.options[1] = int(op.edge);
	return int(op.space);
}
inline int configure(SignalDraw& s, Noise op) {
	s.details = {op.time, op.loopOffset, op.drift, 0};
	s.options[2] = int(op.tile);
	return op.algorithm;
}
inline int configure(SignalDraw& s, Interference op) {
	s.options = {0, int(op.a), int(op.b), int(op.combine)};
	s.details = {op.rotation, op.phaseA, op.phaseB, 0};
	return int(op.sharp);
}
inline int configure(SignalDraw& s, ColorSynth op) {
	s.details[3] = op.hueTurns;
	s.controls = {float(op.first), float(op.second), float(op.third), float(op.opacity)};
	return int(op.model);
}
inline int configure(SignalDraw& s, DistanceField op) {
	s.details = {0, op.angleA, op.angleB, 0};
	s.options = {0, op.secondShape, op.combine, 0};
	return op.shape;
}
inline int configure(SignalDraw& s, SdfBoolean op) {
	s.options = {0, op.combineB, op.combineC, op.combineD};
	return op.combineB;
}

template<class Operation, class... Inputs>
Frame render(const VideoProgram& program, RenderTarget& target, Size size, Operation op,
		const char* allocationError, const Inputs&... inputs) {
	if (!target.resize(size, format<Operation>()))
		return {{}, allocationError};
	glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
	glViewport(0, 0, size.width, size.height);
	draw(program, size, op, inputs...);
	return {target.texture};
}

} // namespace video::pointwise
