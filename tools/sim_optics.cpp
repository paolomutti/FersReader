#include "sim_optics.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

double clampd(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }

Vec3 specular_reflect(const Vec3& d, const Vec3& n) {
  double k = 2.0 * (d.x * n.x + d.y * n.y + d.z * n.z);
  return {d.x - k * n.x, d.y - k * n.y, d.z - k * n.z};
}

}  // namespace

double fresnel_transmittance(double n1, double n2, double cos_i) {
  double sin_i = std::sqrt(std::max(0.0, 1.0 - cos_i * cos_i));
  double sin_t = (n1 / n2) * sin_i;
  if (sin_t >= 1.0) return 0.0;
  double cos_t = std::sqrt(1.0 - sin_t * sin_t);
  double rs = (n1 * cos_i - n2 * cos_t) / (n1 * cos_i + n2 * cos_t);
  double rp = (n1 * cos_t - n2 * cos_i) / (n1 * cos_t + n2 * cos_i);
  double r = 0.5 * (rs * rs + rp * rp);
  return 1.0 - r;
}

double coupling_transmittance(double n1, double n2, double n3, double cos_i) {
  double sin_i = std::sqrt(std::max(0.0, 1.0 - cos_i * cos_i));
  double sin_2 = (n1 / n2) * sin_i;
  if (sin_2 >= 1.0) return 0.0;
  double cos_2 = std::sqrt(1.0 - sin_2 * sin_2);
  double sin_3 = (n2 / n3) * sin_2;
  if (sin_3 >= 1.0) return 0.0;
  double t1 = fresnel_transmittance(n1, n2, cos_i);
  double t2 = fresnel_transmittance(n2, n3, cos_2);
  return t1 * t2;
}

bool transport_one_photon(const SimOpticsParams& p, double n_glass,
                          const CrystalBox& box, Rng& rng,
                          double x, double y, double z,
                          double& exit_x, double& exit_y) {
  const double xlo = box.cx - box.hx, xhi = box.cx + box.hx;
  const double ylo = box.cy - box.hy, yhi = box.cy + box.hy;
  const double hz = box.hz;

  Vec3 d = rng.isotropic();
  double px = x, py = y, pz = z;

  for (int step = 0; step < p.max_steps; ++step) {
    double t_best = std::numeric_limits<double>::infinity();
    int face = -1;
    if (d.x > 1e-12) {
      double t = (xhi - px) / d.x;
      if (t > 0.0 && t < t_best) { t_best = t; face = 0; }
    } else if (d.x < -1e-12) {
      double t = (xlo - px) / d.x;
      if (t > 0.0 && t < t_best) { t_best = t; face = 1; }
    }
    if (d.y > 1e-12) {
      double t = (yhi - py) / d.y;
      if (t > 0.0 && t < t_best) { t_best = t; face = 2; }
    } else if (d.y < -1e-12) {
      double t = (ylo - py) / d.y;
      if (t > 0.0 && t < t_best) { t_best = t; face = 3; }
    }
    if (d.z > 1e-12) {
      double t = (hz - pz) / d.z;
      if (t > 0.0 && t < t_best) { t_best = t; face = 4; }
    } else if (d.z < -1e-12) {
      double t = (0.0 - pz) / d.z;
      if (t > 0.0 && t < t_best) { t_best = t; face = 5; }
    }
    if (face < 0) return false;

    if (rng.uniform() > std::exp(-t_best / p.attenuation_length_mm)) return false;

    px = clampd(px + d.x * t_best, xlo, xhi);
    py = clampd(py + d.y * t_best, ylo, yhi);
    pz = clampd(pz + d.z * t_best, 0.0, hz);

    if (face == 4) {
      double t_coupling = coupling_transmittance(n_glass, p.n_grease, p.n_sipm, d.z);
      if (rng.uniform() < t_coupling) {
        exit_x = px;
        exit_y = py;
        return true;
      }
      d.z = -d.z;
    } else {
      if (rng.uniform() >= p.reflectivity) return false;
      Vec3 n;
      switch (face) {
        case 0: n = {-1, 0, 0}; break;
        case 1: n = {1, 0, 0}; break;
        case 2: n = {0, -1, 0}; break;
        case 3: n = {0, 1, 0}; break;
        default: n = {0, 0, 1}; break;
      }
      if (p.reflector_diffuse) {
        d = rng.cosine_hemisphere(n);
      } else {
        d = specular_reflect(d, n);
      }
    }
  }
  return false;
}
