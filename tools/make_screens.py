"""Renders every screen the iDropper firmware can show, as one SVG sheet (docs/screens.svg).

Mirrors the drawing code in idropper.ino (same coordinates, text sizes, wrapping and
colors) with a monospace stand-in for the Adafruit GFX 6x8 font, and runs the
same color math as color_math.h, so the example color and its name are real.

Usage: python -I tools/make_screens.py   (or pass: colornames.csv out.svg)
"""
import csv
import math
import sys


# All screen text comes from the firmware's ui_text.h, so the renders can't drift from it.
import os
import re
HERE = os.path.dirname(os.path.abspath(__file__))
csv_path, out = (sys.argv[1:3] if len(sys.argv) >= 3 else
                 (os.path.join(HERE, "colornames.csv"), os.path.join(HERE, "..", "docs", "screens.svg")))
T = {}
with open(os.path.join(HERE, "..", "firmware", "idropper", "ui_text.h"), encoding="utf-8") as fh:
    for m in re.finditer(r'#define\s+(T_\w+)\s+"((?:[^"\\]|\\.)*)"', fh.read()):
        T[m.group(1)] = m.group(2).replace('\\"', '"')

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
with open(csv_path, encoding="utf-8", newline="") as fh:
    for row in csv.DictReader(fh):
        NAMES.append((row["name"], hex_to_lab(row["hex"])))


def color_of(refl):
    X, Y, Z = refl_to_xyz(refl[:11])
    rgb = xyz_to_srgb(X, Y, Z)
    L, a, b = xyz_to_lab(X, Y, Z)
    name, lab = min(NAMES, key=lambda n: (n[1][0] - L) ** 2 + (n[1][1] - a) ** 2 + (n[1][2] - b) ** 2)
    dE = math.dist(lab, (L, a, b))
    return dict(refl=refl, rgb=rgb, L=L, a=a, b=b, name=name, dE=dE)


# example scans: a teal object and the white calibration card
TEAL = color_of([0.10, 0.12, 0.20, 0.38, 0.55, 0.47, 0.44, 0.17, 0.08, 0.07, 0.12, 0.30])
WHITE_CARD = color_of([1.0] * 12)
assert WHITE_CARD["rgb"] == (255, 255, 255), WHITE_CARD["rgb"]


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
         4.08, 4.11, 4.15, 4.20]
    if v <= V[0]: return 0
    if v >= V[-1]: return 100
    for i in range(1, 21):
        if v < V[i]: return round(5 * (i - 1) + 5 * (v - V[i - 1]) / (V[i] - V[i - 1]))


