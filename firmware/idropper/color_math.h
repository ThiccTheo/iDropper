// Color math for iDropper: sensor counts -> reflectance -> CIE XYZ -> sRGB and CIELAB.
//
// The AS7343's 11 visible bands (405-745 nm) give the object's reflectance at 11
// wavelengths. That's interpolated to a 380-780 nm curve, lit by the D65 daylight
// illuminant and weighted by the CIE 1931 2-degree color matching functions, which is
// how the standard defines an object color. The bands are broad, so the result is skewed
// in a repeatable way, and the calibration's 3x3 matrix corrects it.
//
// firmware/idropper and firmware/calibrate each hold a copy of this file, because the
// Arduino IDE can't share one between sketches. Keep the two identical: a calibration is
// only valid for the math it was fitted with.
#pragma once
#include <math.h>
#include <stdint.h>

namespace cm {

const int BANDS_ALL = 12;       // in wavelength order: 11 visible bands, then near-infrared
const int BANDS_VISIBLE = 11;

// One unit's calibration, printed as calibration.h by firmware/calibrate.
struct Calibration {
  uint8_t gain;                 // as7343_gain_t the readings were taken at
  float scale[BANDS_ALL];       // reflectance = counts * scale + counts of the 405 nm band * spill
  float spill[BANDS_ALL];       // negative: takes out the light that bright surfaces spill into every band
  float matrix[3][3];           // corrected XYZ = matrix * XYZ
};

inline void toReflectance(const Calibration &c, const float *counts, float *refl) {
  for (int i = 0; i < BANDS_ALL; i++) refl[i] = fminf(fmaxf(counts[i] * c.scale[i] + counts[0] * c.spill[i], 0.0f), 2.0f);
}

inline void correctXYZ(const Calibration &c, float &X, float &Y, float &Z) {
  float in[3] = {X, Y, Z}, out[3];
  for (int i = 0; i < 3; i++)
    out[i] = fmaxf(c.matrix[i][0] * in[0] + c.matrix[i][1] * in[1] + c.matrix[i][2] * in[2], 0.0f);
  X = out[0]; Y = out[1]; Z = out[2];
}

// 380..780 nm in 10 nm steps (41 rows): CIE 1931 x-bar, y-bar, z-bar, then D65.
const float CMF[41][3] = {
  {0.001368f, 0.000039f, 0.006450f}, {0.004243f, 0.000120f, 0.020050f}, {0.014310f, 0.000396f, 0.067850f},
  {0.043510f, 0.001210f, 0.207400f}, {0.134380f, 0.004000f, 0.645600f}, {0.283900f, 0.011600f, 1.385600f},
  {0.348280f, 0.023000f, 1.747060f}, {0.336200f, 0.038000f, 1.772110f}, {0.290800f, 0.060000f, 1.669200f},
  {0.195360f, 0.090980f, 1.287640f}, {0.095640f, 0.139020f, 0.812950f}, {0.032010f, 0.208020f, 0.465180f},
  {0.004900f, 0.323000f, 0.272000f}, {0.009300f, 0.503000f, 0.158200f}, {0.063270f, 0.710000f, 0.078250f},
  {0.165500f, 0.862000f, 0.042160f}, {0.290400f, 0.954000f, 0.020300f}, {0.433450f, 0.994950f, 0.008750f},
  {0.594500f, 0.995000f, 0.003900f}, {0.762100f, 0.952000f, 0.002100f}, {0.916300f, 0.870000f, 0.001650f},
  {1.026300f, 0.757000f, 0.001100f}, {1.062200f, 0.631000f, 0.000800f}, {1.002600f, 0.503000f, 0.000340f},
  {0.854450f, 0.381000f, 0.000190f}, {0.642400f, 0.265000f, 0.000050f}, {0.447900f, 0.175000f, 0.000020f},
  {0.283500f, 0.107000f, 0.000000f}, {0.164900f, 0.061000f, 0.000000f}, {0.087400f, 0.032000f, 0.000000f},
  {0.046770f, 0.017000f, 0.000000f}, {0.022700f, 0.008210f, 0.000000f}, {0.011359f, 0.004102f, 0.000000f},
  {0.005790f, 0.002091f, 0.000000f}, {0.002899f, 0.001047f, 0.000000f}, {0.001440f, 0.000520f, 0.000000f},
  {0.000690f, 0.000249f, 0.000000f}, {0.000332f, 0.000120f, 0.000000f}, {0.000166f, 0.000060f, 0.000000f},
  {0.000083f, 0.000030f, 0.000000f}, {0.000042f, 0.000015f, 0.000000f},
};
const float D65[41] = {
  49.9755f, 54.6482f, 82.7549f, 91.4860f, 93.4318f, 86.6823f, 104.865f, 117.008f, 117.812f, 114.861f,
  115.923f, 108.811f, 109.354f, 107.802f, 104.790f, 107.689f, 104.405f, 104.046f, 100.000f, 96.3342f,
  95.7880f, 88.6856f, 90.0062f, 89.5991f, 87.6987f, 83.2886f, 83.6992f, 80.0268f, 80.2146f, 82.2778f,
  78.2842f, 69.7213f, 71.6091f, 74.3490f, 61.6040f, 69.8856f, 75.0870f, 63.5927f, 46.4182f, 66.8054f,
  63.3828f,
};

// Reflectance at wavelength nm, linear between the band centers (sorted), flat past the ends.
inline float interp(const float *nm, const float *r, int n, float w) {
  if (w <= nm[0]) return r[0];
  if (w >= nm[n - 1]) return r[n - 1];
  for (int i = 1; i < n; i++)
    if (w <= nm[i]) {
      float t = (w - nm[i - 1]) / (nm[i] - nm[i - 1]);
      return r[i - 1] + t * (r[i] - r[i - 1]);
    }
  return r[n - 1];
}

// XYZ of a reflectance curve under D65, scaled so a perfect white has Y = 1.
inline void reflToXYZ(const float *nm, const float *r, int n, float &X, float &Y, float &Z) {
  float x = 0, y = 0, z = 0, k = 0;
  for (int i = 0; i < 41; i++) {
    float rr = interp(nm, r, n, 380.0f + 10.0f * i);
    float e = D65[i];
    x += rr * e * CMF[i][0];
    y += rr * e * CMF[i][1];
    z += rr * e * CMF[i][2];
    k += e * CMF[i][1];
  }
  X = x / k; Y = y / k; Z = z / k;
}

// The table's own D65 white (reflectance 1 everywhere), used as the reference white.
inline void whiteXYZ(float &X, float &Y, float &Z) {
  float x = 0, y = 0, z = 0, k = 0;
  for (int i = 0; i < 41; i++) {
    x += D65[i] * CMF[i][0]; y += D65[i] * CMF[i][1]; z += D65[i] * CMF[i][2]; k += D65[i] * CMF[i][1];
  }
  X = x / k; Y = y / k; Z = z / k;
}

inline float labF(float t) { return t > 216.0f / 24389.0f ? cbrtf(t) : (24389.0f / 27.0f * t + 16.0f) / 116.0f; }

inline void xyzToLab(float X, float Y, float Z, float &L, float &a, float &b) {
  float Xw, Yw, Zw;
  whiteXYZ(Xw, Yw, Zw);
  float fx = labF(X / Xw), fy = labF(Y / Yw), fz = labF(Z / Zw);
  L = 116.0f * fy - 16.0f; a = 500.0f * (fx - fy); b = 200.0f * (fy - fz);
}

inline uint8_t toSrgb8(float c) {
  if (c <= 0) return 0;
  if (c >= 1) return 255;
  float v = c <= 0.0031308f ? 12.92f * c : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
  return (uint8_t)lroundf(v * 255.0f);
}

// XYZ (white Y = 1) -> 8-bit sRGB. The table white is rescaled to sRGB's D65 white
// first, so a perfect white comes out as 255, 255, 255. Out-of-gamut colors are clipped.
inline void xyzToSrgb(float X, float Y, float Z, uint8_t &R, uint8_t &G, uint8_t &B) {
  float Xw, Yw, Zw;
  whiteXYZ(Xw, Yw, Zw);
  X *= 0.95047f / Xw; Y *= 1.0f / Yw; Z *= 1.08883f / Zw;
  float r =  3.2404542f * X - 1.5371385f * Y - 0.4985314f * Z;
  float g = -0.9692660f * X + 1.8760108f * Y + 0.0415560f * Z;
  float b =  0.0556434f * X - 0.2040259f * Y + 1.0572252f * Z;
  R = toSrgb8(r); G = toSrgb8(g); B = toSrgb8(b);
}

// Rough on-screen color for a wavelength (for the spectrum bars only), adapted from Dan Bruton's
// approximation.
inline void wavelengthRGB(float nm, uint8_t &R, uint8_t &G, uint8_t &B) {
  float r = 0, g = 0, b = 0;
  if (nm < 440) { r = -(nm - 440) / 60.0f; b = 1; }
  else if (nm < 490) { g = (nm - 440) / 50.0f; b = 1; }
  else if (nm < 510) { g = 1; b = -(nm - 510) / 20.0f; }
  else if (nm < 580) { r = (nm - 510) / 70.0f; g = 1; }
  else if (nm < 645) { r = 1; g = -(nm - 645) / 65.0f; }
  else { r = 1; }
  float f = nm < 420 ? 0.4f + 0.6f * (nm - 380) / 40.0f : nm > 700 ? 0.4f + 0.6f * (780 - nm) / 80.0f : 1.0f;
  R = (uint8_t)(255 * fminf(1, r * f)); G = (uint8_t)(255 * fminf(1, g * f)); B = (uint8_t)(255 * fminf(1, b * f));
}

}  // namespace cm
