#pragma once

namespace video {

// Parameter ranges, labels and choices from the SIGNAL CULT CRT SIM contract.
// Copyright (c) 2026, rewired-vfx and contributors. See licenses/Signal-Cult.txt.
enum class CrtControlKind { Continuous, Integer, Toggle, Mask, Noise, Pattern, Palette };

enum class CrtParam {
    outputMix, split, tubeEnabled, maskType, lines, scan, mask, pitch,
    curve, ignoreCurvature, vignette, convergence, exposure, saturation, black, gamma,
    beam, bloom, bloomThreshold, bloomKnee, bloomRadius, bloomSpread, highlightDiffusion, tubeGlow,
    chromaBleed, chromaDelay, lumaSharpness, chromaSharpness, hueDrift, hueDriftSpeed, monochrome, lumaMix,
    tintHue, tintSaturation, phosphorResponse, verticalRoll, rollSpeed, shutterScan, shutterWidth, shutterSpeed,
    shakeX, shakeY, shakeSpeed, syncDrift, noiseSeed, noiseType, noise, noiseSize,
    noiseClump, noiseClumpSpeed, noiseBands, noiseSpeed, noiseChroma, jitter, tracking, flicker,
    pixelEnabled, pixelMix, pixelPattern, pixelPalette, pixelColorR, pixelColorG, pixelColorB, pixelSize,
    pixelAspect, pixelFill, pixelResponse, pixelSoftness, pixelLevels, pixelQuantize, pixelBackground,
    count
};
inline constexpr int crtIndex(CrtParam param) { return static_cast<int>(param); }
inline constexpr int crtControlCount = crtIndex(CrtParam::count);

struct CrtControl {
    const char* key;
    const char* caption;
    const char* label;
    float min;
    float max;
    float initial;
    const char* unit;
    float scale;
    CrtControlKind kind;
};

inline constexpr std::array<CrtControl, crtControlCount> crtControls{{
    {"outputMix", "MIX", "Mix with Input", 0.f, 1.f, 1.f, "%", 100.f, CrtControlKind::Continuous},
    {"split", "SPLIT", "Dry Comparison Split", 0.f, 1.f, 0.f, "%", 100.f, CrtControlKind::Continuous},
    {"tubeEnabled", "CRT", "Enable CRT", 0.f, 1.f, 1.f, "", 1.f, CrtControlKind::Toggle},
    {"maskType", "MASK TYPE", "Phosphor Mask Type", 0.f, 11.f, 0.f, "", 1.f, CrtControlKind::Mask},
    {"lines", "LINES", "Raster Lines", 120.f, 1080.f, 360.f, "", 1.f, CrtControlKind::Integer},
    {"scan", "SCAN", "Scanline Strength", 0.f, 1.f, 0.45f, "", 1.f, CrtControlKind::Continuous},
    {"mask", "MASK", "Phosphor Mask", 0.f, 1.f, 0.65f, "", 1.f, CrtControlKind::Continuous},
    {"pitch", "PITCH", "Mask Pitch (px)", 2.f, 12.f, 3.f, " px", 1.f, CrtControlKind::Continuous},
    {"curve", "CURVE", "Curvature", 0.f, 0.3f, 0.06f, "", 1.f, CrtControlKind::Continuous},
    {"ignoreCurvature", "FLAT", "Ignore Curvature", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Toggle},
    {"vignette", "VIGNETTE", "Vignette", 0.f, 1.f, 0.25f, "", 1.f, CrtControlKind::Continuous},
    {"convergence", "RGB SHIFT", "RGB Convergence (px)", 0.f, 8.f, 0.6f, " px", 1.f, CrtControlKind::Continuous},
    {"exposure", "EXPOSURE", "Exposure (EV)", -2.f, 2.f, 0.2f, " EV", 1.f, CrtControlKind::Continuous},
    {"saturation", "SAT", "Saturation", 0.f, 2.f, 1.1f, "", 1.f, CrtControlKind::Continuous},
    {"black", "BLACK", "Black Level", 0.f, 0.15f, 0.005f, "", 1.f, CrtControlKind::Continuous},
    {"gamma", "GAMMA", "CRT Gamma", 1.5f, 3.f, 2.2f, "", 1.f, CrtControlKind::Continuous},
    {"beam", "BEAM", "Beam Width", 0.2f, 1.f, 0.65f, "", 1.f, CrtControlKind::Continuous},
    {"bloom", "BLOOM", "Bloom Strength", 0.f, 1.5f, 0.3f, "", 1.f, CrtControlKind::Continuous},
    {"bloomThreshold", "THRESH", "Highlight Threshold", 0.f, 4.f, 0.45f, "", 1.f, CrtControlKind::Continuous},
    {"bloomKnee", "KNEE", "Threshold Knee", 0.001f, 1.f, 0.2f, "", 1.f, CrtControlKind::Continuous},
    {"bloomRadius", "RADIUS", "Bloom Radius (px)", 0.5f, 32.f, 4.f, " px", 1.f, CrtControlKind::Continuous},
    {"bloomSpread", "SPREAD", "Multi-scale Spread", 0.f, 1.f, 0.55f, "", 1.f, CrtControlKind::Continuous},
    {"highlightDiffusion", "DIFFUSE", "Highlight Diffusion", 0.f, 1.f, 0.25f, "", 1.f, CrtControlKind::Continuous},
    {"tubeGlow", "AMBIENT", "Ambient Tube Glow", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"chromaBleed", "BLEED", "Chroma Bleed", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"chromaDelay", "DELAY", "Horizontal Chroma Delay (px)", -24.f, 24.f, 0.f, " px", 1.f, CrtControlKind::Continuous},
    {"lumaSharpness", "LUMA", "Luma Sharpness", -1.f, 2.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"chromaSharpness", "CHROMA", "Chroma Sharpness", -1.f, 2.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"hueDrift", "HUE", "Hue Drift (degrees)", -180.f, 180.f, 0.f, "°", 1.f, CrtControlKind::Continuous},
    {"hueDriftSpeed", "HUE SPD", "Hue Drift Speed", 0.f, 3.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"monochrome", "MONO", "Monochrome Mix", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"lumaMix", "LUMA MIX", "Luma Model Mix", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"tintHue", "TINT HUE", "Tint Hue (degrees)", 0.f, 360.f, 120.f, "°", 1.f, CrtControlKind::Continuous},
    {"tintSaturation", "TINT SAT", "Tint Saturation", 0.f, 1.f, 0.8f, "", 1.f, CrtControlKind::Continuous},
    {"phosphorResponse", "RESPONSE", "Phosphor Response", 0.3f, 3.f, 1.f, "", 1.f, CrtControlKind::Continuous},
    {"verticalRoll", "ROLL", "Vertical Roll", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"rollSpeed", "ROLL SPD", "Roll Speed", -3.f, 3.f, 0.2f, "", 1.f, CrtControlKind::Continuous},
    {"shutterScan", "SHUTTER", "Shutter Scan", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"shutterWidth", "GATE", "Shutter Width", 0.005f, 0.5f, 0.08f, "", 1.f, CrtControlKind::Continuous},
    {"shutterSpeed", "SCAN SPD", "Shutter Speed", -3.f, 3.f, 0.35f, "", 1.f, CrtControlKind::Continuous},
    {"shakeX", "SHAKE X", "Horizontal Shake (px)", 0.f, 32.f, 0.f, " px", 1.f, CrtControlKind::Continuous},
    {"shakeY", "SHAKE Y", "Vertical Shake (px)", 0.f, 32.f, 0.f, " px", 1.f, CrtControlKind::Continuous},
    {"shakeSpeed", "SHAKE SPD", "Shake Speed", 0.f, 12.f, 4.f, "", 1.f, CrtControlKind::Continuous},
    {"syncDrift", "DRIFT", "Horizontal Sync Drift (px)", 0.f, 48.f, 0.f, " px", 1.f, CrtControlKind::Continuous},
    {"noiseSeed", "SEED", "Seed", 0.f, 16777215.f, 0.f, "", 1.f, CrtControlKind::Integer},
    {"noiseType", "GRAIN TYPE", "Noise Type", 0.f, 9.f, 0.f, "", 1.f, CrtControlKind::Noise},
    {"noise", "NOISE", "Noise Amount", 0.f, 1.f, 0.015f, "", 1.f, CrtControlKind::Continuous},
    {"noiseSize", "GRAIN SIZE", "Noise Thread Length", 0.25f, 4.f, 1.2f, "", 1.f, CrtControlKind::Continuous},
    {"noiseClump", "CLUMPS", "Noise Clustering", 0.f, 1.f, 0.65f, "", 1.f, CrtControlKind::Continuous},
    {"noiseClumpSpeed", "EVOLVE", "Cluster Evolution", 0.f, 3.f, 0.35f, "", 1.f, CrtControlKind::Continuous},
    {"noiseBands", "BANDS", "Interference Bands", 0.f, 1.f, 0.5f, "", 1.f, CrtControlKind::Continuous},
    {"noiseSpeed", "NOISE SPD", "Noise Speed", 0.f, 2.f, 1.f, "", 1.f, CrtControlKind::Continuous},
    {"noiseChroma", "COLOR", "Chroma Noise", 0.f, 1.f, 0.15f, "", 1.f, CrtControlKind::Continuous},
    {"jitter", "JITTER", "Line Jitter (px)", 0.f, 12.f, 0.15f, " px", 1.f, CrtControlKind::Continuous},
    {"tracking", "TRACKING", "Tracking", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"flicker", "FLICKER", "Flicker", 0.f, 0.2f, 0.008f, "", 1.f, CrtControlKind::Continuous},
    {"pixelEnabled", "PIXEL", "Enable Pixel / Sci-Fi", 0.f, 1.f, 1.f, "", 1.f, CrtControlKind::Toggle},
    {"pixelMix", "PIX MIX", "Pixel Mix", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"pixelPattern", "PATTERN", "Raster Shape", 0.f, 7.f, 0.f, "", 1.f, CrtControlKind::Pattern},
    {"pixelPalette", "PALETTE", "Palette", 0.f, 6.f, 0.f, "", 1.f, CrtControlKind::Palette},
    {"pixelColorR", "RED", "Sci-Fi Color Red", 0.f, 1.f, 1.f, "", 1.f, CrtControlKind::Continuous},
    {"pixelColorG", "GREEN", "Sci-Fi Color Green", 0.f, 1.f, 0.158f, "", 1.f, CrtControlKind::Continuous},
    {"pixelColorB", "BLUE", "Sci-Fi Color Blue", 0.f, 1.f, 0.006f, "", 1.f, CrtControlKind::Continuous},
    {"pixelSize", "CELL SIZE", "Cell Size (px)", 3.f, 64.f, 10.f, " px", 1.f, CrtControlKind::Continuous},
    {"pixelAspect", "ASPECT", "Cell Aspect", 0.5f, 2.f, 1.f, "", 1.f, CrtControlKind::Continuous},
    {"pixelFill", "FILL", "Cell Fill", 0.2f, 1.f, 0.85f, "", 1.f, CrtControlKind::Continuous},
    {"pixelResponse", "RESPONSE", "Luminance Response", 0.3f, 3.f, 1.f, "", 1.f, CrtControlKind::Continuous},
    {"pixelSoftness", "SOFT", "Edge Softness", 0.f, 0.25f, 0.025f, "", 1.f, CrtControlKind::Continuous},
    {"pixelLevels", "LEVELS", "Tonal Levels", 2.f, 32.f, 16.f, "", 1.f, CrtControlKind::Integer},
    {"pixelQuantize", "QUANTIZE", "Quantization", 0.f, 1.f, 0.f, "", 1.f, CrtControlKind::Continuous},
    {"pixelBackground", "EMISSION", "Background Emission", 0.f, 0.15f, 0.006f, "", 1.f, CrtControlKind::Continuous},
}};

inline constexpr std::array<int, 10> crtColumnStarts{0, 8, 16, 24, 32, 40, 48, 56, 64, 71};
inline constexpr std::array<const char*, 9> crtColumnLabels{"TUBE / OUTPUT", "OPTICS / LIGHT", "BEAM / GLOW", "CHROMA / MONO", "TINT / SCAN", "MOTION / GRAIN", "RECEPTION", "PIXEL / PALETTE", "PIXEL / RASTER"};

inline const std::vector<std::string> crtMasks{
    "Aperture Grille / RGB",
    "Slot Mask / Aligned",
    "Shadow Mask / Classic",
    "Aperture Grille / BGR",
    "Grille / Black Matrix",
    "Slot Mask / Staggered",
    "Dot Mask / Inline",
    "Delta Triads",
    "Dot Mask / Hexagonal",
    "Oval Mask",
    "Diamond Mask",
    "RGB / Horizontal",
};

inline const std::vector<std::string> crtNoiseTypes{
    "Reception Snow",
    "Fine RF Noise",
    "Coarse Snow",
    "Horizontal Threads",
    "Impulse Noise",
    "Tape Dropouts",
    "Rolling Bands",
    "Hum / Interference",
    "Chroma Noise",
    "Clouded Reception",
};

inline const std::vector<std::string> crtPixelPatterns{
    "Dots",
    "Square Cells",
    "Diamonds",
    "Vertical Bars",
    "Horizontal Bars",
    "Cross Matrix",
    "Rings",
    "Segment Display",
};

inline const std::vector<std::string> crtPixelPalettes{
    "Source Color",
    "Phosphor Green",
    "Amber",
    "Ice Blue",
    "Magenta / Cyan",
    "Warm White",
    "Custom Color",
};

} // namespace video
