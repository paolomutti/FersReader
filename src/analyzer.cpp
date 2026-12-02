#include "analyzer.h"
#include "event_decoder.h"
#include "fers_format.h"
#include "gnuplot_out.h"
#include "panel_map.h"
#include <cinttypes>
#include <cstdio>
#include <sys/stat.h>

static void makeDir(const std::string& path) {
    mkdir(path.c_str(), 0755);  // ignore EEXIST
}

static const char* dqfName(uint8_t d) {
    if (d == DTQ_SERVICE) return "service";
    if (d == DTQ_TEST)    return "test";
    switch (d & 0x0F) {
        case DTQ_SPECT:   return "spectroscopy (ADC only)";
        case DTQ_TIMING:  return "timing (ToA+ToT)";
        case DTQ_TSPECT: return "spectroscopy-timing (ADC+ToA+ToT)";
        case DTQ_COUNT:   return "counting";
        case DTQ_WAVE:    return "waveform";
        case DTQ_START:   return "start";
        default:          return "unknown";
    }
}

static void dumpEvent(const RawEvent& ev) {
    printf("event link=%d node=%d dqf=0x%02X (%s) size=%u trgid=%" PRIu64 " tstamp=%" PRIu64 "\n",
           ev.link, ev.node, ev.dqf, dqfName(ev.dqf), ev.evsize,
           ev.trgid, ev.tstamp);
    for (size_t i = 0; i < ev.payload.size(); i++)
        printf("  [%3zu] 0x%08X\n", i, ev.payload[i]);
}

bool runAnalysis(const Options& opt, AnalysisResult& res) {
    makeDir(opt.outdir);
    makeDir(opt.plotdir);

    res.links = HitMap(opt.nlinks, opt.nch);
    res.linksEn = HitMap(opt.nlinks, opt.nch);

    RawFileReader reader;
    int dumped = 0;
    bool ok = reader.readFiles(opt.inputs, [&](const RawEvent& ev) {
        if (dumped < opt.dump) { dumpEvent(ev); dumped++; }
        DecodedEvent dec;
        if (!decodeEvent(ev, opt.mode, dec)) {
            if (isDataDqf(ev.dqf)) res.skippedByMode++;  // data event filtered by --mode
            return;  // service/start/counting/wave/test skipped
        }
        if (dec.hits.empty()) return;
        res.dataEvents++;
        for (const Hit& h : dec.hits) {
            res.links.add(h.link, h.ch, 1);
            res.linksEn.add(h.link, h.ch, h.energy_hg);
            res.hits++;
        }
    }, &res.stats);
    if (!ok) return false;

    // 2x2 panel hit map: 4 A5202 boards (links 0..3) -> 16x16 pixels
    std::string err;
    res.panel = buildPanelMap(res.links, HAMAMATSU_PANEL_MAP, err);
    res.panelEn = buildPanelMap(res.linksEn, HAMAMATSU_PANEL_MAP, err);
    if (!res.panel.nlinks()) {
        fprintf(stderr, "warning: panel hit map not built: %s\n", err.c_str());
    }

    // gnuplot data + scripts
    std::vector<std::string> plts;
    if (gp::writeMap(opt.outdir, opt.plotdir, "hitmap", res.links,
                     "Hit map per A5202 (link x channel)", "hitmap.png")) {
        plts.push_back(opt.plotdir + "/hitmap.plt");
    }
    if (gp::writeMap(opt.outdir, opt.plotdir, "hitmap_energy", res.linksEn,
                     "Charge map per A5202 (link x channel, HG ADC counts)", "hitmap_energy.png",
                     "channel", "link (optical link / board)", "# link channel energy")) {
        plts.push_back(opt.plotdir + "/hitmap_energy.plt");
    }
    if (res.panel.nlinks() == PANEL_DIM) {
        if (gp::writeMap(opt.outdir, opt.plotdir, "hitmap_panel", res.panel,
                         "Panel hit map (16x16 SiPM pixels)", "hitmap_panel.png",
                         "panel x (pixel)", "panel y (pixel)",
                         "# panel_y panel_x hits", true)) {
            plts.push_back(opt.plotdir + "/hitmap_panel.plt");
        }
        if (gp::writeMap(opt.outdir, opt.plotdir, "hitmap_panel_energy", res.panelEn,
                         "Panel charge map (16x16, HG ADC counts)", "hitmap_panel_energy.png",
                         "panel x (pixel)", "panel y (pixel)",
                         "# panel_y panel_x energy", true)) {
            plts.push_back(opt.plotdir + "/hitmap_panel_energy.plt");
        }
    }

    // render with gnuplot (if installed and not disabled)
    int rendered = opt.noGnuplot ? 0 : gp::runGnuplotFiles(plts);
    if (rendered == 0 && !plts.empty() && !gp::gnuplotAvailable()) {
        printf("note: gnuplot not installed; plot scripts written to %s/*.plt "
               "(run 'gnuplot %s' to render the PNGs)\n",
               opt.plotdir.c_str(), plts[0].c_str());
    } else if (rendered > 0) {
        printf("rendered %d plot(s) with gnuplot in %s\n", rendered, opt.plotdir.c_str());
    }

    printStats(res, opt.mode);
    return true;
}

void printStats(const AnalysisResult& res, AcqMode mode) {
    printf("\n==== FersReader statistics ====\n");
    printf("files read        : %llu\n", (unsigned long long)res.stats.files);
    printf("blocks            : %llu\n", (unsigned long long)res.stats.blocks);
    printf("total events      : %llu\n", (unsigned long long)res.stats.events);
    printf("data events (hits): %llu\n", (unsigned long long)res.dataEvents);
    printf("total hits        : %llu\n", (unsigned long long)res.hits);
    printf("crc errors        : %llu\n", (unsigned long long)res.stats.crc_errors);
    printf("events per A5202 (optical link):\n");
    for (int l = 0; l < res.links.nlinks(); l++) {
        uint64_t n = res.stats.per_link.count(l) ? res.stats.per_link.at(l) : 0;
        printf("  link %d (A5202 #%d): %llu events, %llu hits\n", l, l,
               (unsigned long long)n, (unsigned long long)res.links.rowTotal(l));
    }
    printf("events per data qualifier (acquisition mode in the file):\n");
    for (auto& kv : res.stats.per_dqf)
        printf("  dqf 0x%02X (%s): %llu events\n", kv.first, dqfName((uint8_t)kv.first),
               (unsigned long long)kv.second);
    if (res.skippedByMode > 0)
        printf("note: %llu data events were skipped by --mode %s "
               "(see the dqf list above; use --mode auto to decode every data event)\n",
               (unsigned long long)res.skippedByMode, acqModeName(mode));
    if (res.stats.events > 0 && res.dataEvents == 0)
        printf("warning: no data event decoded; check the dqf list above and the payload "
               "layout with --dump 5\n");
}
