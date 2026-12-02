// Generates synthetic FERS raw (.frd) files in data/ for testing FersReader.
// The files follow exactly the DT5215 concentrator stream layout parsed by
// src/raw_reader.cpp (see src/fers_format.h):
//   block = [0xFFFFFFFF, 0xFFFFFFFF, (nrows<<8)|link] + table(nrows*8) + data
// Content: 4 optical links (one A5202 each), timing-mode events (dqf 0x02)
// with random hits; link 0 channel 5 and link 1 channel 3 are "hot" pixels.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <algorithm>
#include <string>
#include <vector>

static void put32(std::vector<uint32_t>& v, uint32_t w) { v.push_back(w); }
static void putLE(FILE* f, uint32_t w) {
    unsigned char b[4] = {(unsigned char)w, (unsigned char)(w >> 8),
                          (unsigned char)(w >> 16), (unsigned char)(w >> 24)};
    fwrite(b, 1, 4, f);
}

struct Ev {
    uint8_t dqf;
    int node = 0;
    uint64_t trgid, tstamp, pktid;
    std::vector<uint32_t> payload;
};

static void appendBlock(std::vector<uint32_t>& out, int link, const std::vector<Ev>& evs,
                        bool gaps) {
    uint32_t nrows = (uint32_t)evs.size();
    put32(out, 0xFFFFFFFFu);
    put32(out, 0xFFFFFFFFu);
    put32(out, (nrows << 8) | (uint32_t)link);
    size_t tablePos = out.size();
    out.resize(tablePos + (size_t)nrows * 8, 0);
    uint32_t pnt = 0;
    for (size_t i = 0; i < evs.size(); i++) {
        const Ev& ev = evs[i];
        if (gaps && i > 0 && (i % 2 == 1)) {  // filler words between events
            for (int g = 0; g < 3; g++) put32(out, 0xDEADBEEFu);
            pnt += 3;
        }
        uint32_t* row = &out[tablePos + i * 8];
        uint32_t evsize = (uint32_t)ev.payload.size();
        uint64_t ts = ev.tstamp & 0xFFFFFFFFFFFFull;
        uint64_t tg = ev.trgid & 0xFFFFFFFFFFFFull;
        uint64_t pk = ev.pktid & 0xFFFFFFFFFFFFull;
        row[0] = (evsize & 0xFFFFFF) | (((pnt >> 0) & 0xFF) << 24);
        row[1] = ((pnt >> 8) & 0xFFFFFF) | ((uint32_t)(ts & 0xFF) << 24);
        row[2] = (uint32_t)((ts >> 8) & 0xFFFFFFFFu);
        row[3] = (uint32_t)((ts >> 40) & 0xFFFF) | ((uint32_t)(tg & 0xFFFF) << 16);
        row[4] = (uint32_t)((tg >> 16) & 0xFFFFFFFFu);
        row[5] = (uint32_t)(tg >> 48) | ((uint32_t)(pk & 0xFFFFFF) << 8);
        row[6] = (uint32_t)((pk >> 24) & 0xFFFFFFFFu);
        row[7] = (uint32_t)ev.node | ((uint32_t)ev.dqf << 8) | (0xFFFFu << 17);
        for (uint32_t w : ev.payload) put32(out, w);
        pnt += evsize;
    }
}

static void writeFile(const std::string& path, const std::vector<uint32_t>& words) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path.c_str()); return; }
    for (uint32_t w : words) putLE(f, w);
    fclose(f);
    printf("wrote %s (%zu words)\n", path.c_str(), words.size());
}

// A5202 hit word: bit31=0, ch[30:25], ToT[24:16], ToA[15:0]
static uint32_t hitWord(int ch, uint32_t toa, uint32_t tot) {
    return ((uint32_t)(ch & 0x7F) << 25) | ((tot & 0x1FF) << 16) | (toa & 0xFFFF);
}
static uint32_t trefWord(std::mt19937& rng) {
    return 0x80000000u | (rng() & 0x7FFFFFFFu);
}

