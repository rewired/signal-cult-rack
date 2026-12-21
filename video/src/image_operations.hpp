#pragma once

namespace video {
enum class RampInterpolation { Linear, Smooth, Constant };
}

namespace video::pointwise {

// Effective values for one frame. Unless specified otherwise, sample at the same UV
// with linear filtering and clamp-to-edge. Image A defines the output canvas,
// including when B or the mask has a different size or A and B are swapped.
enum class Storage { UNorm16, Float16 };
enum class Alpha { Preserve, PremultipliedMix, Opaque, Supplied, FourthLuminance, Curve, SourceOver, ChannelDependent };
enum class Clipping { InputAndOutputRGB, BlendFunctionOnly, UnitMask, OutputUNorm, LookupAndOutput, LookupOnly, InputAndOutputRGBA, BeforeQuantization, ModeAndOutput, Unclipped };

struct Grade {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::Preserve;
	static constexpr Clipping clipping = Clipping::InputAndOutputRGB;
	float monochrome;
	float hueTurns;
	float saturation;
	float contrast;
	bool invert;
};

// Values follow the saved Rack mode indices and the GLSL blendLayer cases.
enum class BlendMode {
	Normal, Add, Multiply, Screen, Overlay, SoftLight, Darken, Lighten,
	Difference, Exclusion, HardLight
};

struct Blend {
	static constexpr Storage storage = Storage::Float16;
	static constexpr Alpha alpha = Alpha::PremultipliedMix;
	static constexpr Clipping clipping = Clipping::BlendFunctionOnly;
	// Weight = mix * luminance(mask.rgb) * mask.a, or mix without a mask.
	// Normal leaves HDR inputs intact. Return straight RGB, black at zero alpha.
	float mix;
	BlendMode mode;
	bool swap;
};

// One ordered source-over step. Sends, returns, solos and bus selection are
// resolved by the graph before this step. Each write rounds to UNorm16.
struct BlendPlusLayer {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::SourceOver;
	static constexpr Clipping clipping = Clipping::InputAndOutputRGBA;

	BlendMode mode;
	float opacity;
	float outputLevel;
	// Centered UV scales for the layer AND mask. Outside the layer, keep
	// the background. Only unit scales allow same-coordinate evaluation.
	float scaleX, scaleY;

