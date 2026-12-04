// Full-panel optics map generator for the MLE reconstruction in rawread.
// Ports the optics transport and the FERS A5202 model from
// paolomutti/SiPMSimulation and extends the geometry to the 2x2 SiPM array:
// 4 Hamamatsu 8x8 matrices (3.2 mm pitch, 3.0 mm active) with a gap between
// matrices, covered by ONE single GS20 scintillator piece spanning exactly
// the full SiPM surface. The matrix arrangement and the within-matrix pixel
// map are the ones used by ReadFersRaw (link i = matrix i, 0=TL 1=TR 2=BL
// 3=BR, HAMAMATSU_PANEL_MAP, panel y = 0 at bottom).
//
// Output format (auto-detected by rawread --method mle --response):
//   # optics map (full 2x2 panel): nx ny nz sx sy sz, then per cell
//   (ix fastest, then iy, then iz): ce pix_prob[0..256]
//   pix_prob[q], q = 0..255 = panel pixel q = py*16+px (panel coords, y from
//   bottom, matrix quadrants as in ReadFersRaw); pix_prob[256] = lost (gap,
//   dead area, TIR). sx sy = full SiPM plane size in mm (default 51.4),
//   sz = crystal thickness.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "panel_map.h"
#include "sim_fers.h"
#include "sim_optics.h"
#include "sim_rng.h"

namespace {

struct Args {
  std::string out = "data/optics_map_full.dat";
  int nx = 96, ny = 96, nz = 8;
  long photons = 1000;
  uint64_t seed = 42;
  double gap = 0.2;
  double pitch = 3.2;
  double active = 3.0;
  double crystal_z = 4.0;
  double ph_per_capture = 5900.0;  // GS20: 4000 ph/MeV * 0.31 quench * 4.783 MeV
  double pde = 0.45;
};

void usage() {
  fprintf(stderr,
          "usage: make_optics_map [--out FILE] [--nx N] [--ny N] [--nz N]\n"
          "                       [--photons N] [--seed S] [--gap MM] [--pitch MM]\n"
          "                       [--active MM] [--crystal MM] [--crystal-z MM]\n"
          "                       [--ph-per-capture N] [--pde P]\n"
          "defaults: --out data/optics_map_full.dat --nx 96 --ny 96 --nz 8\n"
          "          --photons 1000 --seed 42 --gap 0.2 --pitch 3.2 --active 3.0\n"
          "          --crystal-z 4 --ph-per-capture 5900 --pde 0.45\n"
          "the scintillator is a single piece covering the whole SiPM plane\n"
          "(51.4 x 51.4 mm for the defaults); --crystal-z sets its thickness\n");
}

}  // namespace

