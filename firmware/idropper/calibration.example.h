// PLACEHOLDER. Shows the format of calibration.h; the numbers are round values, not a
// measurement, so colors will be wrong. Run firmware/calibrate to make a real one.
#pragma once
#include "color_math.h"

const cm::Calibration CAL = {
  5,  // sensor gain (as7343_gain_t)
  {1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f, 1e-04f},
  {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
  {{1.0f, 0.0f, 0.0f},
   {0.0f, 1.0f, 0.0f},
   {0.0f, 0.0f, 1.0f}},
};
