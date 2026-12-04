#include "mle.h"
#include "panel_map.h"
#include <cmath>
#include <cstdio>
#include <sstream>

bool ResponseMap::load(const std::string& path, const std::array<int32_t, 64>& pmap,
                       int matrix, double pixel_mm, std::string& err) {
    FILE* f = fopen(path.c_str(), "r");
    if (!f) { err = "cannot open '" + path + "'"; return false; }
    std::vector<double> tok;
    {
        char buf[65536];
        while (fgets(buf, sizeof buf, f)) {
            std::string line = buf;
            size_t h = line.find('#');
            if (h != std::string::npos) line.erase(h);
            std::istringstream ss(line);
            double v;
            while (ss >> v) tok.push_back(v);
        }
        fclose(f);
    }
    if (tok.empty()) { err = "empty response file '" + path + "'"; return false; }

    // format 1: "NX NY" + NX*NY*256 values (2D panel grid)
    if (tok.size() >= 2 && tok[0] == std::floor(tok[0]) && tok[1] == std::floor(tok[1]) &&
        tok[0] > 0 && tok[1] > 0 &&
        tok.size() == 2 + (size_t)tok[0] * (size_t)tok[1] * 256) {
        return load2D(tok, 2, (long)tok[0], (long)tok[1], pixel_mm * 16.0, err);
    }
    // format 2: "nx ny nz sx sy sz" + nx*ny*nz cells of (ce + 65 probs),
    // one 8x8 matrix face (pix_prob[0..64])
    if (tok.size() >= 6 && tok[0] == std::floor(tok[0]) && tok[1] == std::floor(tok[1]) &&
        tok[2] == std::floor(tok[2]) && tok[0] > 0 && tok[1] > 0 && tok[2] > 0 &&
        tok.size() == 6 + (size_t)tok[0] * (size_t)tok[1] * (size_t)tok[2] * 66) {
        return loadOptics(tok, 6, (long)tok[0], (long)tok[1], (long)tok[2],
                          tok[3], tok[4], pmap, matrix, err);
    }
    // format 3: full 2x2 panel optics map "nx ny nz sx sy sz" +
    // nx*ny*nz cells of (ce + pix_prob[0..256]), pix_prob[0..255] = panel pixel
    if (tok.size() >= 6 && tok[0] == std::floor(tok[0]) && tok[1] == std::floor(tok[1]) &&
        tok[2] == std::floor(tok[2]) && tok[0] > 0 && tok[1] > 0 && tok[2] > 0 &&
        tok.size() == 6 + (size_t)tok[0] * (size_t)tok[1] * (size_t)tok[2] * 258) {
        return loadOpticsFull(tok, 6, (long)tok[0], (long)tok[1], (long)tok[2],
                              tok[3], tok[4], err);
    }
    err = "response file '" + path + "' matches no known format: expected "
          "'NX NY' + NX*NY*256 values, or 'gaussian[:SIGMA]', or "
          "'nx ny nz sx sy sz' + nx*ny*nz*(ce + pix_prob[0..64]) per-matrix cells, "
          "or nx*ny*nz*(ce + pix_prob[0..256]) full-panel cells (has " +
          std::to_string(tok.size()) + " values)";
    return false;
}

bool ResponseMap::load2D(const std::vector<double>& tok, size_t off,
                         long nx, long ny, double panel_mm, std::string& err) {
    (void)err;
    nx_ = (int)nx;
    ny_ = (int)ny;
    ox_ = oy_ = 0;
    dx_ = panel_mm / nx_;
    dy_ = panel_mm / ny_;
    r_.assign((size_t)nx_ * ny_ * 256, 0.0f);
    for (size_t i = 0; i < r_.size(); i++) {
        double v = tok[off + i];
        r_[i] = (float)(v < 0 ? 0 : v);
    }
    return true;
}

