#pragma once
#include <string>
#include <vector>
#include "hitmap.h"
#include "options.h"
#include "raw_reader.h"
#include "reconstruction.h"

// Orchestration: read the raw files, decode the events, accumulate the hits
// into the per-board and panel hit maps, print the statistics to stdout and
// write the gnuplot data/plot files.
struct AnalysisResult {
    RawReaderStats stats;
    HitMap links;   // rows = optical link (A5202), cols = channel 0..63
    HitMap linksEn; // same, weighted by HG ADC energy (charge map)
    HitMap panel;   // 16x16 panel hit map (2x2 matrices of 8x8 SiPM)
    HitMap panelEn; // 16x16 panel charge map
    uint64_t dataEvents = 0;   // events that carried at least one hit
    uint64_t hits       = 0;   // total decoded hits
    uint64_t skippedByMode = 0;  // data events filtered out by --mode
    std::vector<Cluster> clusters;  // position reconstruction (if enabled)
    RecoStats recoStats;
    double windowNsUsed = 0;
    int minSizeUsed = 0, maxSizeUsed = 0;
};

// Run the full analysis described by opt. Returns false on fatal error.
bool runAnalysis(const Options& opt, AnalysisResult& res);

// Print the terminal statistics: total events and events per A5202 (link).
void printStats(const AnalysisResult& res, AcqMode mode);
