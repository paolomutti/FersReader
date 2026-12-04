#include "analyzer.h"
#include "event_decoder.h"
#include "fers_format.h"
#include "gnuplot_out.h"
#include "mle.h"
#include "panel_map.h"
#include "reconstruction.h"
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
    std::vector<RecoHit> recoHits;
    bool ok = reader.readFiles(opt.inputs, [&](const RawEvent& ev) {
        if (dumped < opt.dump) { dumpEvent(ev); dumped++; }
        DecodedEvent dec;
        if (!decodeEvent(ev, opt.mode, dec)) {
            if (isDataDqf(ev.dqf)) res.skippedByMode++;  // data event filtered by --mode
            return;  // service/start/counting/wave/test skipped
        }
        if (dec.hits.empty()) return;
        res.dataEvents++;
        bool timing = (ev.dqf & 0x0F) == DTQ_TIMING;
        for (const Hit& h : dec.hits) {
            res.links.add(h.link, h.ch, 1);
            res.linksEn.add(h.link, h.ch, h.energy_hg);
            res.hits++;
            if (opt.reco) {
                RecoHit rh;
                rh.link = h.link;
                // absolute time = trigger timestamp (8 ns LSB) + ToA (0.5 ns LSB)
                rh.t_ns = (double)dec.tstamp * CLK_PERIOD_5202_NS
                        + (double)h.toa_lsb * TOA_LSB_NS;
                // weight: ToT in timing mode, ADC amplitude otherwise
                rh.w = timing ? (h.has_tot ? (double)h.tot_lsb : 1.0)
                              : (h.has_energy ? (double)h.energy_hg : 1.0);
                int px, py;
                if (panelXY(HAMAMATSU_PANEL_MAP, h.link, h.ch, px, py)) {
                    rh.px = px;
                    rh.py = py;
                    recoHits.push_back(rh);
                }
            }
        }
    }, &res.stats);
    if (!ok) return false;

    std::vector<std::string> plts;

    // position reconstruction: time sort -> clusters -> COG (+MLE if requested)
    if (opt.reco && !recoHits.empty()) {
        RecoOpts ro;
        ro.windowNs  = opt.clusterWindowNs;
        ro.minSize   = opt.minClusterSize;
        ro.maxSize   = opt.maxClusterSize;
        ro.pixelMm   = opt.pixelMm;
        ResponseMap resp;
        const ResponseMap* mle = nullptr;
        if (opt.method == "mle") {
            if (opt.responseFile.empty()) {
                fprintf(stderr, "error: --method mle requires --response FILE\n");
                return false;
            }
            std::string rerr;
            bool ok;
            if (opt.responseFile == "gaussian" ||
                opt.responseFile.rfind("gaussian:", 0) == 0) {
                double sigma = opt.pixelMm / 2;
                if (opt.responseFile.size() > 9)
                    sigma = atof(opt.responseFile.c_str() + 9);
                ok = resp.makeGaussian(96, 96, sigma, opt.pixelMm);
            } else {
                ok = resp.load(opt.responseFile, HAMAMATSU_PANEL_MAP, -1,
                               opt.pixelMm, rerr);
            }
            if (!ok) {
                fprintf(stderr, "error: cannot load response map: %s\n",
                        rerr.empty() ? "unknown format" : rerr.c_str());
                return false;
            }
            mle = &resp;
            printf("response map: %dx%d nodes over %.1f x %.1f mm (%s)\n",
                   resp.nx(), resp.ny(), resp.spanX(), resp.spanY(),
                   opt.responseFile.c_str());
        }
        res.clusters = reconstruct(recoHits, ro, &res.recoStats, mle);
        res.windowNsUsed = ro.windowNs;
        res.minSizeUsed = ro.minSize;
        res.maxSizeUsed = ro.maxSize;
        writeClustersDat(opt.outdir + "/clusters.dat", res.clusters);
        HitMap recoMap = buildRecoMap(res.clusters, opt.pixelMm);
        gp::writeMap(opt.outdir, opt.plotdir, "hitmap_panel_reco", recoMap,
                     "Panel reco map (cluster COG, 16x16)", "hitmap_panel_reco.png",
                     "panel x (pixel)", "panel y (pixel)",
                     "# panel_y panel_x clusters", true);
        plts.push_back(opt.plotdir + "/hitmap_panel_reco.plt");
        HitMap virtMap = buildVirtualMap(res.clusters, opt.pixelMm, opt.virtualMm);
        gp::writeMap(opt.outdir, opt.plotdir, "hitmap_panel_virt", virtMap,
                     "Panel virtual map (cluster COG, virtual pixels)", "hitmap_panel_virt.png",
                     "panel x (virtual pixel)", "panel y (virtual pixel)",
                     "# panel_y panel_x clusters", true);
        plts.push_back(opt.plotdir + "/hitmap_panel_virt.plt");
    }

    // 2x2 panel hit map: 4 A5202 boards (links 0..3) -> 16x16 pixels
    std::string err;
    res.panel = buildPanelMap(res.links, HAMAMATSU_PANEL_MAP, err);
    res.panelEn = buildPanelMap(res.linksEn, HAMAMATSU_PANEL_MAP, err);
    if (!res.panel.nlinks()) {
        fprintf(stderr, "warning: panel hit map not built: %s\n", err.c_str());
    }

    // gnuplot data + scripts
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
    if (res.recoStats.accepted > 0 || res.recoStats.timeClusters > 0) {
        printf("reconstruction (window %.0f ns, size %d..%d):\n", res.windowNsUsed,
               res.minSizeUsed, res.maxSizeUsed);
        printf("  time clusters   : %zu\n", res.recoStats.timeClusters);
        printf("  spatial splits  : %zu\n", res.recoStats.spatialSplits);
        printf("  split (too big) : %zu\n", res.recoStats.splitBig);
        printf("  discarded_small : %zu\n", res.recoStats.discardedSmall);
        printf("  accepted clusters: %zu (data/clusters.dat)\n", res.recoStats.accepted);
    }
}
