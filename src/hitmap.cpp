#include "hitmap.h"
#include <cstdio>

HitMap::HitMap(int nlinks, int nch) : nlinks_(nlinks), nch_(nch) {
    m_.assign((size_t)nlinks_ * nch_, 0);
}

void HitMap::add(int link, int ch, uint64_t w) {
    if (link < 0 || link >= nlinks_ || ch < 0 || ch >= nch_) return;
    m_[(size_t)link * nch_ + ch] += w;
    total_ += w;
}

uint64_t HitMap::get(int link, int ch) const {
    if (link < 0 || link >= nlinks_ || ch < 0 || ch >= nch_) return 0;
    return m_[(size_t)link * nch_ + ch];
}

uint64_t HitMap::rowTotal(int link) const {
    if (link < 0 || link >= nlinks_) return 0;
    uint64_t s = 0;
    for (int c = 0; c < nch_; c++) s += m_[(size_t)link * nch_ + c];
    return s;
}

uint64_t HitMap::maxCount() const {
    uint64_t mx = 0;
    for (auto v : m_) if (v > mx) mx = v;
    return mx;
}

bool HitMap::writeMatrixDat(const std::string& path, const std::string& header) const {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    fprintf(f, "%s\n", header.c_str());
    for (int l = 0; l < nlinks_; l++) {
        for (int c = 0; c < nch_; c++)
            fprintf(f, "%llu%c", (unsigned long long)get(l, c), c + 1 == nch_ ? '\n' : ' ');
    }
    fclose(f);
    return true;
}

bool HitMap::writeXyzDat(const std::string& path, const std::string& header) const {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    fprintf(f, "%s\n", header.c_str());
    for (int l = 0; l < nlinks_; l++)
        for (int c = 0; c < nch_; c++)
            fprintf(f, "%d %d %llu\n", l, c, (unsigned long long)get(l, c));
    fclose(f);
    return true;
}
