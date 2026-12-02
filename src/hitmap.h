#pragma once
#include <cstdint>
#include <string>
#include <vector>

// 2D map of hits per pixel: rows = optical links, columns = board channels.
class HitMap {
public:
    HitMap() : nlinks_(0), nch_(0) {}
    HitMap(int nlinks, int nch);

    void add(int link, int ch, uint64_t w = 1);
    uint64_t get(int link, int ch) const;
    uint64_t rowTotal(int link) const;  // sum over channels of one link
    int nlinks() const { return nlinks_; }
    int nch() const { return nch_; }
    uint64_t total() const { return total_; }
    uint64_t maxCount() const;

    // gnuplot "matrix" file (rows = links, cols = channels), for
    //   plot 'file' matrix with image
    bool writeMatrixDat(const std::string& path,
                        const std::string& header = "# hit map matrix: rows = link, columns = channel") const;
    // "x y z" file (link, ch, hits), for splot/pm3d
    bool writeXyzDat(const std::string& path,
                     const std::string& header = "# link channel hits") const;

private:
    int nlinks_, nch_;
    std::vector<uint64_t> m_;  // [link * nch + ch]
    uint64_t total_ = 0;
};
