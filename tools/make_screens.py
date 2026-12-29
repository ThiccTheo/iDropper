"""Renders every screen the iDropper can show, as one SVG sheet per program:
docs/screens.svg (main firmware) and docs/calibrate-screens.svg (calibration sketch).

Mirrors the drawing code in idropper.ino and calibrate.ino (same coordinates, text sizes,
wrapping and colors) with a monospace stand-in for the Adafruit GFX 6x8 font, and runs the
same color math as color_math.h (without a unit's calibration), so the example color and
its name are real.

Usage: python -I tools/make_screens.py   (or pass a folder to write the sheets to)

The PNG beside each SVG is a browser screenshot of it at full size. Take new ones after a change.
"""
import csv
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FIRMWARE = os.path.join(HERE, "..", "firmware")
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "docs")


# All screen text comes from each program's ui_text.h, so the renders can't drift from it.
def ui_text(program):
    with open(os.path.join(FIRMWARE, program, "ui_text.h"), encoding="utf-8") as fh:
        return {m.group(1): m.group(2).replace('\\"', '"').replace("\\n", "\n")
                for m in re.finditer(r'#define\s+(T_\w+)\s+"((?:[^"\\]|\\.)*)"', fh.read())}


T, C = ui_text("idropper"), ui_text("calibrate")

# ---------------- color math (same as color_math.h) ----------------
CMF = [(0.001368, 0.000039, 0.006450), (0.004243, 0.000120, 0.020050), (0.014310, 0.000396, 0.067850),
       (0.043510, 0.001210, 0.207400), (0.134380, 0.004000, 0.645600), (0.283900, 0.011600, 1.385600),
       (0.348280, 0.023000, 1.747060), (0.336200, 0.038000, 1.772110), (0.290800, 0.060000, 1.669200),
       (0.195360, 0.090980, 1.287640), (0.095640, 0.139020, 0.812950), (0.032010, 0.208020, 0.465180),
       (0.004900, 0.323000, 0.272000), (0.009300, 0.503000, 0.158200), (0.063270, 0.710000, 0.078250),
       (0.165500, 0.862000, 0.042160), (0.290400, 0.954000, 0.020300), (0.433450, 0.994950, 0.008750),
       (0.594500, 0.995000, 0.003900), (0.762100, 0.952000, 0.002100), (0.916300, 0.870000, 0.001650),
       (1.026300, 0.757000, 0.001100), (1.062200, 0.631000, 0.000800), (1.002600, 0.503000, 0.000340),
       (0.854450, 0.381000, 0.000190), (0.642400, 0.265000, 0.000050), (0.447900, 0.175000, 0.000020),
       (0.283500, 0.107000, 0), (0.164900, 0.061000, 0), (0.087400, 0.032000, 0), (0.046770, 0.017000, 0),
       (0.022700, 0.008210, 0), (0.011359, 0.004102, 0), (0.005790, 0.002091, 0), (0.002899, 0.001047, 0),
       (0.001440, 0.000520, 0), (0.000690, 0.000249, 0), (0.000332, 0.000120, 0), (0.000166, 0.000060, 0),
       (0.000083, 0.000030, 0), (0.000042, 0.000015, 0)]
D65 = [49.9755, 54.6482, 82.7549, 91.486, 93.4318, 86.6823, 104.865, 117.008, 117.812, 114.861, 115.923,
       108.811, 109.354, 107.802, 104.79, 107.689, 104.405, 104.046, 100.0, 96.3342, 95.788, 88.6856, 90.0062,
       89.5991, 87.6987, 83.2886, 83.6992, 80.0268, 80.2146, 82.2778, 78.2842, 69.7213, 71.6091, 74.349,
       61.604, 69.8856, 75.087, 63.5927, 46.4182, 66.8054, 63.3828]
BANDS = [(405, "405"), (425, "425"), (450, "450"), (475, "475"), (515, "515"), (550, "550"), (555, "555"),
         (600, "600"), (640, "640"), (690, "690"), (745, "745"), (855, "NIR")]
NM = [b[0] for b in BANDS[:11]]


def interp(r, w):
    if w <= NM[0]: return r[0]
    if w >= NM[-1]: return r[10]
    for i in range(1, 11):
        if w <= NM[i]:
            t = (w - NM[i - 1]) / (NM[i] - NM[i - 1])
            return r[i - 1] + t * (r[i] - r[i - 1])


def refl_to_xyz(r):
    x = y = z = k = 0
    for i in range(41):
        rr, e = interp(r, 380 + 10 * i), D65[i]
        x += rr * e * CMF[i][0]; y += rr * e * CMF[i][1]; z += rr * e * CMF[i][2]; k += e * CMF[i][1]
    return x / k, y / k, z / k


WX, WY, WZ = refl_to_xyz([1.0] * 11)


def srgb8(c):
    if c <= 0: return 0
    if c >= 1: return 255
    v = 12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055
    return round(v * 255)


