#include "raw_reader.h"
#include "fers_format.h"
#include <cstdio>
#include <cinttypes>

namespace {

// Buffered little-endian 32-bit word stream with one-word pushback.
class WordStream {
public:
    explicit WordStream(FILE* fp) : fp_(fp) {}

    bool next(uint32_t& w) {
        if (have_push_) { w = push_; have_push_ = false; pos_++; return true; }
        unsigned char b[4];
        if (fread(b, 1, 4, fp_) != 4) return false;
        w = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
        pos_++;
        return true;
    }

    void push(uint32_t w) { push_ = w; have_push_ = true; }

    bool skip(uint64_t n) {
        for (uint64_t i = 0; i < n; i++) {
            uint32_t w;
            if (!next(w)) return false;
        }
        return true;
    }

private:
    FILE* fp_;
    uint32_t push_ = 0;
    bool have_push_ = false;
    uint64_t pos_ = 0;
};

} // namespace

bool RawFileReader::readFile(const std::string& path, const EventCallback& cb,
                             RawReaderStats* stats) {
    FILE* fp = fopen(path.c_str(), "rb");
    if (!fp) {
        fprintf(stderr, "error: cannot open '%s'\n", path.c_str());
        return false;
    }
    RawReaderStats local;
    RawReaderStats* st = stats ? stats : &local;
    st->files++;

    WordStream ws(fp);
    uint32_t w0, w1, w2;
    bool eof = false;

    while (!eof) {
        // scan for the two fixed tags (re-sync word by word on garbage)
        for (;;) {
            if (!ws.next(w0)) { eof = true; break; }
            if (w0 != FERS_BLK_TAG) { st->skipped_words++; continue; }
            if (!ws.next(w1)) { eof = true; break; }
            if (w1 != FERS_BLK_TAG) { st->skipped_words++; ws.push(w1); continue; }
            break;  // got tag tag
        }
        if (eof) break;
        if (!ws.next(w2)) break;

        int link = w2 & 0xFF;
        uint32_t nrows = (w2 >> 8) & 0xFFFFFF;
        if (nrows == 0 || nrows > (uint32_t)FERS_MAX_NROWS || link >= FERS_MAX_LINK) {
            st->skipped_words++;
            ws.push(w2);
            continue;
        }

        st->blocks++;

        // descriptor table: nrows rows x 8 words
        std::vector<uint32_t> table((size_t)nrows * 8);
        bool ok = true;
        for (size_t i = 0; i < table.size(); i++) {
            if (!ws.next(table[i])) { ok = false; break; }
        }
        if (!ok) break;

        // events, row by row, skipping filler gaps between them
        uint64_t last_pnt = 0;
        for (uint32_t r = 0; r < nrows; r++) {
            const uint32_t* row = &table[(size_t)r * 8];
            uint32_t evsize = row[0] & 0xFFFFFF;
            uint32_t pnt = ((row[0] >> 24) & 0xFF) | ((row[1] & 0xFFFFFF) << 8);
            if (evsize == 0 || evsize > (1u << 20) || pnt > (1u << 28) || pnt < last_pnt) {
                st->skipped_words++;  // corrupt row: skip event
                continue;
            }
            if (!ws.skip(pnt - last_pnt)) { ok = false; break; }
            st->skipped_words += pnt - last_pnt;

            RawEvent ev;
            ev.link   = link;
            ev.node   = row[7] & 0xFF;
            ev.dqf    = (row[7] >> 8) & 0xFF;
            ev.crc_err = (row[7] >> 16) & 0x1;
            ev.trgid  = (((uint64_t)row[3] >> 16) & 0xFFFF)
                      | ((uint64_t)row[4] << 16)
                      | ((uint64_t)(row[5] & 0xFF) << 48);
            ev.tstamp = (((uint64_t)row[1] >> 24) & 0xFF)
                      | ((uint64_t)row[2] << 8)
                      | ((uint64_t)(row[3] & 0xFFFF) << 40);
            ev.pktid  = ((uint64_t)(row[5] >> 8) & 0xFFFFFF)
                      | ((uint64_t)row[6] << 24);
            ev.evsize = evsize;
            ev.payload.resize(evsize);
            for (uint32_t i = 0; i < evsize; i++) {
                if (!ws.next(ev.payload[i])) { ok = false; break; }
            }
            if (!ok) break;
            last_pnt = (uint64_t)pnt + evsize;

            st->events++;
            st->per_link[link]++;
            st->per_dqf[ev.dqf]++;
            if (ev.crc_err) st->crc_errors++;
            if (cb) cb(ev);
        }
        if (!ok) break;
    }

    fclose(fp);
    return true;
}

bool RawFileReader::readFiles(const std::vector<std::string>& paths,
                              const EventCallback& cb, RawReaderStats* stats) {
    bool ok = true;
    for (auto& p : paths) {
        if (!readFile(p, cb, stats)) ok = false;
    }
    return ok;
}
