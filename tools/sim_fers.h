#pragma once
// Ported from paolomutti/SiPMSimulation (src/fers.h, src/fers.cpp): FERS A5202
// charge path (ADC counts) and timing path (ToT in LSB) from phe.
#include "sim_rng.h"

struct FersParams {
  double cf_fF = 150.0;
  bool hg = true;
  double shaper_gain = 1.0;
  int adc_bits = 13;
  double adc_fs_V = 2.5;
  double noise_lsb = 0.0;
  double threshold_adc = 44.0;
  bool zero_suppress = true;
  double fast_shaper_ns = 15.0;
  double tot_lsb_ns = 0.5;
  int tot_bits = 9;
  double sipm_gain = 2.5e6;
};

class FersModel {
public:
  explicit FersModel(const FersParams& p) : p_(p) {}
  double charge_per_phe_pC() const;
  double preamp_gain_V_per_pC() const;
  int adc_max() const;
  double adc_per_phe() const;
  long phe_to_adc(Rng& rng, long phe) const;
  int tot_max_counts() const;
  long tot_counts(long adc) const;
  long apply_zs(long adc) const;

private:
  FersParams p_;
};
