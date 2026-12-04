#pragma once
#include <array>
#include <string>
#include <utility>
#include <vector>

// Simulated detector response used for Maximum-Likelihood position
// reconstruction. Two text formats are auto-detected:
//
// 1) 2D panel grid (legacy):
//      optional header "NX NY", then NX*NY*256 values R[node][pixel]
//      (row-major; pixel = py*16+px). Node (ix,iy) = panel position
//      ((ix+0.5)/NX, (iy+0.5)/NY) of the 16x16-pixel panel.
//
// 2) 3D "optics map" (e.g. Geant4 simulation output):
//      # comment
//      nx ny nz sx sy sz          (grid dims and TOTAL sizes in mm, e.g.
//                                  "48 48 48 24 24 4" = 48^3 cells over a
//                                  24x24x4 mm crystal)
//      then per cell (ix fastest, then iy, then iz):  ce pix_prob[0..64]
//      i.e. 66 values: cell energy/weight ce followed by 65 probabilities.
//      pix_prob[0..63] = physical SiPM pixel 0..63 of ONE 8x8 matrix
//      (mapped to channels through the inverse Hamamatsu panel map);
//      pix_prob[64] is ignored. The z axis is collapsed with ce weighting:
//      R[node_xy][pixel] = sum_z ce * pix_prob / sum_z ce.
//      The xy lattice covers one matrix face (sx x sy mm); it is placed at
//      the quadrant of --matrix N (link N), or replicated to all 4 quadrants
//      if --matrix is not given. Node (ix,iy) local position:
//      x = (ix+0.5)*sx/nx (right), y = (iy+0.5)*sy/ny (up from the bottom).
class ResponseMap {
public:
    // panel_mm = panel extent in mm (16 * pixel pitch). matrix < 0 = all
    // quadrants (optics format only; ignored for the 2D format).
    bool load(const std::string& path, const std::array<int32_t, 64>& pmap,
              int matrix, double pixel_mm, std::string& err);

    // Built-in Gaussian point-spread response over the full panel
    // (no file needed): nx x ny nodes over the 16*pixel_mm panel,
    // R[node][py*16+px] = exp(-d^2 / (2*sigma_mm^2)) to the pixel center.
    bool makeGaussian(int nx, int ny, double sigma_mm, double pixel_mm);

    int nx() const { return nx_; }
    int ny() const { return ny_; }
    double spanX() const { return nx_ * dx_; }  // lattice extent in mm
    double spanY() const { return ny_ * dy_; }

    // ML position (panel mm) of a cluster given as (panel pixel, weight)
    // pairs. Global search over the response nodes + local bilinear
    // refinement. bestLogL receives the maximal log-likelihood
    //   logL(x,y) = sum_i  w_i * log( R_i(x,y) + eps )
    std::pair<double, double> estimate(const std::vector<std::pair<int, double>>& pixW,
                                        double& bestLogL) const;

private:
    double at(int node, int pixel) const { return r_[(size_t)node * 256 + pixel]; }
    double logLAt(double x_mm, double y_mm,
                  const std::vector<std::pair<int, double>>& pixW) const;
    bool load2D(const std::vector<double>& tok, size_t off, long nx, long ny,
                double panel_mm, std::string& err);
    bool loadOptics(const std::vector<double>& tok, size_t off,
                    long nx, long ny, long nz, double sx, double sy,
                    const std::array<int32_t, 64>& pmap, int matrix,
                    std::string& err);
    // full-panel optics map: per cell "ce pix_prob[0..256]", pix_prob[q] is
    // already the panel pixel q = py*16+px (no panel map, no quadrant logic)
    bool loadOpticsFull(const std::vector<double>& tok, size_t off,
                        long nx, long ny, long nz, double sx, double sy,
                        std::string& err);

    int nx_ = 0, ny_ = 0;          // node lattice (panel frame)
    double ox_ = 0, oy_ = 0;       // lattice origin (mm, panel frame)
    double dx_ = 1, dy_ = 1;       // node step (mm)
    std::vector<float> r_;         // [node][panel pixel py*16+px]
};
