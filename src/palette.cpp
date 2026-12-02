#include "palette.h"
#include <algorithm>
#include <cstdio>

const std::vector<std::pair<double, Rgb>> JANUS_PALETTE = {
    {0.0000, {0x2B, 0x00, 0x2D}},
    {0.0312, {0x3C, 0x00, 0x57}},
    {0.0625, {0x4B, 0x00, 0x83}},
    {0.0938, {0x57, 0x00, 0xAB}},
    {0.1250, {0x62, 0x00, 0xCD}},
    {0.1562, {0x6C, 0x01, 0xE7}},
    {0.1875, {0x75, 0x02, 0xF8}},
    {0.2188, {0x7D, 0x03, 0xFF}},
    {0.2500, {0x84, 0x04, 0xFE}},
    {0.2812, {0x8B, 0x06, 0xF4}},
    {0.3125, {0x92, 0x09, 0xE1}},
    {0.3438, {0x99, 0x0B, 0xC5}},
    {0.3750, {0x9F, 0x0F, 0xA2}},
    {0.4062, {0xA6, 0x13, 0x78}},
    {0.4375, {0xAC, 0x17, 0x4A}},
    {0.4688, {0xB1, 0x1C, 0x1B}},
    {0.5000, {0xB6, 0x21, 0x00}},
    {0.5312, {0xBB, 0x28, 0x00}},
    {0.5625, {0xC1, 0x2F, 0x00}},
    {0.5938, {0xC6, 0x37, 0x00}},
    {0.6250, {0xCB, 0x40, 0x00}},
    {0.6562, {0xD0, 0x4A, 0x00}},
    {0.6875, {0xD5, 0x56, 0x00}},
    {0.7188, {0xD9, 0x60, 0x00}},
    {0.7500, {0xDC, 0x6B, 0x00}},
    {0.7812, {0xE2, 0x7A, 0x00}},
    {0.8125, {0xE6, 0x89, 0x00}},
    {0.8438, {0xEB, 0x99, 0x00}},
    {0.8750, {0xEF, 0xAB, 0x00}},
    {0.9062, {0xF3, 0xBE, 0x00}},
    {0.9375, {0xF8, 0xD2, 0x00}},
    {0.9688, {0xFB, 0xE4, 0x00}},
    {1.0000, {0xFE, 0xFA, 0x00}},
};

Rgb janusPaletteColor(double t) {
    if (t <= JANUS_PALETTE.front().first) return JANUS_PALETTE.front().second;
    if (t >= JANUS_PALETTE.back().first)  return JANUS_PALETTE.back().second;
    for (size_t i = 1; i < JANUS_PALETTE.size(); i++) {
        if (t <= JANUS_PALETTE[i].first) {
            double t0 = JANUS_PALETTE[i - 1].first;
            double t1 = JANUS_PALETTE[i].first;
            double f = (t - t0) / (t1 - t0);
            const Rgb& a = JANUS_PALETTE[i - 1].second;
            const Rgb& b = JANUS_PALETTE[i].second;
            return {(uint8_t)(a.r + (b.r - a.r) * f),
                    (uint8_t)(a.g + (b.g - a.g) * f),
                    (uint8_t)(a.b + (b.b - a.b) * f)};
        }
    }
    return JANUS_PALETTE.back().second;
}

std::string janusPaletteGnuplot() {
    std::string s;
    char buf[48];
    for (size_t i = 0; i < JANUS_PALETTE.size(); i++) {
        snprintf(buf, sizeof buf, "%.4f '#%02X%02X%02X'%s",
                 JANUS_PALETTE[i].first,
                 JANUS_PALETTE[i].second.r, JANUS_PALETTE[i].second.g, JANUS_PALETTE[i].second.b,
                 i + 1 < JANUS_PALETTE.size() ? ", " : "");
        s += buf;
    }
    return s;
}