int main(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; i++) {
    auto need = [&](const char* name) -> const char* {
      if (i + 1 >= argc) { fprintf(stderr, "missing value for %s\n", name); exit(2); }
      return argv[++i];
    };
    if (!strcmp(argv[i], "--out")) a.out = need("--out");
    else if (!strcmp(argv[i], "--nx")) a.nx = atoi(need("--nx"));
    else if (!strcmp(argv[i], "--ny")) a.ny = atoi(need("--ny"));
    else if (!strcmp(argv[i], "--nz")) a.nz = atoi(need("--nz"));
    else if (!strcmp(argv[i], "--photons")) a.photons = atol(need("--photons"));
    else if (!strcmp(argv[i], "--seed")) a.seed = strtoull(need("--seed"), nullptr, 10);
    else if (!strcmp(argv[i], "--gap")) a.gap = atof(need("--gap"));
    else if (!strcmp(argv[i], "--pitch")) a.pitch = atof(need("--pitch"));
    else if (!strcmp(argv[i], "--active")) a.active = atof(need("--active"));
    else if (!strcmp(argv[i], "--crystal-z")) a.crystal_z = atof(need("--crystal-z"));
    else if (!strcmp(argv[i], "--ph-per-capture")) a.ph_per_capture = atof(need("--ph-per-capture"));
    else if (!strcmp(argv[i], "--pde")) a.pde = atof(need("--pde"));
    else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { usage(); return 0; }
    else { fprintf(stderr, "unknown option %s\n", argv[i]); usage(); return 2; }
  }
  if (a.nx < 1 || a.ny < 1 || a.nz < 1 || a.photons < 1) { usage(); return 2; }

  const auto& pmap = HAMAMATSU_PANEL_MAP;
  int inv[64];
  for (int ch = 0; ch < 64; ch++) inv[pmap[ch]] = ch;

  // 2x2 matrix array geometry (sim frame: SiPM plane centered at 0)
  const double M = 8 * a.pitch;              // matrix size 25.6 mm
  const double H = M + a.gap / 2.0;          // plane half size 25.7 mm
  const double S = 2 * H;                    // plane size 51.4 mm
  double mx0[4], my0[4], mcx[4], mcy[4];
  for (int m = 0; m < 4; m++) {
    mx0[m] = (m % 2 == 0) ? -H : a.gap / 2.0;
    my0[m] = (m < 2) ? a.gap / 2.0 : -H;
    mcx[m] = mx0[m] + M / 2.0;
    mcy[m] = my0[m] + M / 2.0;
  }

  SimOpticsParams op;
  Rng rng(a.seed);

  // single scintillator piece covering exactly the SiPM plane surface
  const CrystalBox box{0.0, 0.0, H, H, a.crystal_z};

  FILE* f = fopen(a.out.c_str(), "w");
  if (!f) { fprintf(stderr, "cannot write %s\n", a.out.c_str()); return 1; }
  fprintf(f, "# optics map (full 2x2 panel, single scintillator): nx ny nz sx sy sz, then per cell: ce pix_prob[0..256]\n");
  fprintf(f, "# pix_prob[q] q=0..255: panel pixel q=py*16+px (y from bottom, matrix 0=TL 1=TR 2=BL 3=BR,\n");
  fprintf(f, "# HAMAMATSU_PANEL_MAP inside each 8x8 matrix); pix_prob[256]=lost. gap=%.3f mm, pitch=%.3f mm\n",
          a.gap, a.pitch);
  fprintf(f, "%d %d %d %.6f %.6f %.6f\n", a.nx, a.ny, a.nz, S, S, a.crystal_z);

  double ce_sum = 0;
  long ce_cells = 0;
  double center_ce = 0, center_maxprob = 0;
  long done = 0;
  const long total = (long)a.nx * a.ny * a.nz;

  for (int iz = 0; iz < a.nz; iz++) {
    double cz = (iz + 0.5) * a.crystal_z / a.nz;
    for (int iy = 0; iy < a.ny; iy++) {
      double cy = (iy + 0.5) * S / a.ny - H;
      for (int ix = 0; ix < a.nx; ix++) {
        double cx = (ix + 0.5) * S / a.nx - H;
        std::array<long, 257> cnt{};
        long escaped = 0;
        for (long ph = 0; ph < a.photons; ph++) {
          double ex, ey;
          if (!transport_one_photon(op, 1.55, box, rng, cx, cy, cz, ex, ey)) continue;
          escaped++;
          int q = 256;
          for (int m = 0; m < 4; m++) {
            if (ex < mx0[m] || ex >= mx0[m] + M || ey < my0[m] || ey >= my0[m] + M) continue;
            double u = ex - mx0[m], v = ey - my0[m];
            int i = (int)(u / a.pitch), j = (int)(v / a.pitch);
            double lu = u - i * a.pitch, lv = v - j * a.pitch;
            if (i < 0 || i >= 8 || j < 0 || j >= 8 || lu >= a.active || lv >= a.active) break;
            int pix = j * 8 + i;
            int ch = inv[pix];
            int qx, qy;
            if (panelXY(pmap, m, ch, qx, qy)) q = qy * PANEL_DIM + qx;
            break;
          }
          cnt[q]++;
        }
        double ce = (double)escaped / a.photons;
        double norm = escaped > 0 ? (double)escaped : 1.0;
        fprintf(f, "%.6f", ce);
        for (int k = 0; k <= 256; k++) fprintf(f, " %.8f", cnt[k] / norm);
        fprintf(f, "\n");
        ce_sum += ce;
        ce_cells++;
        if (std::fabs(cx - mcx[2]) < S / a.nx && std::fabs(cy - mcy[2]) < S / a.ny &&
            std::fabs(cz - a.crystal_z / 2) < a.crystal_z / a.nz) {
          center_ce = ce;
          for (int k = 0; k < 256; k++) center_maxprob = std::max(center_maxprob, cnt[k] / norm);
        }
        if (++done % 4096 == 0)
          fprintf(stderr, "\r  cells %ld/%ld (%.0f%%)", done, total, 100.0 * done / total);
      }
    }
  }
  if (done == total) fprintf(stderr, "\r  cells %ld/%ld (100%%)\n", done, total);
  fclose(f);

  double mean_ce = ce_cells > 0 ? ce_sum / ce_cells : 0;
  printf("wrote %s: %dx%dx%d cells over %.3f x %.3f x %.1f mm, %ld photons/cell\n",
         a.out.c_str(), a.nx, a.ny, a.nz, S, S, a.crystal_z, a.photons);
  printf("mean collection efficiency over crystal cells: %.4f\n", mean_ce);

  // FERS A5202 expectation for one capture in the central cell of matrix 2
  FersParams fp;
  fp.sipm_gain = 2.5e6;
  FersModel fers(fp);
  long phe_peak = std::lround(a.ph_per_capture * center_ce * center_maxprob * a.pde);
  long adc = fers.phe_to_adc(rng, phe_peak);
  long tot = fers.tot_counts(fers.apply_zs(adc));
  printf("FERS A5202 (HG, Cf=%.0f fF): peak pixel of a central capture ~ %ld phe -> ADC=%ld counts, ToT=%ld LSB\n",
         fp.cf_fF, phe_peak, adc, tot);
  printf("hint: run rawread with --pixel-mm %.4f so the 16x16 panel frame spans %.2f mm like the map\n",
         S / PANEL_DIM, S);
  return 0;
}
