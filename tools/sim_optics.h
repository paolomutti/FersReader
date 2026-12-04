#pragma once
// Ported from paolomutti/SiPMSimulation (src/optics.h, src/optics.cpp).
#include "sim_rng.h"

struct SimOpticsParams {
  double reflectivity = 0.97;
  bool reflector_diffuse = true;
  double n_grease = 1.46;
  double n_sipm = 1.50;
  double attenuation_length_mm = 2000.0;
  int max_steps = 2000;
};

// Scintillator box [cx-hx, cx+hx] x [cy-hy, cy+hy] x [0, hz];
// the face z = hz is coupled to the SiPM, the other 5 faces are reflective.
struct CrystalBox {
  double cx = 0, cy = 0, hx = 12, hy = 12, hz = 4;
};

double fresnel_transmittance(double n1, double n2, double cos_i);
double coupling_transmittance(double n1, double n2, double n3, double cos_i);

// Transports one photon born at (x,y,z); returns true if it exits through the
// coupled face, with the exit position in (exit_x, exit_y).
bool transport_one_photon(const SimOpticsParams& p, double n_glass,
                          const CrystalBox& box, Rng& rng,
                          double x, double y, double z,
                          double& exit_x, double& exit_y);
