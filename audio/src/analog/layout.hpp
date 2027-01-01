#pragma once
#include "dynamics.hpp"
#include "voice.hpp"
#include "extract.hpp"
namespace analog {
struct Control {
    const char *label, *name;
    double low, high, initial;
    const char* unit;
};
template <class T> struct Layout;
template <> struct Layout<PoleMix15> {
    static constexpr const char* title = "pole mix 15";
    static constexpr const char* inputs[] = {"IN L", "IN R"};
    static constexpr const char* outputs[] = {"L", "R", "P1", "P2", "P3", "P4", "RES L", "RES R"};
    static constexpr Control controls[] = {{"FREQ", "Frequency", 20, 18000, 1100, " Hz"},
                                           {"PEAK", "Resonance", 0, 1, .35, ""},
                                           {"MORPH", "Shape interpolation", 0, 1, .3, ""},
                                           {"SPREAD", "Pole spacing", 0, 1, 0, " oct"},
                                           {"DRIVE", "Input drive", 0, 1, .05, ""},
                                           {"BIAS", "Asymmetry", -1, 1, 0, ""},
                                           {"STEREO", "Stereo offset", -1, 1, 0, " oct"},
                                           {"MIX", "Wet mix", 0, 1, 1, ""},
                                           {"A", "Shape A", 0, 14, 0, ""},
                                           {"B", "Shape B", 0, 14, 12, ""}};
};
template <> struct Layout<OptoDyn> {
    static constexpr const char* title = "opto dyn";
    static constexpr const char* inputs[] = {"IN L", "IN R", "SIDE", "LIGHT", "RESET"};
    static constexpr const char* outputs[] = {"L", "R", "GR", "LIGHT", "MEM"};
    static constexpr Control controls[] = {{"REDUCE", "Peak reduction", 0, 2, .65, ""},
                                           {"GAIN", "Makeup gain", -12, 24, 6, " dB"},
                                           {"MEMORY", "Exposure memory", 0, 1, .45, ""},
                                           {"RETURN", "Recovery", 0, 1, .35, ""},
                                           {"GLOW", "Persistence", 0, 1, .15, ""},
                                           {"COLOR", "Colour", 0, 1, .2, ""},
                                           {"FOCUS", "Sidechain bass rejection", 0, 1, .3, ""},
                                           {"LINK", "Stereo link", 0, 1, 1, ""},
                                           {"MIX", "Wet mix", 0, 1, 1, ""}};
};
template <> struct Layout<SlewClip> {
    static constexpr const char* title = "slew clip";
    static constexpr const char* inputs[] = {"IN L", "IN R"};
    static constexpr const char* outputs[] = {"L", "R"};
    static constexpr Control controls[] = {
        {"DRIVE", "Drive", 0, 1, .28, ""},           {"WEIGHT", "Bass weight", 0, 1, .35, ""},
        {"SLEW", "Slew limit", 0, 1, .5, ""},        {"CLIP", "Threshold", 0, 1, .45, ""},
        {"BIAS", "Asymmetry", -1, 1, 0, ""},         {"FILTER", "Post low-pass", 200, 18000, 4300, " Hz"},
        {"SUPPLY", "Supply headroom", 0, 1, .5, ""}, {"MIX", "Wet mix", 0, 1, 1, ""},
        {"LEVEL", "Wet level", 0, 3, 1, " x"},       {"CURVE", "Clipper position", 0, 5, 0, ""}};
};
template <> struct Layout<HPLPMatrix> {
    static constexpr const char* title = "hp lp matrix";
    static constexpr const char* inputs[] = {"IN A", "IN B", "V/OCT"};
    static constexpr const char* outputs[] = {"L", "R", "HP", "LP"};
    static constexpr Control controls[] = {{"HP FREQ", "High-pass cutoff", 20, 16000, 150, " Hz"},
                                           {"HP PK", "High-pass resonance", 0, 1, .5, ""},
                                           {"LP FREQ", "Low-pass cutoff", 20, 16000, 2200, " Hz"},
                                           {"LP PK", "Low-pass resonance", 0, 1, .45, ""},
                                           {"DRIVE", "Drive", 0, 1, .15, ""},
                                           {"COUPLE", "Coupling", 0, 1, 1, ""},
                                           {"LOOP", "Feedback", -1, 1, 0, ""},
                                           {"COLOR", "Colour", 0, 1, .25, ""},
                                           {"TRACK", "Pitch tracking", -1, 1, 1, ""},
                                           {"ROUTE", "Routing", 0, 5, 0, ""}};
};
template <> struct Layout<TieglideCV> {
    static constexpr const char* title = "tieglide cv";
    static constexpr const char* inputs[] = {"PITCH", "GATE", "VEL", "ACCENT", "SLIDE"};
    static constexpr const char* outputs[] = {"PITCH", "GATE", "ENV", "VCA", "SWP", "MEM"};
    static constexpr Control controls[] = {{"DECAY", "Envelope decay", 10, 1800, 350, " ms"},
                                           {"A DEC", "Accent decay", 10, 700, 95, " ms"},
                                           {"ACCENT", "Accent amount", 0, 1, .8, ""},
                                           {"SLIDE", "Glide time", 0, 500, 65, " ms"},
                                           {"MEMORY", "Accent memory", 0, 1, .55, ""},
                                           {"SENSE", "Velocity threshold", 0, 10, 7, " V"},
                                           {"ATTACK", "Amplifier attack", .1, 100, 1.5, " ms"},
                                           {"REL", "Amplifier release", 1, 800, 35, " ms"},
                                           {"SWEEP", "Sweep inertia", 0, 1, .45, ""}};
};
template <> struct Layout<TieglideBass> {
    static constexpr const char* title = "tieglide bass";
    static constexpr const char* inputs[] = {"PITCH", "GATE", "VEL", "ACCENT", "SLIDE", "EXT"};
    static constexpr const char* outputs[] = {"OUT", "OSC", "ENV", "VCA", "SWP", "MEM"};
    static constexpr Control controls[] = {{"DECAY", "Envelope decay", 10, 1800, 350, " ms"},
                                           {"A DEC", "Accent decay", 10, 700, 95, " ms"},
                                           {"ACCENT", "Accent amount", 0, 1, .8, ""},
                                           {"SLIDE", "Glide time", 0, 500, 65, " ms"},
                                           {"MEMORY", "Accent memory", 0, 1, .55, ""},
                                           {"TUNE", "Tuning", -24, 24, -12, " st"},
                                           {"SHAPE", "Saw to pulse", 0, 1, .2, ""},
                                           {"CUTOFF", "Cutoff", 20, 12000, 370, " Hz"},
                                           {"PEAK", "Resonance", 0, 1, .62, ""},
                                           {"ENV", "Envelope depth", -4, 6, 3, " oct"},
                                           {"DRIVE", "Drive", 0, 1, .2, ""}};
};
template <> struct Layout<PitchTrace> {
    static constexpr const char* title = "pitch trace";
    static constexpr const char* inputs[] = {"AUDIO"};
    static constexpr const char* outputs[] = {"ENV", "V/OCT", "GATE", "TRIG", "BAND", "CONF"};
    static constexpr Control controls[] = {
        {"GAIN", "Input gain", 0, 5, 1, " x"},          {"LOW", "Low cut", 10, 800, 45, " Hz"},
        {"HIGH", "High cut", 900, 18000, 4500, " Hz"},  {"ATTACK", "Envelope attack", .1, 80, 2, " ms"},
        {"REL", "Envelope release", 1, 800, 70, " ms"}, {"GATE", "Gate threshold", .01, 5, .25, " V"},
        {"ONSET", "Transient rejection", 0, 1, .2, ""}, {"FLOOR", "Pitch floor", 45, 180, 55, " Hz"},
        {"TRUST", "Minimum confidence", .1, 1, .75, ""}};
};
} // namespace analog
