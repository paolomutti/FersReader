#pragma once
// Ported from paolomutti/SiPMSimulation (src/rng.h, src/constants.h).
#include <cstdint>
#include <random>

namespace phys {
constexpr double kPi = 3.14159265358979323846;
constexpr double kElementaryCharge = 1.602176634e-19;
}  // namespace phys

struct Vec3 {
  double x = 0.0, y = 0.0, z = 0.0;
};

class Rng {
public:
  explicit Rng(uint64_t seed);
  double uniform();
  double uniform(double a, double b);
  long poisson(double mean);
  long binomial(long n, double p);
  double gaussian(double sigma);
  Vec3 isotropic();
  Vec3 cosine_hemisphere(const Vec3& n);

private:
  std::mt19937_64 eng_;
};
