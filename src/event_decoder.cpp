#include "event_decoder.h"
#include "fers_format.h"
#include <cstring>

const char* acqModeName(AcqMode m) {
    switch (m) {
        case AcqMode::Auto:          return "auto";
        case AcqMode::Timing:        return "timing";
        case AcqMode::SpectroTiming: return "spectroscopy-timing";
    }
    return "?";
}

bool parseAcqMode(const std::string& s, AcqMode& m) {
    if (s == "auto")                  { m = AcqMode::Auto;          return true; }
    if (s == "timing" || s == "list"){ m = AcqMode::Timing;        return true; }
    if (s == "spectro_timing" || s == "spectroscopy-timing" || s == "tspect" || s == "spectro-timing") {
        m = AcqMode::SpectroTiming; return true;
    }
    return false;
}

static bool isTimingDqf(uint8_t dqf) { return (dqf & 0x0F) == DTQ_TIMING; }
static bool isSpectDqf(uint8_t dqf) {
    uint8_t q = dqf & 0x0F;
    return q == DTQ_SPECT || q == DTQ_TSPECT;
}

bool isDataDqf(uint8_t dqf) { return isTimingDqf(dqf) || isSpectDqf(dqf); }

// One hit word of a list (timing / TSPECT trailing list):
//   bit31 = 0, ch[30:25], ToT[24:16], ToA[15:0]
//   streaming mode (dqf & 0xF0 == 0x20): ToA[24:0], no ToT
static void decodeHitWord(uint32_t w, bool streaming, Hit& h) {
    h.ch = (w >> HIT_CH_SHIFT) & HIT_CH_MASK;
    if (streaming) {
        h.toa_lsb = w & HIT_TOA_STREAM_MASK;
        h.has_tot = false;
    } else {
        h.toa_lsb = (w >> HIT_TOA_SHIFT) & HIT_TOA_MASK;
        h.tot_lsb = (w >> HIT_TOT_SHIFT) & HIT_TOT_MASK;
        h.has_tot = true;
    }
}

// DTQ_TIMING payload (list mode, acquisition mode "timing"):
//   payload[0] = Tref word (bit31 = 1), payload[1..] = one hit word per hit
static void decodeTiming(const RawEvent& ev, DecodedEvent& out) {
    if (ev.payload.empty()) return;
    bool streaming = (ev.dqf & 0xF0) == 0x20;
    for (size_t i = 0; i < ev.payload.size(); i++) {
        uint32_t w = ev.payload[i];
        if (w & TREF_FLAG) continue;  // Tref word (bit31 = 1), not a hit
        Hit h;
        h.link = ev.link;
        h.node = ev.node;
        decodeHitWord(w, streaming, h);
        if (h.ch < A5202_NCH) out.hits.push_back(h);
    }
}

// DTQ_TSPECT / DTQ_SPECT payload (acquisition mode "spectroscopy-timing"):
//   [rel_tstamp word if dqf & 0x80], chmask (2 words, high word first),
//   then one energy entry per fired channel, then (TSPECT only) a list of
//   timing words (Tref words with bit31 = 1, then hit words ToA + ToT).
static void decodeSpect(const RawEvent& ev, DecodedEvent& out) {
    size_t p = (ev.dqf & 0x80) ? 1 : 0;  // optional relative-timestamp word
    if (ev.payload.size() < p + 2) return;
    uint64_t chmask = ((uint64_t)ev.payload[p] << 32) | (uint64_t)ev.payload[p + 1];
    p += 2;
    bool both_g = (ev.dqf >> 4) & 0x01;

    struct ChData {
        bool has_en = false, has_t = false;
        uint32_t hg = 0, lg = 0, toa = 0, tot = 0;
    };
    ChData chd[A5202_NCH];

    int hl = 0;  // 16-bit half selector for the single-gain encoding
    for (int ch = 0; ch < A5202_NCH; ch++) {
        if (!((chmask >> ch) & 1)) continue;
        if (both_g) {
            if (p >= ev.payload.size()) return;
            uint32_t w = ev.payload[p++];
            chd[ch].has_en = true;
            chd[ch].hg = w & EN_MASK;
            chd[ch].lg = (w >> 16) & EN_MASK;
        } else {
            if (p >= ev.payload.size()) return;
            uint32_t en;
            if (hl == 0) { en = ev.payload[p] & 0xFFFF; hl = 1; }
            else         { en = (ev.payload[p] >> 16) & 0xFFFF; hl = 0; p++; }
            chd[ch].has_en = true;
            if (en & EN_LG_BIT) chd[ch].lg = en & EN_MASK;
            else                chd[ch].hg = en & EN_MASK;
        }
    }

    bool hasTimingList = (ev.dqf & DTQ_TIMING) != 0;  // TSPECT: trailing timing list
    if (hasTimingList) {
        for (; p < ev.payload.size(); p++) {
            uint32_t w = ev.payload[p];
            if (w & TREF_FLAG) continue;  // Tref word
            int ch = (w >> HIT_CH_SHIFT) & HIT_CH_MASK;
            if (ch >= A5202_NCH) continue;
            chd[ch].has_t = true;
            chd[ch].toa = w & HIT_TOA_MASK;
            chd[ch].tot = (w >> HIT_TOT_SHIFT) & HIT_TOT_MASK;
        }
    }

    // With zero suppression off, spectroscopy(-timing) events carry a chmask
    // with ALL 64 channels set and one small energy per channel; the actual
    // fired channels are those in the trailing timing list (has_t). Counting
    // every chmask bit would flood the hit map uniformly. For pure
    // spectroscopy (no timing list) fall back to the chmask bits.
    for (int ch = 0; ch < A5202_NCH; ch++) {
        if (hasTimingList ? !chd[ch].has_t : (!chd[ch].has_en && !chd[ch].has_t)) continue;
        Hit h;
        h.link = ev.link;
        h.node = ev.node;
        h.ch = ch;
        h.energy_hg = chd[ch].hg;
        h.energy_lg = chd[ch].lg;
        h.has_energy = chd[ch].has_en;
        h.toa_lsb = chd[ch].toa;
        h.tot_lsb = chd[ch].tot;
        h.has_tot = chd[ch].has_t;
        out.hits.push_back(h);
    }
}

bool decodeEvent(const RawEvent& ev, AcqMode mode, DecodedEvent& out) {
    out = DecodedEvent();
    out.link = ev.link;
    out.node = ev.node;
    out.dqf  = ev.dqf;
    out.trgid = ev.trgid;
    out.tstamp = ev.tstamp;

    bool timing = isTimingDqf(ev.dqf);
    bool spect  = isSpectDqf(ev.dqf);
    if (!timing && !spect) return false;  // service / start / counting / wave / test
    if (mode == AcqMode::Timing && !timing) return false;
    if (mode == AcqMode::SpectroTiming && timing) return false;

    if (timing) decodeTiming(ev, out);
    else        decodeSpect(ev, out);
    return true;
}
