#include "panel_map.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

const std::array<int32_t, 64> HAMAMATSU_PANEL_MAP = {{
    47,45,39,37,38,36,46,44,55,53,63,61,62,60,54,52,
    43,41,35,33,34,32,42,40,51,49,59,57,58,56,50,48,
    10, 8, 2, 0, 3, 1,11, 9,18,16,26,24,27,25,19,17,
    14,12, 6, 4, 7, 5,15,13,22,20,30,28,31,29,23,21
}};

bool loadPanelMapFile(const std::string& path, std::array<int32_t, 64>& out,
                      std::string& err) {
    FILE* f = fopen(path.c_str(), "r");
    if (!f) { err = "cannot open '" + path + "'"; return false; }
    std::string content;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) content.append(buf, n);
    fclose(f);
    for (auto& ch : content)
        if (ch == ',' || ch == ';' || ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';

    std::vector<long> vals;
    const char* p = content.c_str();
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        char* end = nullptr;
        long v = strtol(p, &end, 10);
        if (end == p) { err = "bad token in '" + path + "'"; return false; }
        vals.push_back(v);
        p = end;
    }
    if (vals.size() != 64) {
        err = "panel map file '" + path + "' has " + std::to_string(vals.size()) +
              " entries, expected 64";
        return false;
    }
    for (int ch = 0; ch < 64; ch++) out[ch] = (int32_t)vals[ch];
    return true;
}

bool panelXY(const std::array<int32_t, 64>& pmap, int link, int ch, int& x, int& y) {
    if (link < 0 || link >= PANEL_NMATRIX || ch < 0 || ch >= 64) return false;
    int32_t p = pmap[ch];
    if (p < 0 || p >= 64) return false;
    int m = link;  // matrix index: 0=TL, 1=TR, 2=BL, 3=BR
    x = (m % PANEL_MATRICES) * PANEL_MATRIX_DIM + (p % PANEL_MATRIX_DIM);
    int rtop = (m / PANEL_MATRICES) * PANEL_MATRIX_DIM
             + (PANEL_MATRIX_DIM - 1 - p / PANEL_MATRIX_DIM);  // map rows are bottom-up
    y = PANEL_DIM - 1 - rtop;
    return true;
}

HitMap buildPanelMap(const HitMap& links, const std::array<int32_t, 64>& pmap,
                     std::string& err) {
    bool seen[64] = {};
    int inv[64];
    for (int ch = 0; ch < 64; ch++) {
        int32_t p = pmap[ch];
        if (p < 0 || p >= 64 || seen[p]) {
            err = "panel map is not a permutation of pixel indices 0..63";
            return HitMap(0, 0);
        }
        seen[p] = true;
        inv[p] = ch;
    }
    if (links.nlinks() < PANEL_NMATRIX) {
        err = "need at least " + std::to_string(PANEL_NMATRIX) +
              " links for the 2x2 panel (got " + std::to_string(links.nlinks()) + ")";
        return HitMap(0, 0);
    }

    // The panel is stored with row index r = y (0 at the BOTTOM, 0..15) and
    // column c = x (0 at the left), i.e. standard image axes with y=0 at the
    // bottom, like the Janus reference image. Matrix 0 (top-left) is then
    // y in 8..15, x in 0..7.
    HitMap panel(PANEL_DIM, PANEL_DIM);
    for (int r = 0; r < PANEL_DIM; r++) {        // r = y, 0 at the bottom
        for (int c = 0; c < PANEL_DIM; c++) {    // c = x, 0 at the left
            int rtop = PANEL_DIM - 1 - r;        // row counted from the top
            int m = (rtop / PANEL_MATRIX_DIM) * PANEL_MATRICES + (c / PANEL_MATRIX_DIM);
            // pixel index inside the 8x8 matrix: the Hamamatsu map numbers
            // its rows bottom-up (map row 0 = bottom of the matrix), which
            // equals y % 8 here
            int p = (r % PANEL_MATRIX_DIM) * PANEL_MATRIX_DIM + (c % PANEL_MATRIX_DIM);
            int ch = inv[p];
            if (ch < links.nch()) panel.add(r, c, links.get(m, ch));
        }
    }
    return panel;
}
