#pragma once
#include <string>
#include <vector>
#include "hitmap.h"

// Writes gnuplot-readable data files (.dat) and gnuplot scripts (.plt),
// and optionally runs gnuplot to render the PNG plots.
namespace gp {

// Hit map: <outdir>/<name>.dat (matrix) + <outdir>/<name>_xyz.dat +
// <plotdir>/<name>.plt (pngcairo). yZeroAtBottom=true plots row 0 at the
// bottom of the image (standard image axes, like the Janus raw image).
bool writeMap(const std::string& outdir, const std::string& plotdir,
              const std::string& name, const HitMap& map,
              const std::string& title, const std::string& pngName,
              const std::string& xlabel = "channel",
              const std::string& ylabel = "link (optical link / board)",
              const std::string& xyzHeader = "# link channel hits",
              bool yZeroAtBottom = false);

// Run gnuplot on the given .plt scripts (if gnuplot is installed).
// Returns the number of scripts executed successfully.
int runGnuplotFiles(const std::vector<std::string>& pltPaths);

bool gnuplotAvailable();

} // namespace gp