def xyz_to_srgb(X, Y, Z):
    X *= 0.95047 / WX; Y *= 1 / WY; Z *= 1.08883 / WZ
    r = 3.2404542 * X - 1.5371385 * Y - 0.4985314 * Z
    g = -0.9692660 * X + 1.8760108 * Y + 0.0415560 * Z
    b = 0.0556434 * X - 0.2040259 * Y + 1.0572252 * Z
    return srgb8(r), srgb8(g), srgb8(b)


def f(t): return t ** (1 / 3) if t > 216 / 24389 else (24389 / 27 * t + 16) / 116


def xyz_to_lab(X, Y, Z):
    fx, fy, fz = f(X / WX), f(Y / WY), f(Z / WZ)
    return 116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)


def hex_to_lab(h):
    rgb = [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    lin = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb]
    r, g, b = lin
    X = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b
    Y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b
    Z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b
    fx, fy, fz = f(X / 0.95047), f(Y / 1.0), f(Z / 1.08883)
    return 116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)


NAMES = []
with open(os.path.join(HERE, "colornames.csv"), encoding="utf-8", newline="") as fh:
    for row in csv.DictReader(fh):
        NAMES.append((row["name"], hex_to_lab(row["hex"])))


def hex_of(rgb): return "#%02x%02x%02x" % tuple(rgb)


def color_of(refl):
    X, Y, Z = refl_to_xyz(refl[:11])
    rgb = xyz_to_srgb(X, Y, Z)
    L, a, b = xyz_to_lab(X, Y, Z)
    name, lab = min(NAMES, key=lambda n: (n[1][0] - L) ** 2 + (n[1][1] - a) ** 2 + (n[1][2] - b) ** 2)
    dE = math.dist(lab, (L, a, b))
    return dict(refl=refl, rgb=rgb, L=L, a=a, b=b, name=name, dE=dE)


# example scans, one per color screen
TEAL = color_of([0.10, 0.12, 0.20, 0.38, 0.55, 0.47, 0.44, 0.17, 0.08, 0.07, 0.12, 0.30])
RED_SCAN = color_of([0.08, 0.03, 0.02, 0.02, 0.02, 0.02, 0.02, 0.24, 0.95, 0.95, 0.95, 0.95])   # a two-line name
PURPLE = color_of([0.30, 0.34, 0.33, 0.24, 0.12, 0.10, 0.10, 0.16, 0.28, 0.38, 0.46, 0.55])
YELLOW_SCAN = color_of([0.02, 0.02, 0.11, 0.48, 0.92, 1.00, 1.00, 1.00, 0.97, 0.96, 0.96, 0.96])   # one word, longer than a line
SKY = color_of([0.45, 0.58, 0.70, 0.72, 0.60, 0.48, 0.46, 0.34, 0.30, 0.32, 0.38, 0.50])
BROWN = color_of([0.05, 0.05, 0.05, 0.03, 0.02, 0.06, 0.11, 0.18, 0.20, 0.21, 0.21, 0.23])       # a name that has to break at its hyphen
assert color_of([1.0] * 12)["rgb"] == (255, 255, 255)   # a perfect white must come out white


def wavelength_rgb(nm):
    r = g = b = 0.0
    if nm < 440: r, b = -(nm - 440) / 60, 1
    elif nm < 490: g, b = (nm - 440) / 50, 1
    elif nm < 510: g, b = 1, -(nm - 510) / 20
    elif nm < 580: r, g = (nm - 510) / 70, 1
    elif nm < 645: r, g = 1, -(nm - 645) / 65
    else: r = 1
    k = 0.4 + 0.6 * (nm - 380) / 40 if nm < 420 else 0.4 + 0.6 * (780 - nm) / 80 if nm > 700 else 1
    return tuple(int(255 * min(1, c * k)) for c in (r, g, b))


def pct_of(v):
    V = [3.50, 3.61, 3.69, 3.71, 3.73, 3.75, 3.77, 3.79, 3.80, 3.82, 3.84, 3.85, 3.87, 3.91, 3.95, 3.98, 4.02,
         4.08, 4.11, 4.15]
    if v <= V[0]: return 0
    if v >= V[-1]: return 100
    for i in range(1, 20):
        if v < V[i]: return min(99, round(100 / 19 * (i - 1 + (v - V[i - 1]) / (V[i] - V[i - 1]))))


def volts(pct):
    """The battery voltage that shows as pct."""
    return next(v / 1000 for v in range(3500, 4200) if pct_of(v / 1000) == pct)


# ---------------- a tiny GFX-like canvas ----------------
WHITE, BLACK, RED, GREEN, YELLOW = "#ffffff", "#000000", "#ff0000", "#00ff00", "#ffff00"
GRAY, LIGHT, LINE, FOOT_BG = "#848284", "#c6c3c6", "#393c39", "#101410"
FONT = 'font-family="Consolas, Menlo, monospace"'


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


