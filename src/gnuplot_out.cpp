#include "gnuplot_out.h"
#include "palette.h"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace gp {

static bool writeFile(const std::string& path, const std::string& content) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    fputs(content.c_str(), f);
    fclose(f);
    return true;
}

bool writeMap(const std::string& outdir, const std::string& plotdir,
              const std::string& name, const HitMap& map,
              const std::string& title, const std::string& pngName,
              const std::string& xlabel, const std::string& ylabel,
              const std::string& xyzHeader, bool yZeroAtBottom) {
    std::string dat = outdir + "/" + name + ".dat";
    if (!map.writeMatrixDat(dat, "# hit map matrix: rows = y, columns = x")) return false;
    map.writeXyzDat(outdir + "/" + name + "_xyz.dat", xyzHeader);

    std::string plt = plotdir + "/" + name + ".plt";
    std::string png = plotdir + "/" + pngName;

    // terminal size proportional to the map aspect ratio, so that every
    // matrix cell (pixel) is rendered square in the PNG
    int cw = 42;                                   // target px per cell
    if (map.nch() * cw + 180 > 2200) cw = (2200 - 180) / map.nch();
    if (cw < 8) cw = 8;
    int W = 180 + map.nch() * cw;
    int H = 170 + map.nlinks() * cw;
    char rbuf[64];

    std::string s;
    s += "set terminal pngcairo size " + std::to_string(W) + "," + std::to_string(H) +
         " enhanced font 'sans,12'\n";
    s += "set output '" + png + "'\n";
    s += "set title '" + title + "'\n";
    s += "set xlabel '" + xlabel + "'\n";
    s += "set ylabel '" + ylabel + "'\n";
    s += "set cblabel 'hits'\n";
    s += "set palette defined (" + janusPaletteGnuplot() + ")\n";  // Janus inferno-like colormap
    // gnuplot "matrix" assigns cell (col j, row i) the 0-based center (j, i),
    // so the full N-cell axis spans [-0.5 : N-0.5] (NOT [0.5:N+0.5])
    snprintf(rbuf, sizeof rbuf, "[-0.5:%.1f]", map.nch() - 0.5);
    s += "set xrange " + std::string(rbuf) + "\n";
    if (yZeroAtBottom) {
        // row 0 of the .dat is plotted at the bottom: normal y axis (0 at the
        // bottom), 0-based tick labels on both axes (like the Janus image)
        snprintf(rbuf, sizeof rbuf, "[-0.5:%.1f]", map.nlinks() - 0.5);
        s += "set yrange " + std::string(rbuf) + "\n";
    } else {
        snprintf(rbuf, sizeof rbuf, "[%.1f:-0.5]", map.nlinks() - 0.5);  // row 0 at the top
        s += "set yrange " + std::string(rbuf) + "\n";
    }
    int step = 1;
    while (map.nch() / step > 32 || map.nlinks() / step > 32) step *= 2;
    std::string xt, yt;
    for (int i = 0; i < map.nch(); i += step) {
        char b[32];
        snprintf(b, sizeof b, "'%d' %d%s", i, i, i + step >= map.nch() ? "" : ", ");
        xt += b;
    }
    for (int i = 0; i < map.nlinks(); i += step) {
        char b[32];
        snprintf(b, sizeof b, "'%d' %d%s", i, i, i + step >= map.nlinks() ? "" : ", ");
        yt += b;
    }
    s += "set xtics (" + xt + ")\n";
    s += "set ytics (" + yt + ")\n";
    s += "plot '" + dat + "' matrix with image notitle\n";
    return writeFile(plt, s);
}

bool gnuplotAvailable() {
    return system("command -v gnuplot >/dev/null 2>&1") == 0;
}

int runGnuplotFiles(const std::vector<std::string>& pltPaths) {
    if (!gnuplotAvailable()) return 0;
    int n = 0;
    for (auto& p : pltPaths) {
        std::string cmd = "gnuplot '" + p + "'";
        if (system(cmd.c_str()) == 0) n++;
        else fprintf(stderr, "warning: gnuplot failed on %s\n", p.c_str());
    }
    return n;
}

} // namespace gp
