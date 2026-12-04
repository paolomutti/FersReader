#include "reconstruction.h"
#include "mle.h"
#include "panel_map.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <queue>

std::vector<Cluster> reconstruct(const std::vector<RecoHit>& hits,
                                 const RecoOpts& opt, RecoStats* stats,
                                 const ResponseMap* mle) {
    RecoStats local;
    RecoStats* st = stats ? stats : &local;
    std::vector<Cluster> out;

    std::vector<RecoHit> h = hits;
    std::sort(h.begin(), h.end(),
              [](const RecoHit& a, const RecoHit& b) { return a.t_ns < b.t_ns; });

    // 1) time clustering: consecutive hits with gap <= windowNs
    size_t i = 0;
    while (i < h.size()) {
        size_t j = i + 1;
        while (j < h.size() && h[j].t_ns - h[j - 1].t_ns <= opt.windowNs) j++;
        st->timeClusters++;

        // 2) split the time cluster into connected components of neighboring
        //    panel pixels (8-connectivity); non-neighbor hits form several clusters
        std::vector<RecoHit> group(h.begin() + i, h.begin() + j);
        std::vector<std::vector<RecoHit>> comps;
        {
            // seen[] is per hit (not per pixel): several hits may share one pixel
            std::vector<bool> seen(group.size(), false);
            for (size_t k = 0; k < group.size(); k++) {
                if (seen[k]) continue;
                std::vector<RecoHit> comp;
                comp.push_back(group[k]);  // the seed belongs to the component
                std::queue<size_t> q;
                q.push(k);
                seen[k] = true;
                while (!q.empty()) {
                    size_t cur = q.front(); q.pop();
                    int x = group[cur].px, y = group[cur].py;
                    for (size_t m = 0; m < group.size(); m++) {
                        if (seen[m]) continue;
                        int dx = std::abs(group[m].px - x), dy = std::abs(group[m].py - y);
                        if (dx <= 1 && dy <= 1) {  // 8-connectivity
                            seen[m] = true;
                            q.push(m);
                            comp.push_back(group[m]);
                        }
                    }
                }
                comps.push_back(std::move(comp));
            }
            if (comps.size() > 1) st->spatialSplits += comps.size() - 1;
        }

        // 3) size cuts + COG per component
        for (auto& comp : comps) {
            if ((int)comp.size() < opt.minSize) { st->discardedSmall++; continue; }
            // split oversized components into consecutive-in-time chunks
            size_t nchunks = ((int)comp.size() + opt.maxSize - 1) / opt.maxSize;
            if (nchunks > 1) st->splitBig += nchunks - 1;
            for (size_t c = 0; c < nchunks; c++) {
                size_t b = c * (size_t)opt.maxSize;
                size_t e = std::min(b + (size_t)opt.maxSize, comp.size());
                double sw = 0, sx = 0, sy = 0;
                for (size_t m = b; m < e; m++) {
                    double w = comp[m].w > 0 ? comp[m].w : 1.0;
                    sw += w;
                    sx += w * (comp[m].px + 0.5);
                    sy += w * (comp[m].py + 0.5);
                }
                Cluster cl;
                cl.t_ns  = comp[b].t_ns;
                cl.nhits = (int)(e - b);
                cl.w     = sw;
                if (sw > 0) {
                    cl.x_mm = sx / sw * opt.pixelMm;
                    cl.y_mm = sy / sw * opt.pixelMm;
                } else {  // unweighted mean if all weights are zero
                    for (size_t m = b; m < e; m++) {
                        cl.x_mm += (comp[m].px + 0.5);
                        cl.y_mm += (comp[m].py + 0.5);
                    }
                    cl.x_mm = cl.x_mm / cl.nhits * opt.pixelMm;
                    cl.y_mm = cl.y_mm / cl.nhits * opt.pixelMm;
                }
                if (mle) {  // maximum-likelihood position from the response map
                    double wsum[256] = {};
                    for (size_t m = b; m < e; m++) {
                        double w = comp[m].w > 0 ? comp[m].w : 1.0;
                        wsum[comp[m].py * PANEL_DIM + comp[m].px] += w;
                    }
                    std::vector<std::pair<int, double>> pixW;
                    for (int p = 0; p < 256; p++)
                        if (wsum[p] > 0) pixW.emplace_back(p, wsum[p]);
                    double bestLogL = 0;
                    auto pos = mle->estimate(pixW, bestLogL);
                    cl.mle_x = pos.first;
                    cl.mle_y = pos.second;
                }
                out.push_back(cl);
                st->accepted++;
            }
        }
        i = j;
    }
    return out;
}

bool writeClustersDat(const std::string& path, const std::vector<Cluster>& clusters) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    fprintf(f, "# t_ns x_mm y_mm weight nhits mle_x_mm mle_y_mm\n");
    for (const Cluster& c : clusters)
        fprintf(f, "%.1f %.3f %.3f %.1f %d %.3f %.3f\n",
                c.t_ns, c.x_mm, c.y_mm, c.w, c.nhits, c.mle_x, c.mle_y);
    fclose(f);
    return true;
}

HitMap buildRecoMap(const std::vector<Cluster>& clusters, double pixelMm) {
    HitMap map(PANEL_DIM, PANEL_DIM);
    for (const Cluster& c : clusters) {
        double x = c.mle_x >= 0 ? c.mle_x : c.x_mm;
        double y = c.mle_y >= 0 ? c.mle_y : c.y_mm;
        int px = (int)std::lround(x / pixelMm - 0.5);
        int py = (int)std::lround(y / pixelMm - 0.5);
        if (px < 0) px = 0; if (px >= PANEL_DIM) px = PANEL_DIM - 1;
        if (py < 0) py = 0; if (py >= PANEL_DIM) py = PANEL_DIM - 1;
        map.add(py, px, 1);
    }
    return map;
}

HitMap buildVirtualMap(const std::vector<Cluster>& clusters,
                       double pixelMm, double virtMm) {
    int os = (int)std::lround(pixelMm / virtMm);
    if (os < 1) os = 1;
    int dim = PANEL_DIM * os;
    HitMap map(dim, dim);
    for (const Cluster& c : clusters) {
        double x = c.mle_x >= 0 ? c.mle_x : c.x_mm;
        double y = c.mle_y >= 0 ? c.mle_y : c.y_mm;
        int px = (int)std::floor(x / virtMm);
        int py = (int)std::floor(y / virtMm);
        if (px < 0) px = 0; if (px >= dim) px = dim - 1;
        if (py < 0) py = 0; if (py >= dim) py = dim - 1;
        map.add(py, px, 1);
    }
    return map;
}