# ---------------- a tiny GFX-like canvas ----------------
WHITE, BLACK, RED, GREEN, YELLOW = "#ffffff", "#000000", "#ff0000", "#00ff00", "#ffff00"
GREY, LIGHT, LINE, FOOT_BG = "#848284", "#c6c3c6", "#393c39", "#101410"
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
                cut = rest.rfind(" ", 0, per + 1)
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
    return "#%02x%02x00" % (255 * (100 - pct) // 100, 255 * pct // 100)


def header(s, label, color, v):
    pct, warn = pct_of(v), v < 3.65
    s.text(12, 7, label, 2, color)
    s.right(196, 10, f"{pct}%", 1, RED if warn else LIGHT)
    s.frame(202, 8, 24, 12, LIGHT)
    s.rect(226, 11, 2, 6, LIGHT)
    s.rect(204, 10, 20 * pct // 100, 8, RED if warn else lerp_rg(pct))
    s.rect(12, 28, 216, 1, LINE)


def footer(s, t, color=LIGHT):
    s.rect(0, 292, 240, 28, FOOT_BG)
    s.circle(20, 305, 6, stroke=color)
    s.circle(20, 305, 2, fill=color)
    s.text(34, 302, t, 1, color)


def spectrum(s, refl, warn=None):
    mx = max(0.01, max(refl))
    s.text(12, 226, T[warn] if warn else T["T_SPECTRUM"], 1, YELLOW if warn else GREY)
    s.right(228, 226, T["T_PEAK_FMT"].replace("%d", str(round(mx * 100))).replace("%%", "%"), 1, GREY)
    for i, (nm, lab) in enumerate(BANDS):
        h = int(38 * max(0, refl[i]) / mx)
        col = "#%02x%02x%02x" % (wavelength_rgb(nm) if i < 11 else (110, 110, 110))
        if h: s.rect(12 + i * 18 + 2, 276 - h, 14, h, col)
    s.rect(12, 277, 216, 1, LINE)
    for t in (0, 6, 9, 11):
        lab = BANDS[t][1]
        s.text(12 + t * 18 + 9 - s.width(lab, 1) // 2, 281, lab, 1, GREY)


def color_screen(c, live, v=3.94, foot=None, foot_color=LIGHT, warn=None):
    s = Screen()
    header(s, T["T_LIVE"] if live else T["T_SAVED"], RED if live else GREEN, v)
    r, g, b = c["rgb"]
    s.rect(12, 38, 216, 104, "#%02x%02x%02x" % (r, g, b), rx=8)
    s.frame(12, 38, 216, 104, LINE, rx=8)
    s.wrapped(12, 152, 216, c["name"], 2, WHITE, 2)
    s.text(12, 192, "#%02X%02X%02X" % (r, g, b), 2, WHITE)
    s.right(228, 197, T["T_MATCH_FMT"].replace("%.1f", "%.1f" % c["dE"]), 1, GREY)
    s.text(12, 212, "RGB %u %u %u" % (r, g, b), 1, LIGHT)
    s.right(228, 212, "Lab %d %d %d" % (round(c["L"]), round(c["a"]), round(c["b"])), 1, LIGHT)
    spectrum(s, c["refl"], warn)
    footer(s, foot or (T["T_FOOT_LIVE"] if live else T["T_FOOT_SAVED"]), foot_color)
    return s


def splash():
    s = Screen()
    s.centered(126, T["T_SPLASH_1"], 4, WHITE)
    for i in range(11):
        s.rect(43 + i * 14, 172, 12, 4, "#%02x%02x%02x" % wavelength_rgb(BANDS[i][0]))
    s.centered(188, T["T_SPLASH_2"], 1, GREY)
    s.right(228, 10, T["T_SPLASH_CREDIT"], 1, GREY)
    footer(s, T["T_FOOT_SPLASH"], GREY)
    return s


def step(s, y, n, title, sub):
    s.circle(24, y + 7, 10, fill=YELLOW)
    s.text(19, y, str(n), 2, BLACK)
    ny = s.wrapped(44, y, 184, title, 2, WHITE, 2)
    s.wrapped(44, ny + 1, 184, sub, 1, GREY, 2)


def calibrate(chip, color, foot, v=3.94):
    s = Screen()
    header(s, T["T_CAL_TITLE"], YELLOW, v)
    step(s, 42, 1, T["T_CAL_STEP1"], T["T_CAL_STEP1_SUB"])
    step(s, 104, 2, T["T_CAL_STEP2"], T["T_CAL_STEP2_SUB"])
    s.frame(12, 166, 216, 66, color, rx=8)
    s.text(24, 178, T[f"T_CHIP_{chip}_T"], 2, color)
    s.wrapped(24, 200, 192, T[f"T_CHIP_{chip}_S"], 1, LIGHT, 2)
    s.wrapped(12, 244, 216, T["T_CAL_NOTE"], 1, GREY, 4)
    footer(s, T[foot])
    return s


def big_battery(s, pct, fill, outline):
    s.frame(56, 52, 120, 56, outline, rx=6)
    s.frame(57, 53, 118, 54, outline, rx=5)
    s.rect(176, 68, 8, 24, outline, rx=2)
    w = 108 * max(0, min(100, pct)) // 100
    if w: s.rect(62, 58, w, 44, fill, rx=3)


def charging(v, peek):
    s = Screen()
    pct, full = pct_of(v), v >= 4.15
    header(s, T["T_CHG_FULL_TITLE"] if full else T["T_CHG_TITLE"], GREEN if full else WHITE, v)
    big_battery(s, pct, lerp_rg(pct), LIGHT)
    s.centered(124, f"{pct}%", 3, WHITE)
    y = s.wrapped(12, 166, 216, T["T_CHG_FULL_NOTE"] if full else T["T_CHG_NOTE"], 1, LIGHT, 4) + 8
    s.wrapped(12, y, 216, T["T_CHG_UNPLUG"], 1, GREY, 2)
    footer(s, T["T_FOOT_PEEK"] if peek else T["T_FOOT_OFF_FMT"].replace("%d", "10"))
    return s


def low(view=False):
    s = Screen()
    header(s, T["T_LOW_TITLE"], RED, 3.48)
    big_battery(s, 4, RED, RED)
    s.centered(124, T["T_LOW_SUB"], 2, WHITE)
    y = s.wrapped(12, 166, 216, T["T_LOW_NOTE1"], 1, LIGHT, 3) + 8
    s.wrapped(12, y, 216, T["T_LOW_NOTE2"], 1, GREY, 3)
    footer(s, T["T_FOOT_PEEK"] if view else T["T_FOOT_OFF_FMT"].replace("%d", "10"))
    return s


def off():
    s = Screen()
    s.centered(152, "(display off)", 1, "#333333")
    return s


def with_footer(s, t, color=LIGHT):
    footer(s, t, color)
    return s


# ---------------- the sheet ----------------
tr, tg, tb = TEAL["rgb"]
teal_hex = "%02X%02X%02X" % (tr, tg, tb)
DARK_OBJ = color_of([0.004, 0.005, 0.006, 0.006, 0.007, 0.008, 0.008, 0.009, 0.010, 0.010, 0.011, 0.02])
SW = "power switch"
groups = [
  ("Startup", [
    ("1. Startup", splash(), 1.0, "Shown for 2 s after you turn the " + SW + " on.",
     ["Hold the button while switching on, or during this screen → 2.",
      "First startup → 2. Connected to a computer → 17.", "Otherwise → 10."]),
  ]),
  ("Calibration", [
    ("2. Calibration: ready", calibrate("READY", LIGHT, "T_FOOT_CAL_PRESS"), 1.0, "Sets the white reference.",
     ["Tip flat on white paper, press and release → 4.", "No input for 2 min → 9."]),
    ("3. Calibration: button held", calibrate("HELD", YELLOW, "T_FOOT_CAL_RELEASE"), 1.0,
     "Measuring starts when you let go.", ["Release → 4."]),
    ("4. Calibration: measuring", calibrate("MEAS", YELLOW, "T_FOOT_CAL_WAIT"), 1.0,
     "Takes 0.3 to 3 s.", ["Keep the tip still on white."]),
    ("5. Calibration complete", calibrate("DONE", GREEN, "T_FOOT_CAL_DONE"), 1.0, "Shown for about a second.",
     ["Continues to 10, with the white as the saved color."]),
    ("6. Calibration: no white", calibrate("DARK", RED, "T_FOOT_CAL_PRESS"), 1.0, "The tip wasn't flat on something white.",
     ["Reposition, then press and release → 4."]),
    ("7. Calibration: too much light", calibrate("BRIGHT", RED, "T_FOOT_CAL_PRESS"), 1.0,
     "Sunlight or a lamp is too bright for the sensor. The previous calibration is kept.",
     ["Shade the tip, then press and release → 4."]),
    ("8. Calibration: no sensor", calibrate("NOSENSOR", RED, "T_FOOT_CAL_NONE"), 1.0,
     "The sensor isn't responding. It keeps retrying and shows \"" + T["T_CHIP_BACK_T"] + "\" when it's back.",
     ["Check the sensor wiring."]),
    ("9. Calibration: idle", with_footer(calibrate("READY", LIGHT, "T_FOOT_CAL_PRESS"), T["T_FOOT_WAKE"]), 0.45,
     "Dims after 2 min without input.", ["The first press only wakes it → 2.", "No input for 10 min → 15."]),
  ]),
  ("Color", [
    ("10. Saved color", color_screen(TEAL, False), 1.0, "The last color you measured. The dome glows the same color.",
     ["Hold the button → 11.", "No input for 2 min → 14.", "Kept when you switch off."]),
    ("11. Live", color_screen(TEAL, True), 1.0, "About 3 readings a second while you hold the button. The dome follows.",
     ["Release → color saved → 10."]),
    ("12. Live: overexposed", color_screen(WHITE_CARD, True, warn="T_WARN_BRIGHT"), 1.0,
     "Glare or a light source is swamping the reading.",
     ["Press the tip flat on the surface.", "Release → saved anyway → 10."]),
    ("13. Live: no surface", color_screen(DARK_OBJ, True, warn="T_WARN_NO_SURFACE"), 1.0,
     "Almost no light comes back: the tip is in the air, or the surface is very dark.",
     ["Touch the tip to the object.", "Release → saved anyway → 10."]),
    ("14. Idle", color_screen(TEAL, False, foot=T["T_FOOT_WAKE"]), 0.45,
     "Dims after 2 min without input, dome too.", ["The first press only wakes it → 10.", "No input for 10 min → 15."]),
    ("15. Asleep", off(), 1.0,
     "After 10 min without input the screen and dome turn off, so a " + SW + " left on lasts days.",
     ["Press → wakes to the same screen.", "Battery low → 21."]),
    ("16. Saved: no sensor", color_screen(WHITE_CARD, False, foot=T["T_FOOT_NO_SENSOR"], foot_color=RED), 1.0,
     "Shows the saved color while the sensor isn't responding. It keeps retrying.", ["Check the sensor wiring."]),
  ]),
  ("Charging (computer USB)", [
    ("17. Charging", charging(4.08, False), 0.55,
     "Dim. Charges only with the " + SW + " ON. Counts down, then the screen turns off.",
     ["After 10 s → 18.", "Hold the button → 19.", "Unplug → 10."]),
    ("18. Charging: display off", off(), 1.0, "Screen and dome off while it charges.",
     ["Hold the button → 19.", "Unplug → 10."]),
    ("19. Charging: view", charging(4.08, True), 0.55, "Dim. While you hold the button. The dome goes from red (empty) to green (full).",
     ["Release → 18."]),
    ("20. Charged", charging(4.18, True), 0.55,
     "Dim. Full, or the " + SW + " is OFF (it can't tell the two apart, so the note covers both).",
     ["Release → 18.", "Unplug → 10."]),
  ]),
  ("Low battery", [
    ("21. Low battery", low(), 0.55, "Dim. The battery is empty (3.5 V). Counts down, then the screen turns off.",
     ["After 10 s → 23.", "Hold the button → 22.", "Plug into a computer → 17.", "Other charger → restarts once charging."]),
    ("22. Low battery: view", low(view=True), 0.55, "Dim. While you hold the button.",
     ["Release → 23.", "Plug into a computer → 17."]),
    ("23. Low battery: asleep", off(), 1.0, "Screen off. It still draws a little, so switch it off if you can't charge soon.",
     ["Hold the button → 22 (a quick tap → 21).", "Charging → restarts."]),
  ]),
]

CW, CH, SC = 360, 640, 1.25
cols = 4
GH = 46   # group heading height
W = cols * CW + 40
H = 96 + sum(GH + ((len(g[1]) + cols - 1) // cols) * CH for g in groups) + 20
el = [f'<rect width="{W}" height="{H}" fill="#f4f4f0"/>',
      f'<text x="24" y="44" font-size="28" font-weight="bold" font-family="Segoe UI, Arial" fill="#222">'
      'iDropper: every screen</text>',
      f'<text x="{W - 24}" y="44" font-size="15" text-anchor="end" font-family="Segoe UI, Arial" fill="#777">Designed by Theo Lee</text>',
      f'<text x="24" y="72" font-size="15" font-family="Segoe UI, Arial" fill="#555">Grouped by mode; the numbers in the notes point to '
      'the screen that comes next. Dimmed screens are drawn darker. Turning the power switch OFF always shuts it down.</text>']


def draw_card(cx, cy, title, scr, bright, note, actions):
    el.append(f'<rect x="{cx}" y="{cy}" width="{CW - 16}" height="{CH - 16}" rx="10" fill="#fff" stroke="#d4d4cc"/>')
    el.append(f'<text x="{cx + 14}" y="{cy + 28}" font-size="16" font-weight="bold" font-family="Segoe UI, Arial" '
              f'fill="#222">{title}</text>')
    sx, sy = cx + (CW - 16 - 240 * SC) / 2, cy + 42
    el.append(f'<rect x="{sx - 6}" y="{sy - 6}" width="{240 * SC + 12}" height="{320 * SC + 12}" rx="6" fill="#1b1b1b"/>')
    el.append(f'<g transform="translate({sx},{sy}) scale({SC})">{scr.svg()}'
              + (f'<rect width="240" height="320" fill="#000" fill-opacity="{1 - bright:.2f}"/>' if bright < 1 else "")
              + '</g>')
    ty = sy + 320 * SC + 26
    dim = note.startswith("Dim")
    glue = lambda t: t.replace(" →", " →").replace("→ ", "→ ")   # keep arrows with their targets
    words, line, lines = glue(note).split(" "), "", []
    for w in words:
        if len(line) + len(w) + 1 > 50: lines.append(line); line = w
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


y = 96
for name, cards in groups:
    el.append(f'<text x="24" y="{y + 30}" font-size="20" font-weight="bold" font-family="Segoe UI, Arial" fill="#333">{name}</text>')
    el.append(f'<rect x="24" y="{y + 38}" width="{W - 48}" height="1" fill="#cfcfc6"/>')
    y += GH
    for k, card in enumerate(cards):
        draw_card(20 + (k % cols) * CW, y + (k // cols) * CH, *card)
    y += ((len(cards) + cols - 1) // cols) * CH

open(out, "w", encoding="utf-8").write(
    f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">\n' + "\n".join(el) + "\n</svg>\n")
print("wrote", out, f"{W}x{H}", "| teal example:", TEAL["rgb"], TEAL["name"], "dE %.1f" % TEAL["dE"])
