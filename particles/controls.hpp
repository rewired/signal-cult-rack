#pragma once
#include "engine.hpp"
#include <string>
#include <vector>

namespace particles {
struct ControlLayout {
    const char* name;
    std::array<const char*, 8> labels;
    Controls defaults;
    std::array<const char*, 8> ports;
    std::vector<std::string> modes, options;
    const char* option;
};
inline const ControlLayout specs[] = {
    {"Imprint",
     {"Position", "Speed", "Threshold", "Contrast", "Range", "Motion", "Spread", "Smooth"},
     {.5, .4, .12, .6, .7, .25, 1, .12},
     {"IMAGE", "SYNC", "TRIG", "V/OCT", "VEL", "PAN", "DENS", "AUDIO"},
     {"Edge scan", "Brightness", "Motion", "Orbit"},
     {"D minor", "Chromatic", "Free"},
     "Scale"},
    {"Dust",
     {"Density", "Order", "Matter", "Scale", "Entropy", "Gravity", "Space", "Level"},
     {.45, .65, .6, .3, .4, .35, .7, .8},
     {"TRIG", "V/OCT", "VEL", "RST", "CLICK", "PIP", "L", "R"},
     {"Click + sine", "Noise + sine", "Crackle"},
     {"125 ms", "250 ms", "62.5 ms"},
     "Grid"},
    {"Decay",
     {"Memory", "Regen", "Wear", "Scatter", "Reverse", "Pitch", "Damping", "Mix"},
     {.35, .55, .3, .4, 0, .5, .25, .5},
     {"L", "R", "FREEZE", "RST", "WET L", "WET R", "L", "R"},
     {"Multi-head", "Ping pong"},
     {"4 heads", "2 heads", "1 head"},
     "Read heads"},
    {"Corrupt",
     {"Chance", "Length", "Repeat", "Reverse", "Jitter", "Bits", "Freeze", "Mix"},
     {.45, .25, .55, 0, .2, .3, 0, 1},
     {"L", "R", "IMAGE", "CLK", "IMAGE", "EVENT", "L", "R"},
     {"Dropout", "Repeat", "Reverse", "Bit crush"},
     {"125 ms", "250 ms", "500 ms"},
     "Internal interval"}};
} // namespace particles
