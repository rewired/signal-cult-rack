#pragma once

namespace video {
enum class RampInterpolation { Linear, Smooth, Constant };
}

namespace video::pointwise {

// Effective values for one frame. Inputs are sampled at the same normalized UV
// with linear filtering and clamp-to-edge. Image A defines the output canvas,
// including when B or the mask has a different size or A and B are swapped.
enum class Storage { UNorm16, Float16 };
enum class Alpha { Preserve, PremultipliedMix, Opaque, Supplied, FourthLuminance, Curve };
enum class Clipping { InputAndOutputRGB, BlendFunctionOnly, UnitMask, OutputUNorm, LookupAndOutput, LookupOnly };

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

} // namespace video::pointwise