	// Clamp all inputs including alpha. Coverage is layer alpha * opacity
	// * mask luminance * mask alpha. Output level scales only the final alpha.
	static BlendPlusLayer fit(BlendMode mode, float opacity, float level,
			int width, int height, int canvasWidth, int canvasHeight) {
		const float aspect = width && height
			? (float(width) * canvasHeight) / (float(height) * canvasWidth) : 1.f;
		return {mode, opacity, level, aspect < 1.f ? 1.f / aspect : 1.f, aspect > 1.f ? aspect : 1.f};
	}
};

struct Key {
	static constexpr Storage storage = Storage::Float16;
	static constexpr Alpha alpha = Alpha::Opaque;
	static constexpr Clipping clipping = Clipping::UnitMask;
	// Threshold luminance(rgb) * alpha. Zero softness selects a hard step.
	float threshold;
	float softness;
	bool invert;
};

// A solid fill consumes the effective straight sRGB color after the module
// has resolved RGB, Lab, HSV or HSL and CV. It has no image input.
struct ColorSource {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::Supplied;
	static constexpr Clipping clipping = Clipping::OutputUNorm;
	float red, green, blue, opacity;
};

enum class Space { RGBA, Lab, HSV, HSL };
enum class Component { First, Second, Third, Alpha };

// Each channel is an opaque grayscale image. The normalized write is a
// precision boundary even if a Join immediately consumes all four outputs.
struct ChannelSplit {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::Opaque;
	static constexpr Clipping clipping = Clipping::OutputUNorm;
	Space space;
	Component component;
};

// The first connected input defines the canvas. Read each component as
// luminance. Missing values are zero except Lab a/b (0.5) and alpha (1).
struct ChannelJoin {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::FourthLuminance;
	static constexpr Clipping clipping = Clipping::OutputUNorm;
	Space space;
};

// Linear sampling at texel centers in a one-row UNorm16 lookup table.
// RGB includes the master curve. Alpha has an independent curve.
struct Curves {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::Curve;
	static constexpr Clipping clipping = Clipping::LookupAndOutput;
	float mix;
};

enum class RampSource { Luma, Red, Green, Blue, Alpha };

// Two nearest-filtered UNorm16 rows hold resolved colors and positions.
// A video stop samples the center once when preparing the table. The mapped
// alpha is multiplied by source alpha before premultiplied mixing.
struct ColorRamp {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::PremultipliedMix;
	static constexpr Clipping clipping = Clipping::LookupAndOutput;
	RampSource source;
	RampInterpolation interpolation;
	float mix, offset;
	bool reverse;
};

// Palette clamps the lookup level after contrast and offset. Unlike a stop
// table it preserves source alpha and does not normalize the output.
struct Palette {
	static constexpr Storage storage = Storage::Float16;
	static constexpr Alpha alpha = Alpha::Preserve;
	static constexpr Clipping clipping = Clipping::LookupOnly;
	RampSource source;
	float hueTurns, contrast, mix, offset;
	bool reverse;
};

struct Pattern {
	static constexpr Storage storage = Storage::Float16;
	static constexpr Alpha alpha = Alpha::Opaque;
	static constexpr Clipping clipping = Clipping::Unclipped;
	enum class Shape { Rings, Stripes, Grid };
	Shape shape;
	float frequency, phaseTurns, hueTurns;
};

// Clamp after gain about mid-gray and bias. Alpha extraction emits opaque
// grayscale. Other channels carry source alpha through the half-float write.
struct Quantize {
	static constexpr Storage storage = Storage::Float16;
	static constexpr Alpha alpha = Alpha::ChannelDependent;
	static constexpr Clipping clipping = Clipping::BeforeQuantization;
	enum class Channel { RGB, Luma, Red, Green, Blue, Alpha };
	enum class Range { Low, High, Full };
	Channel channel;
	Range range;
	float steps, gain, bias;
};

// Amount, bias, mix and RGB gains are per-pixel field controls. Fold, sine
// and wrap use the unbounded input. Curve reads a 1024-entry linear RGB LUT.
struct Transfer {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::Preserve;
	static constexpr Clipping clipping = Clipping::ModeAndOutput;
	enum class Mode { Fold, Sine, Wrap, Steps, Exp, Log, Sigmoid, Posterize, Quantize, Solarize, Rectify, Curve };
	Mode mode;
};

// Synth controls retain the module's field routing, sampled at the current
// pixel. These descriptions capture discrete choices and time once per frame.
// All outlets have separate normalized writes, including encoded distances.
struct OpaqueField {
	static constexpr Storage storage = Storage::UNorm16;
	static constexpr Alpha alpha = Alpha::Opaque;
	static constexpr Clipping clipping = Clipping::OutputUNorm;
};

struct Coordinates : OpaqueField {
	enum class Space { Cartesian, Polar, LogPolar, LogCartesian, Kaleidoscope };
	enum class Edge { Clamp, Repeat, Mirror };
	Space space;
	Edge edge;
};

struct Interference : OpaqueField {
	enum class Field { Ring, Linear, Spiral, Polygon, Hyperbolic };
	enum class Combine { Multiply, Add, Subtract };
	bool sharp;
	Field a, b;
	Combine combine;
	float rotation, phaseA, phaseB;
};

struct Noise : OpaqueField {
	int algorithm;
	bool tile;
	float time, loopOffset, drift;
};

struct ColorSynth {
	static constexpr Storage storage = Storage::UNorm16;
	// Only the composite outlet blends over the background.
	static constexpr Alpha alpha = Alpha::SourceOver;
	static constexpr Clipping clipping = Clipping::OutputUNorm;
	enum class Model { HSV, HSL, RGB, Lab };
	Model model;
	int first, second, third, opacity;
	float hueTurns;
};

// Only the final oscillator raster is local. Sync/FM require a separate
// prefix scan or clock history. Wave and audio tables remain lookup inputs.
struct Oscillator : OpaqueField {
	float frequency, phaseTurns, angleRadians;
	int mode, waveA, waveB, output;
};

// Fit requires an external contour reduction. Boolean operands are sampled
// at transformed coordinates, so even without fit this is a sampling boundary.
struct DistanceField : OpaqueField {
	int shape, secondShape, combine;
	float angleA, angleB;
};
struct SdfBoolean : OpaqueField {
	int combineB, combineC, combineD;
};

} // namespace video::pointwise
