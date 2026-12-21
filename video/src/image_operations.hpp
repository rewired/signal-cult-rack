#pragma once

namespace video::pointwise {

// Effective values for one frame. Inputs are sampled at the same normalized UV
// with linear filtering and clamp-to-edge. Image A defines the output canvas,
// including when B or the mask has a different size or A and B are swapped.
enum class Storage { UNorm16, Float16 };
enum class Alpha { Preserve, PremultipliedMix, Opaque };
enum class Clipping { InputAndOutputRGB, BlendFunctionOnly, UnitMask };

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

} // namespace video::pointwise
