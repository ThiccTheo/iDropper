"""Draws docs/accuracy.svg: each ColorChecker patch's true color beside what iDropper makes of it.

The readings are the raw ones in firmware/idropper/calibration.example.h. Each patch is predicted by a
calibration fitted to the other 23, with the same math as firmware/calibrate/fit.h, so the errors are
the leave-one-out ones that the calibration sketch prints.

Usage: python -I tools/make_accuracy.py   (or pass another calibration.h)
"""
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_screens as m   # the color math and the chart

SOURCE = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "firmware", "idropper", "calibration.example.h")
OUT = os.path.join(HERE, "..", "docs", "accuracy.svg")
BANDS, GRAYS = 11, range(18, 24)

with open(os.path.join(HERE, "..", "firmware", "calibrate", "fit.h"), encoding="utf-8") as fh:
    GRAY = [[float(v) for v in re.findall(r"([\d.]+)f", row)] for row in re.findall(r"^  \{([\d.f, ]+)\},$", fh.read(), re.M)]
with open(SOURCE, encoding="utf-8") as fh:
    text = fh.read()
NAMES = [name for name, _ in m.CHART]
ROWS = [re.search(rf"^// {re.escape(n)} +([-\d., ]+?)  dE ([\d.]+)$", text, re.M) for n in NAMES]
COUNTS = [[float(v) for v in row[1].split(",")] for row in ROWS]


def solve(A, b):
    """Gaussian elimination with partial pivoting."""
    n, A = len(b), [row[:] + [v] for row, v in zip(A, b)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(A[r][c]))
        A[c], A[p] = A[p], A[c]
        for r in range(n):
            if r != c:
                k = A[r][c] / A[c][c]
                A[r] = [x - k * y for x, y in zip(A[r], A[c])]
    return [A[i][n] / A[i][i] for i in range(n)]


def true_xyz(p):
    """fit.h's targetXYZ: D50 L*a*b* to XYZ, then to D65 with the Bradford transform."""
    L, a, b = m.CHART[p][1]
    fy = (L + 16) / 116
    x, y, z = (w * (t ** 3 if t ** 3 > 216 / 24389 else (116 * t - 16) * 27 / 24389)
               for w, t in zip((0.96422, 1.0, 0.82521), (fy + a / 500, fy, fy - b / 200)))
    return ((0.9555766 * x - 0.0230393 * y + 0.0631636 * z) * m.WX / 0.95047,
            (-0.0282895 * x + 1.0099416 * y + 0.0210077 * z) * m.WY,
            (0.0122982 * x - 0.0204830 * y + 1.3299098 * z) * m.WZ / 1.08883)


TRUE = [true_xyz(p) for p in range(24)]


def predict(skip):
    """XYZ of patch skip, from a calibration that has never seen it."""
    fit = []
    for b in range(BANDS):               # scale and spill, from the grays
        xx = xz = zz = xy = zy = 0
        for g in GRAYS:
            if g == skip: continue
            x, z, y = COUNTS[g][b], COUNTS[g][0] if b else 0, GRAY[g - 18][b]
            w = 1 / (y + 0.03) ** 2
            xx += w * x * x; xz += w * x * z; zz += w * z * z; xy += w * x * y; zy += w * z * y
        zz *= 1.005
        det = xx * zz - xz * xz
        fit.append(((xy * zz - zy * xz) / det, (zy * xx - xy * xz) / det) if det > 0 else (xy / xx, 0))
    xyz = [m.refl_to_xyz([min(max(c[b] * fit[b][0] + c[0] * fit[b][1], 0), 2) for b in range(BANDS)]) for c in COUNTS]
    A, rhs = [[0] * 9 for _ in range(9)], [0] * 9
    for p in range(24):                  # the 3x3 matrix, weighted to minimize the difference in L*a*b*
        if p == skip: continue
        h, J = 1e-3, []
        for k in range(3):
            hi, lo = ([v + s * h * (i == k) for i, v in enumerate(TRUE[p])] for s in (1, -1))
            J.append([(a - b) / (2 * h) for a, b in zip(m.xyz_to_lab(*hi), m.xyz_to_lab(*lo))])
        for i in range(3):
            row = [J[k][i] * xyz[p][j] for k in range(3) for j in range(3)]
            target = sum(J[k][i] * TRUE[p][k] for k in range(3))
            for r in range(9):
                rhs[r] += row[r] * target
                for q in range(9): A[r][q] += row[r] * row[q]
    M = solve(A, rhs)
    return [sum(M[3 * i + j] * xyz[skip][j] for j in range(3)) for i in range(3)]


READ = [predict(p) for p in range(24)]
ERROR = [math.dist(m.xyz_to_lab(*READ[p]), m.xyz_to_lab(*TRUE[p])) for p in range(24)]
for name, e, row in zip(NAMES, ERROR, ROWS):
    if abs(e - float(row[2])) > 0.11: print(f"{name}: {e:.2f} here, {row[2]} on the device")

W, H, GAP, X0, Y0, CW, CH = 132, 96, 18, 24, 20, 150, 156
FONT = 'font-family="Segoe UI, Helvetica, Arial, sans-serif" text-anchor="middle"'
width, height = 2 * X0 + 6 * W + 5 * GAP, Y0 + 4 * CH
el = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
      f'<rect width="{width}" height="{height}" rx="10" fill="#ffffff"/>']
for p in range(24):
    x, y = X0 + p % 6 * CW, Y0 + p // 6 * CH
    for dx, xyz in ((0, TRUE[p]), (W // 2, READ[p])):
        el.append(f'<rect x="{x + dx}" y="{y}" width="{W // 2}" height="{H}" fill="{m.hex_of(m.xyz_to_srgb(*xyz))}"/>')
    el.append(f'<rect x="{x + 0.5}" y="{y + 0.5}" width="{W - 1}" height="{H - 1}" fill="none" stroke="#000000" stroke-opacity="0.15"/>')
    el.append(f'<text x="{x + W // 2}" y="{y + H + 20}" font-size="14" fill="#59636e" {FONT}>{NAMES[p]}</text>')
    el.append(f'<text x="{x + W // 2}" y="{y + H + 39}" font-size="15" fill="#1f2328" {FONT}>ΔE {ERROR[p]:.1f}</text>')
el.append("</svg>")
with open(OUT, "w", encoding="utf-8", newline="\n") as fh:
    fh.write("\n".join(el) + "\n")
worst = max(range(24), key=ERROR.__getitem__)
print(f"mean {sum(ERROR) / 24:.2f}, worst {ERROR[worst]:.2f} ({NAMES[worst]})")