bool ResponseMap::loadOptics(const std::vector<double>& tok, size_t off,
                             long nx, long ny, long nz, double sx, double sy,
                             const std::array<int32_t, 64>& pmap, int matrix,
                             std::string& err) {
    // inverse panel map: physical pixel -> channel
    int inv[64];
    bool seen[64] = {};
    for (int ch = 0; ch < 64; ch++) {
        int32_t p = pmap[ch];
        if (p < 0 || p >= 64 || seen[p]) {
            err = "panel map is not a permutation of 0..63";
            return false;
        }
        seen[p] = true;
        inv[p] = ch;
    }

    // The xy lattice is placed on the full panel (2x2 matrices). If a single
    // matrix is selected, only its quadrant is filled (the rest stays zero).
    nx_ = (int)(2 * nx);
    ny_ = (int)(2 * ny);
    ox_ = oy_ = 0;
    dx_ = sx / nx;   // mm per node; panel is 2*sx wide
    dy_ = sy / ny;

    std::vector<double> acc((size_t)nx_ * ny_ * 256, 0.0);
    std::vector<double> wsum((size_t)nx_ * ny_, 0.0);

    size_t p = off;
    for (long iz = 0; iz < nz; iz++) {
        for (long iy = 0; iy < ny; iy++) {
            for (long ix = 0; ix < nx; ix++) {
                double ce = tok[p++];
                if (ce > 0) {
                    for (int m = 0; m < 4; m++) {
                        if (matrix >= 0 && m != matrix) continue;
                        int IX = (m % 2) * (int)nx + (int)ix;
                        int IY = (m < 2 ? (int)ny : 0) + (int)iy;
                        long node = (long)IY * nx_ + IX;
                        wsum[node] += ce;
                        for (int pix = 0; pix < 64; pix++) {
                            double prob = tok[p + pix];  // pix_prob[0..63]
                            int ch = inv[pix];
                            int px, py;
                            if (!panelXY(pmap, m, ch, px, py)) continue;
                            acc[(size_t)node * 256 + py * 16 + px] += ce * prob;
                        }
                    }
                }
                p += 65;  // skip pix_prob[0..64]
            }
        }
    }

    r_.assign((size_t)nx_ * ny_ * 256, 0.0f);
    for (size_t n = 0; n < (size_t)nx_ * ny_; n++) {
        double ws = wsum[n] > 0 ? wsum[n] : 1.0;
        for (int q = 0; q < 256; q++) {
            double v = acc[n * 256 + q] / ws;
            r_[n * 256 + q] = (float)(v < 0 ? 0 : v);
        }
    }
    return true;
}

bool ResponseMap::makeGaussian(int nx, int ny, double sigma_mm, double pixel_mm) {
    if (nx < 2 || ny < 2 || sigma_mm <= 0 || pixel_mm <= 0) return false;
    nx_ = nx;
    ny_ = ny;
    ox_ = oy_ = 0;
    dx_ = (PANEL_DIM * pixel_mm) / nx_;
    dy_ = (PANEL_DIM * pixel_mm) / ny_;
    r_.assign((size_t)nx_ * ny_ * 256, 0.0f);
    for (int iy = 0; iy < ny_; iy++) {
        for (int ix = 0; ix < nx_; ix++) {
            double x = ox_ + (ix + 0.5) * dx_, y = oy_ + (iy + 0.5) * dy_;
            for (int py = 0; py < PANEL_DIM; py++) {
                for (int px = 0; px < PANEL_DIM; px++) {
                    double cx = (px + 0.5) * pixel_mm, cy = (py + 0.5) * pixel_mm;
                    double d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                    r_[((size_t)iy * nx_ + ix) * 256 + py * PANEL_DIM + px] =
                        (float)std::exp(-d2 / (2 * sigma_mm * sigma_mm));
                }
            }
        }
    }
    return true;
}

