// Turns 24 ColorChecker readings into a calibration, and scores it.
//
// 1. The six gray patches reflect every wavelength about equally, by a known amount, which gives each
//    band its scale. They also show the sensor's own flaw: the more light reaches it, the larger the
//    share that spills into every band. The LED emits next to no violet, so the 405 nm band shows
//    little else, and a share of it is taken out of the others.
// 2. All 24 patches then give the 3x3 matrix that brings the measured XYZ closest to the
//    published values. It's a least-squares fit, weighted so that it minimizes visible
//    color difference (CIELAB) rather than raw XYZ.
// 3. The score is leave-one-out: each patch is predicted by a calibration fitted without
//    it, so it estimates the error on similar colors the calibration has never seen.
//
// Plain C++ with no Arduino calls, so it can also be compiled and tested on a computer.
#pragma once
#include "color_math.h"

namespace fit {

const int PATCHES = 24, FIRST_GRAY = 18;

// In chart order: Dark Skin at the top left, rows of six, white to black along the bottom.
// L*a*b* (D50, 2 degree) as published by X-Rite for charts made from November 2014 on.
struct Patch { const char *name; float L, a, b; };
const Patch CHART[PATCHES] = {
  {"Dark Skin", 37.54f, 14.37f, 14.92f},      {"Light Skin", 64.66f, 19.27f, 17.50f},
  {"Blue Sky", 49.32f, -3.82f, -22.54f},      {"Foliage", 43.46f, -12.74f, 22.72f},
  {"Blue Flower", 54.94f, 9.61f, -24.79f},    {"Bluish Green", 70.48f, -32.26f, -0.37f},
  {"Orange", 62.73f, 35.83f, 56.50f},         {"Purplish Blue", 39.43f, 10.75f, -45.17f},
  {"Moderate Red", 50.57f, 48.64f, 16.67f},   {"Purple", 30.10f, 22.54f, -20.87f},
  {"Yellow Green", 71.77f, -24.13f, 58.19f},  {"Orange Yellow", 71.51f, 18.24f, 67.37f},
  {"Blue", 28.37f, 15.42f, -49.80f},          {"Green", 54.38f, -39.72f, 32.27f},
  {"Red", 42.43f, 51.05f, 28.62f},            {"Yellow", 81.80f, 2.67f, 80.41f},
  {"Magenta", 50.63f, 51.28f, -14.12f},       {"Cyan", 49.57f, -29.71f, -28.32f},
  {"White", 95.19f, -1.03f, 2.93f},           {"Neutral 8", 81.29f, -0.57f, 0.44f},
  {"Neutral 6.5", 66.89f, -0.75f, -0.06f},    {"Neutral 5", 50.76f, -0.13f, 0.14f},
  {"Neutral 3.5", 35.63f, -0.46f, -0.48f},    {"Black", 20.64f, 0.07f, -0.46f},
};

// What each band should read on the grays. From BabelColor's average ColorChecker spectra
// (charts made before November 2014), seen through the band widths in the AS7343 datasheet
// and scaled to the brightness above.
// There is no published near-infrared value, so that band repeats 745 nm (display only).
const float GRAY[PATCHES - FIRST_GRAY][cm::BANDS_ALL] = {
  {0.5258f, 0.7823f, 0.8268f, 0.8656f, 0.8768f, 0.8807f, 0.8798f, 0.8842f, 0.8881f, 0.8931f, 0.8992f, 0.8992f},
  {0.4238f, 0.5650f, 0.5779f, 0.5907f, 0.5911f, 0.5914f, 0.5901f, 0.5869f, 0.5798f, 0.5714f, 0.5678f, 0.5678f},
  {0.2931f, 0.3552f, 0.3610f, 0.3656f, 0.3648f, 0.3662f, 0.3650f, 0.3624f, 0.3553f, 0.3434f, 0.3367f, 0.3367f},
  {0.1653f, 0.1866f, 0.1899f, 0.1914f, 0.1912f, 0.1916f, 0.1907f, 0.1887f, 0.1836f, 0.1757f, 0.1710f, 0.1710f},
  {0.0831f, 0.0882f, 0.0891f, 0.0890f, 0.0888f, 0.0888f, 0.0883f, 0.0870f, 0.0845f, 0.0815f, 0.0800f, 0.0800f},
  {0.0320f, 0.0325f, 0.0321f, 0.0316f, 0.0315f, 0.0315f, 0.0315f, 0.0315f, 0.0315f, 0.0316f, 0.0323f, 0.0323f},
};

// A patch's true XYZ in daylight (D65): the published D50 value moved over with the Bradford
// transform, then scaled to the white that color_math.h uses.
inline void targetXYZ(int p, double *out) {
  const double fy = (CHART[p].L + 16) / 116, f[3] = {fy + CHART[p].a / 500, fy, fy - CHART[p].b / 200};
  const double white50[3] = {0.96422, 1.0, 0.82521}, white65[3] = {0.95047, 1.0, 1.08883};
  const double bradford[3][3] = {{ 0.9555766, -0.0230393, 0.0631636},
                                 {-0.0282895,  1.0099416, 0.0210077},
                                 { 0.0122982, -0.0204830, 1.3299098}};
  double xyz[3];
  for (int i = 0; i < 3; i++) {
    double cube = f[i] * f[i] * f[i];
    xyz[i] = white50[i] * (cube > 216.0 / 24389 ? cube : (116 * f[i] - 16) * 27 / 24389);
  }
  float w[3];
  cm::whiteXYZ(w[0], w[1], w[2]);
  for (int i = 0; i < 3; i++)
    out[i] = (bradford[i][0] * xyz[0] + bradford[i][1] * xyz[1] + bradford[i][2] * xyz[2]) * w[i] / white65[i];
}

inline void toLab(const double *xyz, double *lab) {
  float L, a, b;
  cm::xyzToLab((float)xyz[0], (float)xyz[1], (float)xyz[2], L, a, b);
  lab[0] = L; lab[1] = a; lab[2] = b;
}

// Solves the 9x9 system A x = b in place (Gaussian elimination, partial pivoting).
inline bool solve9(double A[9][9], double *b, double *x) {
  for (int c = 0; c < 9; c++) {
    int p = c;
    for (int r = c + 1; r < 9; r++) if (fabs(A[r][c]) > fabs(A[p][c])) p = r;
    if (fabs(A[p][c]) < 1e-9) return false;
    for (int k = 0; k < 9; k++) { double t = A[c][k]; A[c][k] = A[p][k]; A[p][k] = t; }
    double t = b[c]; b[c] = b[p]; b[p] = t;
    for (int r = c + 1; r < 9; r++) {
      double m = A[r][c] / A[c][c];
      for (int k = c; k < 9; k++) A[r][k] -= m * A[c][k];
      b[r] -= m * b[c];
    }
  }
  for (int r = 8; r >= 0; r--) {
    x[r] = b[r];
    for (int k = r + 1; k < 9; k++) x[r] -= A[r][k] * x[k];
    x[r] /= A[r][r];
  }
  return true;
}

// Each band's scale and spill from the grays: reflectance = counts * scale + 405 nm counts * spill.
// Weighted toward relative error, so the dark patches count as much as the bright ones.
inline bool fitGrays(const float counts[][cm::BANDS_ALL], int skip, cm::Calibration &c) {
  for (int b = 0; b < cm::BANDS_ALL; b++) {
    double xx = 0, xz = 0, zz = 0, xy = 0, zy = 0;
    for (int g = 0; g < PATCHES - FIRST_GRAY; g++) {
      if (FIRST_GRAY + g == skip) continue;
      const float *n = counts[FIRST_GRAY + g];
      double x = n[b], z = b ? n[0] : 0, y = GRAY[g][b], w = 1 / ((y + 0.03) * (y + 0.03));
      xx += w * x * x; xz += w * x * z; zz += w * z * z; xy += w * x * y; zy += w * z * y;
    }
    zz *= 1.005;                           // prefers little spill where the grays can't tell the two apart
    double det = xx * zz - xz * xz;
    double scale = det > 0 ? (xy * zz - zy * xz) / det : xx > 0 ? xy / xx : 0;
    if (scale <= 0) {
      if (b < cm::BANDS_VISIBLE) return false;
      c.scale[b] = c.spill[b] = 0;         // near-infrared is only displayed: go without it
      continue;
    }
    c.scale[b] = (float)scale;
    c.spill[b] = det > 0 ? (float)((zy * xx - xy * xz) / det) : 0;
  }
  return true;
}

inline void patchXYZ(const cm::Calibration &c, const float *nm, const float *counts, float *xyz) {
  float refl[cm::BANDS_ALL];
  cm::toReflectance(c, counts, refl);
  cm::reflToXYZ(nm, refl, cm::BANDS_VISIBLE, xyz[0], xyz[1], xyz[2]);
}

// Fits c.scale, c.spill and c.matrix to every patch except 'skip' (-1 uses all 24).
inline bool fitAll(const float counts[][cm::BANDS_ALL], const float *nm, int skip, cm::Calibration &c) {
  if (!fitGrays(counts, skip, c)) return false;
  double A[9][9] = {}, b[9] = {}, x[9];
  for (int p = 0; p < PATCHES; p++) {
    if (p == skip) continue;
    float m[3];
    patchXYZ(c, nm, counts[p], m);
    double t[3];
    targetXYZ(p, t);
    double J[3][3];                      // how much L*, a* and b* move per unit of X, Y and Z
    for (int k = 0; k < 3; k++) {
      const double h = 1e-3;
      double hi[3] = {t[0], t[1], t[2]}, lo[3] = {t[0], t[1], t[2]}, labHi[3], labLo[3];
      hi[k] += h; lo[k] -= h;
      toLab(hi, labHi); toLab(lo, labLo);
      for (int i = 0; i < 3; i++) J[i][k] = (labHi[i] - labLo[i]) / (2 * h);
    }
    for (int i = 0; i < 3; i++) {        // one equation each for L*, a* and b*
      double row[9], rhs = 0;
      for (int k = 0; k < 3; k++) {
        rhs += J[i][k] * t[k];
        for (int j = 0; j < 3; j++) row[3 * k + j] = J[i][k] * m[j];
      }
      for (int r = 0; r < 9; r++) {
        b[r] += row[r] * rhs;
        for (int q = 0; q < 9; q++) A[r][q] += row[r] * row[q];
      }
    }
  }
  if (!solve9(A, b, x)) return false;
  for (int i = 0; i < 9; i++) c.matrix[i / 3][i % 3] = (float)x[i];
  return true;
}

// Color difference (CIE76) between patch p as measured with calibration c and its true color.
inline float patchError(const cm::Calibration &c, const float *nm, const float *counts, int p) {
  float m[3];
  patchXYZ(c, nm, counts, m);
  cm::correctXYZ(c, m[0], m[1], m[2]);
  double got[3] = {m[0], m[1], m[2]}, want[3], labGot[3], labWant[3];
  targetXYZ(p, want);
  toLab(got, labGot); toLab(want, labWant);
  double d = 0;
  for (int i = 0; i < 3; i++) d += (labGot[i] - labWant[i]) * (labGot[i] - labWant[i]);
  return (float)sqrt(d);
}

struct Score { float mean, worst; int worstPatch; float each[PATCHES]; };

inline bool score(const float counts[][cm::BANDS_ALL], const float *nm, Score &s) {
  s.mean = s.worst = 0;
  s.worstPatch = 0;
  for (int p = 0; p < PATCHES; p++) {
    cm::Calibration c = {};
    if (!fitAll(counts, nm, p, c)) return false;
    s.each[p] = patchError(c, nm, counts[p], p);
    s.mean += s.each[p] / PATCHES;
    if (s.each[p] > s.worst) { s.worst = s.each[p]; s.worstPatch = p; }
  }
  return true;
}

}  // namespace fit
