#include "sim_rng.h"
#include <algorithm>
#include <cmath>

namespace {
Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 normalized(const Vec3& v) {
  double n = std::sqrt(dot(v, v));
  return {v.x / n, v.y / n, v.z / n};
}
}  // namespace

Rng::Rng(uint64_t seed) : eng_(seed) {}

double Rng::uniform() { return std::uniform_real_distribution<double>(0.0, 1.0)(eng_); }
double Rng::uniform(double a, double b) { return a + (b - a) * uniform(); }

long Rng::poisson(double mean) {
  if (mean <= 0.0) return 0;
  return std::poisson_distribution<long>(mean)(eng_);
}

long Rng::binomial(long n, double p) {
  if (n <= 0) return 0;
  if (p <= 0.0) return 0;
  if (p >= 1.0) return n;
  return std::binomial_distribution<long>(n, p)(eng_);
}

double Rng::gaussian(double sigma) {
  if (sigma <= 0.0) return 0.0;
  return std::normal_distribution<double>(0.0, sigma)(eng_);
}

Vec3 Rng::isotropic() {
  double u1 = uniform();
  double u2 = uniform();
  double c = 2.0 * u1 - 1.0;
  double s = std::sqrt(std::max(0.0, 1.0 - c * c));
  double phi = 2.0 * phys::kPi * u2;
  return {s * std::cos(phi), s * std::sin(phi), c};
}

Vec3 Rng::cosine_hemisphere(const Vec3& n) {
  double u1 = uniform();
  double u2 = uniform();
  double r = std::sqrt(u1);
  double phi = 2.0 * phys::kPi * u2;
  Vec3 a = std::fabs(n.x) > 0.9 ? Vec3{0.0, 1.0, 0.0} : Vec3{1.0, 0.0, 0.0};
  Vec3 u = normalized(cross(a, n));
  Vec3 v = cross(n, u);
  return {u.x * r * std::cos(phi) + v.x * r * std::sin(phi) + n.x * std::sqrt(1.0 - u1),
          u.y * r * std::cos(phi) + v.y * r * std::sin(phi) + n.y * std::sqrt(1.0 - u1),
          u.z * r * std::cos(phi) + v.z * r * std::sin(phi) + n.z * std::sqrt(1.0 - u1)};
}
