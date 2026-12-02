#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct Rgb {
    uint8_t r, g, b;
};

// Heat-map colormap sampled from the colorbar of the Janus "raw image"
// reference (matplotlib-inferno-like: dark purple at min, yellow at max),
// used for both the gnuplot .plt scripts and the built-in PNG renderer so the
// output matches the reference image. t in [0,1]: 0 = min, 1 = max.
extern const std::vector<std::pair<double, Rgb>> JANUS_PALETTE;

// Piecewise-linear lookup in JANUS_PALETTE.
Rgb janusPaletteColor(double t);

// Body of gnuplot's "set palette defined (...)" for JANUS_PALETTE.
std::string janusPaletteGnuplot();
