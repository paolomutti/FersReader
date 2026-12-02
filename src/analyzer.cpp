#include "analyzer.h"
#include "event_decoder.h"
#include "gnuplot_out.h"
#include "panel_map.h"
#include <cstdio>
#include <sys/stat.h>

static void makeDir(const std::string& path) {
    mkdir(path.c_str(), 0755);  // ignore EEXIST
}

bool runAnalysis(const Options& opt, AnalysisResult& res) {
    makeDir(opt.outdir);
    makeDir(opt.plotdir);

    res.links = HitMap(opt.nlinks, opt.nch);

    RawFileReader reader;
    bool ok = reader.readFiles(opt.inputs, [&](const RawEvent& ev) {
        DecodedEvent dec;
        if (!decodeEvent(ev, opt.mode, dec)) return;  // service/start/... skipped
        if (dec.hits.empty()) return;
        res.dataEvents++;
        for (const Hit& h : dec.hits) {
            res.links.add(h.link, h.ch, 1);
            res.hits++;
        }
    }, &res.stats);
    if (!ok) return false;

    // 2x2 panel hit map: 4 A5202 boards (links 0..3) -> 16x16 pixels
    std::string err;
    res.panel = buildPanelMap(res.links, HAMAMATSU_PANEL_MAP, err);
    if (!res.panel.nlinks()) {
        fprintf(stderr, "warning: panel hit map not built: %s\n", err.c_str());
    }

    // gnuplot data + scripts
    std::vector<std::string> plts;
    if (gp::writeMap(opt.outdir, opt.plotdir, "hitmap", res.links,
                     "Hit map per A5202 (link x channel)", "hitmap.png")) {
        plts.push_back(opt.plotdir + "/hitmap.plt");
    }
    if (res.panel.nlinks() == PANEL_DIM) {
        if (gp::writeMap(opt.outdir, opt.plotdir, "hitmap_panel", res.panel,
                         "Panel hit map (16x16 SiPM pixels)", "hitmap_panel.png",
                         "panel x (pixel)", "panel y (pixel)",
                         "# panel_y panel_x hits", true)) {
            plts.push_back(opt.plotdir + "/hitmap_panel.plt");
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

    printStats(res);
    return true;
}

void printStats(const AnalysisResult& res) {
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
        printf("  link %d (A5202 #%d): %llu events\n", l, l, (unsigned long long)n);
    }
}