int main() {
    std::mt19937 rng(42);
    auto uni = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };

    // timing-mode file: 4 links x 3 blocks x 3 events, plus one service
    // event (dqf 0x2F) that must be skipped
    std::vector<uint32_t> out;
    uint64_t trg = 1000, ts = 500000;
    for (int link = 0; link < 4; link++) {
        for (int blk = 0; blk < 3; blk++) {
            std::vector<Ev> evs;
            for (int e = 0; e < 3; e++) {
                Ev ev;
                ev.dqf = 0x02;  // DTQ_TIMING
                ev.node = 0;
                ev.trgid = trg++; ev.tstamp = ts; ev.pktid = trg;
                ts += 137;
                std::vector<int> chans;
                int nh = uni(2, 4);
                for (int h = 0; h < nh; h++) chans.push_back(uni(0, 63));
                if (uni(0, 2) == 0) chans.push_back(link == 0 ? 5 : 3);  // hot pixels
                std::vector<uint32_t> pl;
                pl.push_back(trefWord(rng));  // Tref word (bit31 = 1)
                for (int ch : chans)
                    pl.push_back(hitWord(ch, uni(20, 250), uni(20, 500)));
                ev.payload = pl;
                evs.push_back(ev);
            }
            if (link == 0 && blk == 0) {  // one service event to be skipped
                Ev sv; sv.dqf = 0x2F; sv.node = 0; sv.trgid = trg++; sv.tstamp = ts; sv.pktid = 0;
                for (int i = 0; i < 10; i++) sv.payload.push_back(0xABCD0000 + i);
                evs.insert(evs.begin(), sv);
            }
            appendBlock(out, link, evs, blk == 1);
        }
    }
    writeFile("data/sample_timing.frd", out);

    // spectroscopy+timing mode file: 4 links x 4 blocks x 2 events, dqf 0x03
    // (16-bit energy halves) and 0x13 (one word with both gains), plus the
    // trailing ToA+ToT list; hot pixels (link0,ch5) and (link1,ch3)
    {
        std::vector<uint32_t> out;
        uint64_t trg = 5000, ts = 900000;
        auto ampOf = [&](int link, int ch) {
            if (link == 0 && ch == 5) return 3000 + uni(-10, 10);
            if (link == 1 && ch == 3) return 6000 + uni(-10, 10);
            return uni(100, 12000);
        };
        for (int link = 0; link < 4; link++) {
            for (int blk = 0; blk < 4; blk++) {
                std::vector<Ev> evs;
                for (int e = 0; e < 2; e++) {
                    Ev ev;
                    ev.dqf = (e % 2 == 0) ? 0x03 : 0x13;  // DTQ_TSPECT
                    ev.node = 0;
                    ev.trgid = trg++; ev.tstamp = ts; ev.pktid = trg;
                    ts += 211;
                    std::vector<int> chans;
                    int nh = uni(1, 3);
                    for (int h = 0; h < nh; h++) chans.push_back(uni(0, 63));
                    if (uni(0, 1) == 0) chans.push_back(link == 0 ? 5 : 3);
                    std::sort(chans.begin(), chans.end());
                    chans.erase(std::unique(chans.begin(), chans.end()), chans.end());
                    uint64_t chmask = 0;
                    for (int ch : chans) chmask |= (1ull << ch);
                    std::vector<uint32_t> pl;
                    pl.push_back((uint32_t)(chmask >> 32));          // high word first
                    pl.push_back((uint32_t)(chmask & 0xFFFFFFFFu));  // low word
                    if (ev.dqf & 0x10) {  // both gains, one word per channel
                        for (int ch : chans) {
                            uint32_t hg = ampOf(link, ch);
                            uint32_t lg = hg / 10;
                            pl.push_back(((lg & 0x3FFF) << 16) | (hg & 0x3FFF));
                        }
                    } else {  // 16-bit halves: low half of word, then high half
                        std::vector<uint32_t> ens;
                        for (int ch : chans) ens.push_back(ampOf(link, ch) & 0x3FFF);
                        for (size_t i = 0; i < ens.size(); i += 2) {
                            uint32_t w = ens[i];
                            if (i + 1 < ens.size()) w |= (ens[i + 1] << 16);
                            pl.push_back(w);
                        }
                    }
                    pl.push_back(trefWord(rng));  // TSPECT trailing timing list
                    for (int ch : chans)
                        pl.push_back(hitWord(ch, uni(20, 250), uni(20, 500)));
                    ev.payload = pl;
                    evs.push_back(ev);
                }
                appendBlock(out, link, evs, blk == 2);
            }
        }
        writeFile("data/sample_spectro_timing.frd", out);
    }
    return 0;
}