class Screen:
    """Same primitives and coordinates as the firmware's drawing code."""

    def __init__(self):
        self.el = [f'<rect width="240" height="320" fill="{BLACK}"/>']

    def rect(self, x, y, w, h, fill, rx=0):
        self.el.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}"/>')

    def frame(self, x, y, w, h, stroke, rx=0):
        self.el.append(f'<rect x="{x + 0.5}" y="{y + 0.5}" width="{w - 1}" height="{h - 1}" rx="{rx}" fill="none" stroke="{stroke}"/>')

    def circle(self, cx, cy, r, fill=None, stroke=None):
        self.el.append(f'<circle cx="{cx + 0.5}" cy="{cy + 0.5}" r="{r}" fill="{fill or "none"}" stroke="{stroke or "none"}"/>')

    def polygon(self, points, fill):
        self.el.append(f'<polygon points="{" ".join(f"{x},{y}" for x, y in points)}" fill="{fill}"/>')

    @staticmethod
    def width(s, size):
        return len(s) * 6 * size - size

    def text(self, x, y, s, size, color):
        fs = 6 * size / 0.55
        self.el.append(f'<text x="{x}" y="{y + 7 * size}" font-size="{fs:.2f}" fill="{color}" {FONT} '
                       f'textLength="{max(1, self.width(s, size))}" lengthAdjust="spacingAndGlyphs">{esc(s)}</text>')

    def centered(self, y, s, size, color):
        self.text((240 - self.width(s, size)) // 2, y, s, size, color)

    def right(self, xr, y, s, size, color):
        self.text(xr - self.width(s, size), y, s, size, color)

    def wrapped(self, x, y, w, s, size, color, max_lines):
        per, line_h, lines, rest = w // (6 * size), 8 * size + 3, 0, s
        while rest and lines < max_lines:
            if len(rest) <= per:
                line, rest = rest, ""
            else:
                cut, hyphen = rest.rfind(" ", 0, per + 1), rest.rfind("-", 0, per) + 1
                if hyphen > cut and len(rest) - cut - 1 > per: cut = hyphen
                if cut <= 0: cut = per
                line, rest = rest[:cut], rest[cut:].strip()
            if lines == max_lines - 1 and rest:
                line = (line if len(line) <= per - 3 else line[:per - 3]) + "..."
            self.text(x, y + lines * line_h, line, size, color)
            lines += 1
        return y + lines * line_h

    def svg(self):
        return "\n".join(self.el)


def lerp_rg(pct):
    return "#%02x%02x00" % (min(255, 510 * (100 - pct) // 100), min(255, 510 * pct // 100))


def battery_outline(pct): return RED if pct == 0 else GREEN if pct == 100 else LIGHT


def header(s, label, color, v):
    pct = pct_of(v)
    s.text(12, 7, label, 2, color)
    outline = battery_outline(pct)
    s.right(196, 10, f"{pct}%", 1, LIGHT)
    s.frame(202, 8, 24, 12, outline)
    s.rect(226, 11, 2, 6, outline)
    s.rect(204, 10, 20 * pct // 100, 8, lerp_rg(pct))
    s.rect(12, 28, 216, 1, LINE)


def footer(s, t, color=LIGHT):
    s.rect(0, 292, 240, 28, FOOT_BG)
    s.circle(18, 305, 6, stroke=color)
    s.circle(18, 305, 2, fill=color)
    s.text(32, 302, t, 1, color)


def spectrum(s, refl):
    mx = max(0.01, max(refl))
    for i, (nm, lab) in enumerate(BANDS):
        h = int(42 * max(0, refl[i]) / mx)
        if h: s.rect(12 + i * 18 + 2, 268 - h, 14, h, "#%02x%02x%02x" % (wavelength_rgb(nm) if i < 11 else (110, 110, 110)))
        s.text(12 + i * 18, 282 if i % 2 else 272, lab, 1, GRAY)
    s.rect(12, 269, 216, 1, LINE)


def color_screen(c, live, v=3.94, foot=None, title=None, title_color=None):
    s = Screen()
    header(s, title or (T["T_MEASURING"] if live else T["T_MEASURED"]), title_color or (YELLOW if live else GREEN), v)
    r, g, b = c["rgb"]
    s.rect(12, 38, 216, 104, "#%02x%02x%02x" % (r, g, b), rx=8)
    s.frame(12, 38, 216, 104, LINE, rx=8)
    s.wrapped(12, 152 if len(c["name"]) > 18 else 161, 216, c["name"], 2, WHITE, 2)   # one line sits mid-slot
    s.text(12, 192, "#%02X%02X%02X" % (r, g, b), 2, WHITE)
    s.right(228, 199, T["T_MATCH_FMT"].replace("%.1f", "%.1f" % c["dE"]), 1, GRAY)
    s.text(12, 212, "RGB %u %u %u" % (r, g, b), 1, LIGHT)
    s.right(228, 212, "L*a*b* %d %d %d" % (round(c["L"]), round(c["a"]), round(c["b"])), 1, LIGHT)
    spectrum(s, c["refl"])
    footer(s, foot or (T["T_FOOT_MEASURING"] if live else T["T_FOOT_MEASURED"]))
    return s


def failed_screen(warn, c, pct):
    return color_screen(c, True, volts(pct), foot=T[warn], title=T["T_FAILED"], title_color=RED)


def splash(text, foot=None):
    s = Screen()
    s.centered(125, text["T_SPLASH_1"], 4, WHITE)
    for i in range(11):
        s.rect(44 + i * 14, 171, 12, 4, "#%02x%02x%02x" % wavelength_rgb(BANDS[i][0]))
    s.centered(187, text["T_SPLASH_2"], 1, GRAY)
    if foot: footer(s, foot)
    return s


def big_battery(s, pct, fill, outline):
    s.frame(56, 82, 120, 56, outline, rx=6)
    s.frame(57, 83, 118, 54, outline, rx=5)
    s.rect(176, 98, 8, 24, outline, rx=2)
    w = 108 * max(0, min(100, pct)) // 100
    if w: s.rect(62, 88, w, 44, fill, rx=3)


def notes(s, what, switch, after):
    s.centered(196, T[what], 1, LIGHT)
    s.centered(213, T[switch], 1, LIGHT)
    s.centered(230, T[after], 1, GRAY)


def charging(v, peek):
    s = Screen()
    pct, full = pct_of(v), v >= 4.15
    header(s, T["T_CHG_FULL_TITLE"] if full else T["T_CHG_TITLE"], GREEN if full else YELLOW, v)
    big_battery(s, pct, lerp_rg(pct), battery_outline(pct))
    s.centered(154, f"{pct}%", 3, WHITE)
    notes(s, "T_CHG_FULL_NOTE" if full else "T_CHG_NOTE", "T_CHG_FULL_SWITCH" if full else "T_KEEP_ON", "T_CHG_NEXT")
    footer(s, T["T_FOOT_PEEK"] if peek else T["T_FOOT_OFF_FMT"].replace("%d", "10"))
    return s


def low(view=False):
    s = Screen()
    header(s, T["T_LOW_TITLE"], RED, 3.48)
    big_battery(s, 0, RED, RED)
    s.centered(154, "0%", 3, WHITE)
    notes(s, "T_LOW_NOTE", "T_KEEP_ON", "T_LOW_NEXT")
    footer(s, T["T_FOOT_PEEK"] if view else T["T_FOOT_OFF_FMT"].replace("%d", "10"))
    return s


def off():
    s = Screen()
    s.centered(152, "(display off)", 1, "#333333")
    return s


# ---------------- calibration screens ----------------
# The chart (names and published L*a*b*, D50) comes from fit.h.
with open(os.path.join(FIRMWARE, "calibrate", "fit.h"), encoding="utf-8") as fh:
    CHART = [(m[0], [float(v) for v in m[1:]]) for m in
            re.findall(r'\{"([^"]+)", ([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f\}', fh.read())]
assert len(CHART) == 24
WHITE_PATCH, ORDER = 18, list(range(18, 24)) + list(range(18))


def chart_rgb(patch):
    """Same as fit.h's targetXYZ: D50 L*a*b* to XYZ, then to D65 with the Bradford transform."""
    L, a, b = CHART[patch][1]
    fy = (L + 16) / 116
    x, y, z = (w * (t ** 3 if t ** 3 > 216 / 24389 else (116 * t - 16) * 27 / 24389)
               for w, t in zip((0.96422, 1.0, 0.82521), (fy + a / 500, fy, fy - b / 200)))
    return xyz_to_srgb((0.9555766 * x - 0.0230393 * y + 0.0631636 * z) * WX / 0.95047,
                       (-0.0282895 * x + 1.0099416 * y + 0.0210077 * z) * WY,
                       (0.0122982 * x - 0.0204830 * y + 1.3299098 * z) * WZ / 1.08883)


def reading_rgb(patch):
    """An example of an uncorrected reading: the patch's color, a little washed out."""
    rgb = chart_rgb(patch)
    return [round(0.85 * c + 0.15 * sum(rgb) / 3) for c in rgb]


CORNERS = {0: "T_TOP_LEFT", 5: "T_TOP_RIGHT", 18: "T_BOTTOM_LEFT", 23: "T_BOTTOM_RIGHT"}


def chart(title, color, foot, done, framed):
    """What every calibration screen shares: header, footer, and the chart. done: how many are measured."""
    s = Screen()
    s.text(12, 7, C[title], 2, color)
    s.right(228, 10, C["T_COUNT_FMT"] % (done, 24), 1, LIGHT)
    s.rect(12, 28, 216, 1, LINE)
    for p in range(24):
        x, y, c = 12 + p % 6 * 37, 38 + p // 6 * 23, hex_of(chart_rgb(p))
        if p in ORDER[:done]: s.rect(x, y, 31, 17, c)
        else: s.frame(x, y, 31, 17, c)
        if p == framed:
            s.frame(x - 3, y - 3, 37, 23, WHITE)
            s.frame(x - 2, y - 2, 35, 21, WHITE)
    footer(s, foot)
    return s


def patch_screen(title, color, foot, n, read=None, counted=False):
    """Asks for the patch after the first n. read: the patch whose color the measurement shows, if any."""
    p = ORDER[n]
    s = chart(title, color, C[foot], n + counted, p)
    for x, square, shown in ((13, 113, p), (120, 120, read)):
        if shown is None: continue
        c = hex_of(chart_rgb(p) if x == 13 else reading_rgb(shown))
        s.rect(x, 139, 107, 82, c, 7)
        s.rect(square, 139, 7, 82, c)
    s.frame(12, 138, 216, 84, LINE, 8)
    for x, label in ((66, "T_PATCH"), (174, "T_MEASUREMENT")): s.text(x - len(C[label]) * 3, 228, C[label], 1, GRAY)
    s.text(12, 248, CHART[p][0], 2, WHITE)
    s.text(12, 271, C["T_POSITION_FMT"] % (p // 6 + 1, p % 6 + 1) + C.get(CORNERS.get(p), ""), 1, GRAY)
    return s


def results(errors):
    """The results for these 24 errors (dE), in chart order."""
    worst = errors.index(max(errors))
    bad = errors[worst] > 15
    s = chart("T_FAILED" if bad else "T_CALIBRATED", RED if bad else GREEN, C["T_FOOT_REDO_FMT"] % CHART[worst][0], 24, worst)
    s.text(12, 138, C["T_AVERAGE_FMT"] % (sum(errors) / 24), 2, WHITE)
    s.text(12, 161, C["T_SUSPECT_FMT" if bad else "T_WORST_FMT"] % CHART[worst][0], 1, GRAY)
    s.right(228, 161, C["T_PATCH_DE_FMT"] % errors[worst], 1, GRAY)
    for p, e in enumerate(errors):
        h = max(1, round(72 * e / errors[worst]))
        s.rect(12 + 9 * p, 250 - h, 7, h, hex_of(chart_rgb(p)))
    s.rect(12, 250, 216, 1, LINE)
    s.text(12, 260, C["T_BAD_1" if bad else "T_GOOD_1"], 1, LIGHT)
    s.text(12, 274, C["T_BAD_2" if bad else "T_GOOD_2"], 1, GRAY)
    return s


# ---------------- the sheets ----------------
tr, tg, tb = TEAL["rgb"]
teal_hex = "%02X%02X%02X" % (tr, tg, tb)
SW = "power switch"


def dome_color(rgb, level=1.0):
    """The dome glows a color's hue at full strength; level fades it toward an unlit dome."""
    top = max(rgb)
    return hex_of(round(level * 255 * c / top + (1 - level) * d) for c, d in zip(rgb, (236, 236, 230)))


# what the dome does on each screen: fill color, and the words beside it
OFF = ("#b9b9b1", "off")
DIM = 0.5   # how dark a dimmed screen is drawn
groups = [
  ("Startup", [
    ("1. Startup", splash(T), 1.0, "Shown for 2 s after you turn the " + SW + " on.",
     ["Connected to a computer → 9.", "Battery empty → 13.", "Otherwise → 2."], OFF),
  ]),
  ("Color", [
    ("2. Measured", color_screen(TEAL, False, volts(72)), 1.0, "The last color you measured.",
     ["Hold the button → 3.", "No input for 2 min → 4.", "Kept when you switch off."], (dome_color(TEAL["rgb"]), "measured color")),
    ("3. Measuring", color_screen(RED_SCAN, True, volts(91)), 1.0, "About 3 readings a second while you hold the button.",
     ["Release → keeps the color → 2."], (dome_color(RED_SCAN["rgb"]), "color being measured")),
    ("4. Idle", color_screen(PURPLE, False, volts(58), foot=T["T_FOOT_WAKE"]), DIM,
     "Dims after 2 min without input.", ["The first press only wakes it → 2.", "No input for 10 min → 5."], (dome_color(PURPLE["rgb"], 0.35), "measured color, dimmed")),
    ("5. Asleep", off(), 1.0,
     "After 10 min without input the screen turns off, so a " + SW + " left on lasts days.",
     ["Press → wakes to the same screen.", "Battery empty → 13."], OFF),
    ("6. Failed: too bright", failed_screen("T_WARN_BRIGHT", YELLOW_SCAN, 43), 1.0,
     "Glare or a light source is swamping the sensor. The last good color stays.",
     ["Block the outside light → 3.", "Release → keeps the color shown → 2."], (dome_color(YELLOW_SCAN["rgb"]), "last good color")),
    ("7. Failed: no surface", failed_screen("T_WARN_NO_SURFACE", SKY, 26), 1.0,
     "Almost no light comes back: the tip is in the air, or the surface is nearly pure black. The last good color stays.",
     ["Set the tip flush on the object → 3.", "Release → keeps the color shown → 2."], (dome_color(SKY["rgb"]), "last good color")),
    ("8. Failed: no sensor", failed_screen("T_FOOT_NO_SENSOR", BROWN, 12), 1.0,
     "The sensor isn't responding. The measured color stays, and it keeps retrying.",
     ["Check the sensor wiring.", "Sensor responds → 2.", "No input for 2 min → 4."], (dome_color(BROWN["rgb"]), "measured color")),
  ]),
  ("Charging (computer USB)", [
    ("9. Charging", charging(volts(35), False), DIM,
     "Dim. Charges only with the " + SW + " ON. Counts down, then the screen turns off.",
     ["After 10 s → 10.", "Hold the button → 11.", "Unplug → 2."], OFF),
    ("10. Charging: display off", off(), 1.0, "Screen off while it charges.",
     ["Hold the button → 11.", "Unplug → 2."], OFF),
    ("11. Charging: view", charging(volts(68), True), DIM, "Dim. While you hold the button.",
     ["Release → 10."], OFF),
    ("12. Charged", charging(4.18, False), 1.0,
     "Bright. The battery is full, or the " + SW + " is OFF (it can't tell the two apart, so the note covers both).",
     ["After 10 s → 10.", "Hold the button to keep it on.", "Unplug → 2."], ("#28e03c", "green")),
  ]),
  ("Drained battery", [
    ("13. Drained", low(), DIM, "Dim. The battery is empty (3.5 V). Counts down, then the screen turns off.",
     ["After 10 s → 15.", "Hold the button → 14.", "Plug into a computer → 9.", "Other charger → restarts once charging."], OFF),
    ("14. Drained: view", low(view=True), DIM, "Dim. While you hold the button.",
     ["Release → 15.", "Plug into a computer → 9."], OFF),
    ("15. Drained: asleep", off(), 1.0, "Screen off. It still draws a little, so switch it off if you can't charge soon.",
     ["Hold the button → 14.", "Charging → restarts."], OFF),
  ]),
]

def disconnected(n, view=False):
    s = Screen()
    count = C["T_COUNT_FMT"] % (n, 24)
    s.text(12, 7, C["T_DISCONNECTED"], 2, RED)
    s.right(228, 10, count, 1, LIGHT)
    s.rect(12, 28, 216, 1, LINE)
    s.circle(66, 110, 9, fill=RED)                                       # the USB symbol
    s.rect(66, 108, 97, 4, RED)
    s.polygon([(162, 100), (162, 121), (183, 110.5)], RED)
    s.polygon([(86, 108), (104, 90), (108, 90), (108, 94), (90, 112), (86, 112)], RED)
    s.polygon([(102, 108), (106, 108), (124, 126), (124, 130), (120, 130), (102, 112)], RED)
    s.rect(104, 90, 28, 4, RED)
    s.circle(134, 92, 6, fill=RED)
    s.rect(120, 126, 20, 4, RED)
    s.rect(138, 121, 13, 13, RED)
    s.centered(154, count, 3, WHITE)
    s.centered(196, C["T_USB_NOTE"], 1, LIGHT)
    s.centered(213, C["T_USB_SAVED"], 1, LIGHT)
    s.centered(230, C["T_USB_NEXT"], 1, GRAY)
    footer(s, C["T_FOOT_PEEK"] if view else C["T_FOOT_OFF_FMT"].replace("%d", "10"))
    return s


def dome(n, level=1.0):
    p = ORDER[n]
    return dome_color(chart_rgb(p), level), CHART[p][0] + (", dimmed" if level < 1 else "")


HOLD = "Hold the button → 3."
IDLE = "No input for 2 min → 7."
GOOD = [1.2, 1.6, 2.0, 1.1, 2.4, 3.0, 2.8, 2.2, 1.9, 3.4, 1.7, 2.1, 6.1, 2.9, 3.3, 1.8, 2.6, 3.7, 0.8, 0.6, 0.9, 1.1, 1.4, 1.9]
BAD = [9.1, 7.2, 6.0, 8.4, 5.1, 6.6, 12.0, 4.9, 8.8, 5.2, 9.9, 11.1, 7.0, 10.2, 6.4, 38.6, 7.7, 8.1, 3.1, 2.2, 2.6, 3.3, 4.0, 5.1]
calibrate_groups = [
  ("Startup", [
    ("1. Startup", splash(C, C["T_FOOT_SPLASH"]), 1.0, "Shown for 2 s. The footer appears only when there is saved progress.",
     ["Hold the button until it closes → starts over → 2.", "Patches left → 2, or 12 with no sensor.", "All 24 already measured → 13 or 14.", "No computer → 15."], OFF),
  ]),
  ("Calibrating", [
    ("2. Calibrating", patch_screen("T_CALIBRATING", YELLOW, "T_FOOT_HOLD", 0), 1.0,
     "The framed patch is next. White comes first, because every other patch is measured against it.",
     [HOLD, "Press → 8, or keeps the old reading in a redo.", IDLE], OFF),
    ("3. Measuring", patch_screen("T_MEASURING", YELLOW, "T_FOOT_KEEP", 8), 1.0,
     "While you hold the button. The measurement stays empty until it is ready.",
     ["Steady for 2 s → 4, 10 or 11.", "Outside light → 9. No sensor → 12.", "Release → too early → 8."], OFF),
    ("4. Measured: still holding", patch_screen("T_MEASURED", GREEN, "T_FOOT_FINISH", 12, read=ORDER[12]), 1.0,
     "Green means let go. The color stays live for as long as you hold.", ["Release → it counts → 5 or 6.", "Tip moves → 3."], OFF),
    ("5. Measured", patch_screen("T_MEASURED", GREEN, "T_FOOT_NEXT", 14, read=ORDER[14], counted=True), 1.0,
     "The patch's color beside your reading, which isn't fully corrected yet.",
     ["Press the button → next patch → 2.", "Hold → measures it again → 3.", IDLE], dome(14)),
    ("6. Measured: all 24", patch_screen("T_MEASURED", GREEN, "T_FOOT_RESULTS", 23, read=ORDER[23], counted=True), 1.0,
     "After the last patch, and after redoing one.",
     ["Press the button → results → 13 or 14.", "Hold → measures it again → 3.", IDLE], dome(23)),
    ("7. Idle", patch_screen("T_MEASURED", GREEN, "T_FOOT_WAKE", 20, read=ORDER[20], counted=True), DIM,
     "Dims after 2 min without input. The dome dims too, if it was on.", ["The first press only wakes it → the same screen."], dome(20, 0.35)),
  ]),
  ("Failed", [
    ("8. Too early", patch_screen("T_FAILED", RED, "T_ERR_EARLY", 10), 1.0,
     "The button was let go before the title turned green, or only pressed.", [HOLD, IDLE], OFF),
    ("9. Too bright", patch_screen("T_FAILED", RED, "T_ERR_BRIGHT", 19), 1.0,
     "Sunlight or a lamp is swamping the sensor.", ["Block the light while holding → 3.", "Released: hold the button → 3.", IDLE], OFF),
    ("10. Wrong patch", patch_screen("T_FAILED", RED, "T_ERR_PATCH", 16, read=ORDER[9]), 1.0,
     "It fits another patch better, or the tip is off the chart. A gray no darker than the last one says Wrong gray, and both are redone.",
     [HOLD, "A color, and it was the right patch: press → counts it and moves on.", IDLE], OFF),
    ("11. Wrong White", patch_screen("T_FAILED", RED, "T_ERR_WHITE", 0), 1.0,
     "The next gray doesn't fit, so White was measured on the wrong patch. It goes back to White by itself.", [HOLD, IDLE], OFF),
    ("12. Sensor not found", patch_screen("T_FAILED", RED, "T_ERR_SENSOR", 17), 1.0,
     "The sensor isn't responding. It retries every 2 s, and no other patch is lost.",
     ["Check the sensor wiring.", "Sensor responds → 2.", "In a redo: press → keeps the old reading.", IDLE], OFF),
  ]),
  ("Results", [
    ("13. Calibrated", results(GOOD), 1.0,
     "The finish: the results have already printed. Each bar is how far off a patch is when predicted from the other 23. After a redo, the frame moves on to the next worst.",
     ["Done: copy them from the Serial Monitor.", "Press or hold → redo the framed patch → 2.", IDLE], (dome_color(chart_rgb(12)), "Blue, the worst patch")),
    ("14. Failed", results(BAD), 1.0,
     "A patch is over dE 15, so one was probably mismeasured. The suspect is the worst one you haven't redone yet.",
     ["Press or hold → redo the framed patch → 2.", IDLE], (dome_color(chart_rgb(15)), "Yellow, the suspect")),
  ]),
  ("Disconnected (no computer)", [
    ("15. Disconnected", disconnected(14), DIM,
     "Dim. From any screen, as soon as the computer is unplugged. Counts down, then the screen turns off.",
     ["Plug into a computer → continues where it was.", "After 10 s → 17.", "Hold the button → 16."], OFF),
    ("16. Disconnected: view", disconnected(14, view=True), DIM, "Dim. While you hold the button.",
     ["Release → 17.", "Plug into a computer → continues where it was."], OFF),
    ("17. Disconnected: display off", off(), 1.0, "It still uses the battery, so switch it off if you can't connect it soon.",
     ["Hold the button → 16.", "Plug into a computer → continues where it was."], OFF),
  ]),
]

CW, CH, SC = 360, 640, 1.25
cols = 4
GH = 46   # group heading height
W = cols * CW + 40


def draw_card(el, cx, cy, title, scr, bright, note, actions, dome=None):
    el.append(f'<rect x="{cx}" y="{cy}" width="{CW - 16}" height="{CH - 16}" rx="10" fill="#fff" stroke="#d4d4cc"/>')
    el.append(f'<text x="{cx + 14}" y="{cy + 28}" font-size="16" font-weight="bold" font-family="Segoe UI, Arial" '
              f'fill="#222">{title}</text>')
    sx, sy = cx + (CW - 16 - 240 * SC) / 2, cy + 42
    el.append(f'<rect x="{sx - 6}" y="{sy - 6}" width="{240 * SC + 12}" height="{320 * SC + 12}" rx="6" fill="#1b1b1b"/>')
    el.append(f'<g transform="translate({sx},{sy}) scale({SC})">{scr.svg()}'
              + (f'<rect width="240" height="320" fill="#000" fill-opacity="{1 - bright:.2f}"/>' if bright < 1 else "")
              + '</g>')
    ty = sy + 320 * SC + 26
    dim = bright < 1
    glue = lambda t: t.replace(" →", " →").replace("→ ", "→ ")   # keep arrows with their targets
    words, line, lines = glue(note).split(" "), "", []
    for w in words:
        if len(line) + len(w) + 1 > (45 if dim and not lines else 50): lines.append(line); line = w
        else: line = (line + " " + w).strip()
    lines.append(line)
    for i, l in enumerate(lines):
        el.append(f'<text x="{cx + 14}" y="{ty + i * 17}" font-size="13" font-family="Segoe UI, Arial" '
                  f'fill="{"#b26a00" if dim else "#555"}" font-weight="{"bold" if i == 0 and dim else "normal"}">{l.replace("&", "&amp;")}</text>')
    ay = ty + len(lines) * 17 + 8
    for a in actions:
        words, line, alines = glue(a).split(" "), "", []
        for w in words:
            if len(line) + len(w) + 1 > 48: alines.append(line); line = w
            else: line = (line + " " + w).strip()
        alines.append(line)
        for i, l in enumerate(alines):
            el.append(f'<text x="{cx + 14 + (0 if i == 0 else 12)}" y="{ay}" font-size="13" font-family="Segoe UI, Arial" '
                      f'fill="#1b5e20">{("▸ " if i == 0 else "") + l.replace("&", "&amp;")}</text>')
            ay += 17
    if dome:
        el.append(f'<circle cx="{cx + 27}" cy="{cy + CH - 42}" r="11" fill="{dome[0]}" stroke="#8c8c84" stroke-width="1.5"/>')
        el.append(f'<text x="{cx + 46}" y="{cy + CH - 37}" font-size="13" font-family="Segoe UI, Arial" fill="#555">Dome: {dome[1]}</text>')


def write_sheet(name, title, subtitle, groups):
    H = 96 + sum(GH + ((len(g[1]) + cols - 1) // cols) * CH for g in groups) + 20
    el = [f'<rect width="{W}" height="{H}" fill="#f4f4f0"/>',
          f'<text x="24" y="44" font-size="28" font-weight="bold" font-family="Segoe UI, Arial" fill="#222">'
          f'{title}</text>',
          f'<text x="{W - 24}" y="44" font-size="15" text-anchor="end" font-family="Segoe UI, Arial" fill="#777">Designed by Theo Lee</text>',
          f'<text x="24" y="72" font-size="15" font-family="Segoe UI, Arial" fill="#555">{subtitle}</text>']
    y = 96
    for group, cards in groups:
        el.append(f'<text x="24" y="{y + 30}" font-size="20" font-weight="bold" font-family="Segoe UI, Arial" fill="#333">{group}</text>')
        el.append(f'<rect x="24" y="{y + 38}" width="{W - 48}" height="1" fill="#cfcfc6"/>')
        y += GH
        for k, card in enumerate(cards):
            draw_card(el, 20 + (k % cols) * CW, y + (k // cols) * CH, *card)
        y += ((len(cards) + cols - 1) // cols) * CH
    path = os.path.join(OUT, name)
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">\n' + "\n".join(el) + "\n</svg>\n")
    print("wrote", os.path.normpath(path), f"{W}x{H}")


if __name__ == "__main__":
    write_sheet("screens.svg", "iDropper: every screen",
                "Grouped by mode; the numbers in the notes point to the screen that comes next. Dimmed screens are drawn darker. "
                "Turning the power switch OFF always shuts it down.", groups)
    write_sheet("calibrate-screens.svg", "iDropper calibration: every screen",
                "Grouped by step; the numbers in the notes point to the screen that comes next. Keep the computer connected throughout.",
                calibrate_groups)
    print("examples:", ", ".join(c["name"] for c in (TEAL, RED_SCAN, PURPLE, YELLOW_SCAN, SKY, BROWN)))
