#pragma once
#include <array>
#include <cstdint>
#include <string>
#include "hitmap.h"

// 2x2 panel of 8x8 Hamamatsu SiPM matrices, one matrix per A5202 board
// (optical link): matrix 0 = top-left, 1 = top-right, 2 = bottom-left,
// 3 = bottom-right. The panel is 16x16 pixels, stored with standard image
// axes: row index r = y in 0..15 (0 at the BOTTOM), column c = x in 0..15
// (0 at the left), so plots have y=0 at the bottom like the Janus image.
constexpr int PANEL_MATRIX_DIM = 8;                                  // 8x8 SiPM per matrix
constexpr int PANEL_MATRICES   = 2;                                  // 2x2 matrices
constexpr int PANEL_DIM        = PANEL_MATRIX_DIM * PANEL_MATRICES;  // 16
constexpr int PANEL_NMATRIX    = PANEL_MATRICES * PANEL_MATRICES;     // 4

// Default Hamamatsu pixel map: HAMAMATSU_PANEL_MAP[ch] = pixel index
// (row-major 0..63 inside one 8x8 matrix, map row 0 = BOTTOM row of the
// matrix as displayed) read out by A5202 channel ch.
extern const std::array<int32_t, 64> HAMAMATSU_PANEL_MAP;

// Load a custom pixel map file: 64 integers (whitespace/comma separated),
// entry ch = pixel index of channel ch inside one 8x8 matrix.
// Returns false and sets err on failure.
bool loadPanelMapFile(const std::string& path, std::array<int32_t, 64>& out,
                      std::string& err);

// Build the 16x16 panel hit map from the per-link/per-channel map.
// Optical link i is taken as matrix i (i = 0..3). On failure an empty map
// is returned and err is set (bad pixel map or fewer than 4 links).
HitMap buildPanelMap(const HitMap& links, const std::array<int32_t, 64>& pmap,
                     std::string& err);

// Panel pixel (x, y) of a hit on optical link / channel ch, using the same
// conventions as buildPanelMap (x = column 0..15 left to right, y = row
// 0..15 bottom to top). Returns false if out of range.
bool panelXY(const std::array<int32_t, 64>& pmap, int link, int ch, int& x, int& y);
