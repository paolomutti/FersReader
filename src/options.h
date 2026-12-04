#pragma once
#include <string>
#include <vector>
#include "event_decoder.h"

struct Options {
    std::vector<std::string> inputs;        // raw .frd files
    std::string inputDir;                   // or: directory scanned for files
    std::string ext = ".frd";               // extension filter for inputDir
    AcqMode mode = AcqMode::Auto;           // acquisition mode filter
    int    nlinks = 8;                      // hit map rows (optical links)
    int    nch = 64;                        // hit map cols (A5202 channels)
    std::string outdir  = "data";           // .dat outputs
    std::string plotdir = "data/plot";      // .plt scripts and .png plots
    bool   noGnuplot = false;               // do not run gnuplot, only write scripts
    int    dump = 0;                        // hex-dump the first N raw events
    bool   reco = true;                     // position reconstruction (clusters + COG)
    double clusterWindowNs = 100.0;         // max time gap inside one cluster
    int    minClusterSize = 1;              // discard clusters smaller than this
    int    maxClusterSize = 64;             // split clusters bigger than this
    double pixelMm = 3.0;                   // SiPM pixel pitch, mm
    double virtualMm = 0.3;                 // virtual pixel size of the reco map, mm
    std::string method = "cog";             // position estimator: cog | mle
    std::string responseFile;               // simulated response map for --method mle
};

// Parse argv. Returns false on error (message printed).
bool parseOptions(int argc, char** argv, Options& o);

void printUsage(const char* prog);