bool ResponseMap::loadOpticsFull(const std::vector<double>& tok, size_t off,
                                 long nx, long ny, long nz, double sx, double sy,
                                 std::string& err) {
    (void)err;
    nx_ = (int)nx;
    ny_ = (int)ny;
    ox_ = oy_ = 0;
    dx_ = sx / nx_;  // lattice covers the full panel [0,sx] x [0,sy]
    dy_ = sy / ny_;
    std::vector<double> acc((size_t)nx_ * ny_ * 256, 0.0);
    std::vector<double> wsum((size_t)nx_ * ny_, 0.0);
    size_t p = off;
    for (long iz = 0; iz < nz; iz++) {
        for (long iy = 0; iy < ny; iy++) {
            for (long ix = 0; ix < nx; ix++) {
                double ce = tok[p++];
                if (ce > 0) {
                    long node = iy * nx_ + ix;
                    wsum[node] += ce;
                    for (int q = 0; q < 256; q++)  // pix_prob[0..255] = panel pixel
                        acc[(size_t)node * 256 + q] += ce * tok[p + q];
                }
                p += 257;  // skip pix_prob[0..256] (pix_prob[256] = lost, ignored)
            }
        }
    }
    r_.assign((size_t)nx_ * ny_ * 256, 0.0f);
    for (size_t n = 0; n < (size_t)nx_ * ny_; n++) {
        double ws = wsum[n];
        for (int q = 0; q < 256; q++) {
            double v = ws > 0 ? acc[n * 256 + q] / ws : 0.0;
            r_[n * 256 + q] = (float)(v < 0 ? 0 : v);
        }
    }
    return true;
}

double ResponseMap::logLAt(double x_mm, double y_mm,
                           const std::vector<std::pair<int, double>>& pixW) const {
    const double eps = 1e-12;
    double gx = (x_mm - ox_) / dx_ - 0.5;
    double gy = (y_mm - oy_) / dy_ - 0.5;
    if (gx < 0) gx = 0;
    if (gy < 0) gy = 0;
    if (gx > nx_ - 1) gx = nx_ - 1.000001;
    if (gy > ny_ - 1) gy = ny_ - 1.000001;
    int ix = (int)std::floor(gx), iy = (int)std::floor(gy);
    if (ix > nx_ - 2) ix = nx_ - 2;
    if (iy > ny_ - 2) iy = ny_ - 2;
    if (ix < 0) ix = 0;
    if (iy < 0) iy = 0;
    double fx = gx - ix, fy = gy - iy;

    double ll = 0;
    for (const auto& pw : pixW) {
        int q = pw.first;
        double r00 = at(iy * nx_ + ix, q);
        double r10 = at(iy * nx_ + ix + 1, q);
        double r01 = at((iy + 1) * nx_ + ix, q);
        double r11 = at((iy + 1) * nx_ + ix + 1, q);
        double r = (r00 * (1 - fx) + r10 * fx) * (1 - fy) +
                   (r01 * (1 - fx) + r11 * fx) * fy;
        ll += pw.second * std::log(r + eps);
    }
    return ll;
}

std::pair<double, double> ResponseMap::estimate(
        const std::vector<std::pair<int, double>>& pixW, double& bestLogL) const {
    const double eps = 1e-12;
    double totalW = 0;
    for (const auto& pw : pixW) totalW += pw.second;
    // global search over the response nodes
    double best = -1e300;
    int bx = 0, by = 0;
    for (int iy = 0; iy < ny_; iy++) {
        for (int ix = 0; ix < nx_; ix++) {
            int node = iy * nx_ + ix;
            double ll = 0;
            for (const auto& pw : pixW)
                ll += pw.second * std::log(at(node, pw.first) + eps);
            if (ll > best) { best = ll; bx = ix; by = iy; }
        }
    }
    // no node has any response for these pixels: no information, the caller
    // falls back to the center of gravity
    if (totalW <= 0 || best <= totalW * std::log(eps) + 1e-9) {
        bestLogL = best;
        return {-1.0, -1.0};
    }
    // local refinement: 21x21 sub-grid around the best node (+-1 node, /10)
    double x0 = ox_ + (bx + 0.5) * dx_;
    double y0 = oy_ + (by + 0.5) * dy_;
    double step = dx_ / 10.0;
    double bxm = x0, bym = y0, bl = best;
    for (int dy = -10; dy <= 10; dy++) {
        for (int dx = -10; dx <= 10; dx++) {
            double x = x0 + dx * step, y = y0 + dy * step;
            if (x < 0 || y < 0) continue;
            double ll = logLAt(x, y, pixW);
            if (ll > bl) { bl = ll; bxm = x; bym = y; }
        }
    }
    bestLogL = bl;
    return {bxm, bym};
}
