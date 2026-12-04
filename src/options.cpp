#include "options.h"
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <algorithm>

void printUsage(const char* prog) {
    printf(
        "FersReader - reader for raw .frd files of a CAEN DT5215 reading out\n"
        "FERS A5202 boards (raw mode). Accumulates every hit on a 16x16 panel\n"
        "hit map, renders it with gnuplot and prints the event statistics.\n"
        "\n"
        "Usage: %s --input FILE [--input FILE ...] [options]\n"
        "       %s --input-dir DIR [--ext .frd] [options]\n"
        "\n"
        "Options:\n"
        "  --input FILE        raw .frd file (repeatable)\n"
        "  --input-dir DIR     read every *<ext> file in DIR\n"
        "  --ext EXT           extension filter for --input-dir (default .frd)\n"
        "  --mode MODE         auto | timing | spectroscopy-timing (default auto)\n"
        "  --nlinks N          hit map rows / optical links (default 8)\n"
        "  --nch N             channels per board (default 64)\n"
        "  --out DIR           output directory for .dat files (default data)\n"
        "  --plot-dir DIR      directory for .plt/.png plots (default data/plot)\n"
        "  --no-gnuplot        write the .plt scripts but do not run gnuplot\n"
        "  --dump N            hex-dump the first N raw events (debug the payload layout)\n"
        "  --no-reco           skip position reconstruction\n"
        "  --cluster-window NS max time gap inside one cluster, ns (default 100)\n"
        "  --min-cluster-size N  discard clusters with fewer hits (default 1)\n"
        "  --max-cluster-size N  split clusters with more hits into several (default 64)\n"
        "  --pixel-mm MM       SiPM pixel pitch in mm (default 3.0)\n"
        "  --virtual-mm MM     virtual pixel size of the reco map, mm (default 0.3)\n"
        "  --method M          position estimator: cog (default) | mle\n"
        "  --response FILE     simulated detector response for --method mle\n"
        "                      (response map file, or gaussian[:SIGMA_MM])\n"
        "  --help              this help\n",
        prog, prog);
}

bool parseOptions(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: %s requires an argument\n", name);
                return nullptr;
            }
            return argv[++i];
        };
        if (a == "--help" || a == "-h") { printUsage(argv[0]); exit(0); }
        else if (a == "--input" || a == "-i") {
            const char* v = next("--input");
            if (!v) return false;
            o.inputs.push_back(v);
        } else if (a == "--input-dir") {
            const char* v = next("--input-dir");
            if (!v) return false;
            o.inputDir = v;
        } else if (a == "--ext") {
            const char* v = next("--ext");
            if (!v) return false;
            o.ext = v;
        } else if (a == "--mode") {
            const char* v = next("--mode");
            if (!v) return false;
            if (!parseAcqMode(v, o.mode)) {
                fprintf(stderr, "error: unknown mode '%s'\n", v);
                return false;
            }
        } else if (a == "--nlinks") {
            const char* v = next("--nlinks");
            if (!v) return false;
            o.nlinks = atoi(v);
        } else if (a == "--nch") {
            const char* v = next("--nch");
            if (!v) return false;
            o.nch = atoi(v);
        } else if (a == "--out") {
            const char* v = next("--out");
            if (!v) return false;
            o.outdir = v;
        } else if (a == "--plot-dir") {
            const char* v = next("--plot-dir");
            if (!v) return false;
            o.plotdir = v;
        } else if (a == "--no-gnuplot") {
            o.noGnuplot = true;
        } else if (a == "--dump") {
            const char* v = next("--dump");
            if (!v) return false;
            o.dump = atoi(v);
        } else if (a == "--no-reco") {
            o.reco = false;
        } else if (a == "--cluster-window") {
            const char* v = next("--cluster-window");
            if (!v) return false;
            o.clusterWindowNs = atof(v);
        } else if (a == "--min-cluster-size") {
            const char* v = next("--min-cluster-size");
            if (!v) return false;
            o.minClusterSize = atoi(v);
        } else if (a == "--max-cluster-size") {
            const char* v = next("--max-cluster-size");
            if (!v) return false;
            o.maxClusterSize = atoi(v);
        } else if (a == "--pixel-mm") {
            const char* v = next("--pixel-mm");
            if (!v) return false;
            o.pixelMm = atof(v);
        } else if (a == "--virtual-mm") {
            const char* v = next("--virtual-mm");
            if (!v) return false;
            o.virtualMm = atof(v);
        } else if (a == "--method") {
            const char* v = next("--method");
            if (!v) return false;
            if (std::string(v) != "cog" && std::string(v) != "mle") {
                fprintf(stderr, "error: unknown method '%s' (use cog or mle)\n", v);
                return false;
            }
            o.method = v;
        } else if (a == "--response") {
            const char* v = next("--response");
            if (!v) return false;
            o.responseFile = v;
        } else {
            fprintf(stderr, "error: unknown option '%s'\n", a.c_str());
            printUsage(argv[0]);
            return false;
        }
    }

    // --input-dir: collect every file with the requested extension
    if (!o.inputDir.empty()) {
        DIR* d = opendir(o.inputDir.c_str());
        if (!d) {
            fprintf(stderr, "error: cannot open directory '%s'\n", o.inputDir.c_str());
            return false;
        }
        struct dirent* e;
        while ((e = readdir(d))) {
            std::string fn = e->d_name;
            if (fn.size() > o.ext.size() &&
                fn.compare(fn.size() - o.ext.size(), o.ext.size(), o.ext) == 0)
                o.inputs.push_back(o.inputDir + "/" + fn);
        }
        closedir(d);
        std::sort(o.inputs.begin(), o.inputs.end());
    }

    if (o.inputs.empty()) {
        fprintf(stderr, "error: no input files (use --input FILE or --input-dir DIR)\n");
        printUsage(argv[0]);
        return false;
    }
    if (o.nlinks <= 0 || o.nch <= 0) {
        fprintf(stderr, "error: --nlinks and --nch must be positive\n");
        return false;
    }
    return true;
}
