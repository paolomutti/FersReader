#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "hitmap.h"

class ResponseMap;  // mle.h

// One hit prepared for position reconstruction: absolute time
// (descriptor tstamp * 8 ns + ToA * 0.5 ns), panel pixel and weight
// (ToT in timing mode, ADC amplitude otherwise).
struct RecoHit {
    int    link = 0;       // optical link / board
    int    px = 0, py = 0; // panel pixel (x = column, y = row, 0 at bottom)
    double t_ns = 0;       // absolute time in ns
    double w   = 0;        // weight (ToT LSB or ADC amplitude)
};

// One reconstructed cluster: center of gravity of its hits, plus the
// maximum-likelihood position when a simulated response map is used
// (mle_x/mle_y = -1 when MLE is not available/applicable -> use the COG).
struct Cluster {
    double t_ns  = 0;      // time of the first hit of the cluster
    double x_mm  = 0, y_mm = 0;  // center of gravity, mm (pixel centers)
    double w     = 0;      // sum of the hit weights
    int    nhits = 0;
    double mle_x = -1, mle_y = -1;  // ML position (mm) from the response map
};

struct RecoOpts {
    double windowNs  = 100.0;  // max time gap between consecutive hits of a cluster
    int    minSize   = 1;      // clusters smaller than this are discarded
    int    maxSize   = 64;     // clusters bigger than this are split into several
    double pixelMm   = 3.0;    // SiPM pixel pitch, mm
};

struct RecoStats {
    size_t timeClusters   = 0;  // clusters found by the time window alone
    size_t spatialSplits  = 0;  // extra clusters from splitting non-neighbor pixels
    size_t discardedSmall = 0;  // clusters dropped because nhits < minSize
    size_t splitBig       = 0;  // extra clusters from splitting nhits > maxSize
    size_t accepted       = 0;  // clusters in the output
};

// Sort the hits by absolute time and group them into clusters: consecutive
// hits whose time gap is <= windowNs form one time cluster. Each time
// cluster is then split into connected components of neighboring panel
// pixels (8-connectivity); components smaller than minSize are discarded,
// components bigger than maxSize are split into consecutive-in-time chunks
// of at most maxSize hits. The COG of every surviving cluster is computed
// with the hit weights; if mle != nullptr, the maximum-likelihood position
// from the simulated response map is computed as well (cluster.mle_x/y).
// The boards share the same 8 ns clock started together by the DT5215, so
// tstamp + ToA is one global time axis across all links.
std::vector<Cluster> reconstruct(const std::vector<RecoHit>& hits,
                                 const RecoOpts& opt, RecoStats* stats = nullptr,
                                 const ResponseMap* mle = nullptr);

// "t_ns x_mm y_mm weight nhits mle_x_mm mle_y_mm" table, gnuplot-readable.
bool writeClustersDat(const std::string& path, const std::vector<Cluster>& clusters);

// 16x16 panel map with one count per accepted cluster at its (MLE if
// available, else COG) pixel.
HitMap buildRecoMap(const std::vector<Cluster>& clusters, double pixelMm);

// Oversampled virtual-pixel map: one count per accepted cluster in the
// virtual pixel of size virt_mm containing its (MLE if available, else COG)
// position. The map dimension is PANEL_DIM * round(pixel_mm / virt_mm) per
// side (e.g. 3.0/0.3 -> 160x160).
HitMap buildVirtualMap(const std::vector<Cluster>& clusters,
                       double pixelMm, double virtMm);
