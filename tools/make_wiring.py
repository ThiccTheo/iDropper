"""Parts-only wiring drawing for iDropper. One card per part showing each pin, its wire
color and where the wire goes. Writes docs/wiring.svg; the PNG beside it is a browser
screenshot of it at full size. Take a new one after a change.

Usage: python -I tools/make_wiring.py   (or pass: out.svg)"""
import os
import sys

out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "wiring.svg")
W, H = 1500, 2132
el = []
def add(s): el.append(s)
def text(x, y, s, size=12, anchor="start", weight="normal", color="#222", italic=False):
    st = ' font-style="italic"' if italic else ""
    add(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}" fill="{color}"{st}>{s}</text>')
def rect(x0, y0, x1, y1, fill="none", stroke="#444", sw=1.2, dash=None, rx=0, op=1.0):
    d = f' stroke-dasharray="{dash}"' if dash else ""
    add(f'<rect x="{min(x0,x1):.1f}" y="{min(y0,y1):.1f}" width="{abs(x1-x0):.1f}" height="{abs(y1-y0):.1f}" rx="{rx}" '
        f'fill="{fill}" fill-opacity="{op}" stroke="{stroke}" stroke-width="{sw}"{d}/>')
def circle(cx, cy, r, fill="none", stroke="#444", sw=1.2):
    add(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{r:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')
def line(pts, color="#444", sw=1.2):
    ps = " ".join(f"{x:.1f},{y:.1f}" for x, y in pts)
    add(f'<polyline points="{ps}" fill="none" stroke="{color}" stroke-width="{sw}" stroke-linejoin="round"/>')

def rtext(x, y, s, size=12, rot=0, anchor="start", color="#222", weight="normal"):
    add(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}" fill="{color}" '
        f'transform="rotate({rot} {x:.1f} {y:.1f})">{s}</text>')
K = 8.0   # px per mm, the same for every part drawing
# wire colors in the kit
C = {"red": "#d32f2f", "black": "#1b1b1b", "white": "#ffffff", "blue": "#1e66f5", "green": "#2e9e44",
     "pink": "#f06292", "purple": "#8e44ad", "yellow": "#e0b000", "brown": "#795548", "orange": "#f08c00"}
def wire(pts, col, sw=4):
    if col == "white":
        line(pts, "#888", sw + 2)
    line(pts, C[col], sw)
def dot(x, y, col, r=4.5):
    circle(x, y, r, C[col], "#555" if col == "white" else C[col], 1)
def card(x0, y0, x1, y1, title, sub=None):
    rect(x0, y0, x1, y1, "#ffffff", "#c9c9c2", 1.2, rx=8)
    text(x0 + 14, y0 + 26, title, 15, weight="bold")
    if sub:
        text(x0 + 14, y0 + 44, sub, 11, color="#666")

add(f'<rect width="{W}" height="{H}" fill="#fbfbf8"/>')
text(30, 42, "iDropper: wiring", 26, weight="bold")
text(1470, 42, "Designed by Theo Lee", 13, anchor="end", color="#777")
line([(1390, 62), (1470, 62)], "#555", 2); line([(1390, 57), (1390, 67)], "#555", 1.5); line([(1470, 57), (1470, 67)], "#555", 1.5)
text(1382, 66, "10 mm: every part is drawn to this scale", 11, anchor="end", color="#555")
text(30, 66, "Each card shows a part's pins, wire colors and where they go. Red = VBAT (on the sensor, 3V3), black = GND. "
     "Nose = the sensor tip end; stripboard holes are numbered 1–8 from it.", 13, color="#555")

# ======================= XIAO =======================
# Every part on this sheet is drawn to one scale, K px per mm, from the datasheets and photos.
# XIAO ESP32-S3: 17.78 x 21 mm, castellated pads on a 2.54 mm pitch, first pad 2.85 mm from the top.
# Both views have USB-C down, the way it stands in the case.
card(30, 85, 740, 815, "XIAO ESP32-S3",
     "D1–D6 carry the screen in its header's order, so the wires don't cross. D0 drives the Jewel; the rest use the other edge.")
XW, XH = 17.78*K, 21*K
PCB, GOLD, SILK = "#262626", "#d4a72c", "#f2f2f2"
left = [("D7", "pink", "button"), ("D8", "yellow", "stripboard tap (sense)"), ("D9", "blue", "sensor SDA"),
        ("D10", "white", "sensor SCL"), ("3V3", "red", "sensor VIN"), ("GND", "black", "GND strip 8"),
        ("5V", None, "not connected (USB 5 V)")]
right = [("D6", "green", "screen SCL (SPI clock)"), ("D5", "white", "screen SDA (SPI data)"), ("D4", "brown", "screen RST"),
         ("D3", "pink", "screen DC"), ("D2", "purple", "screen CS"), ("D1", "yellow", "screen BL"),
         ("D0", "orange", "R1 330 Ω → Jewel DATA IN")]
def pin_y(by0, i): return by0 + (2.85 + 2.54*i)*K
def xiao_board(bx0, by0):
    rect(bx0, by0, bx0 + XW, by0 + XH, PCB, "#111", 1.5, rx=1.3*K)
    for i in range(7):
        y = pin_y(by0, i)
        for x in (bx0, bx0 + XW):
            circle(x, y, 0.75*K, GOLD, "#8d6e00", 1)                          # castellated pad on the edge
        for x in (bx0 + 1.27*K, bx0 + XW - 1.27*K):
            circle(x, y, 0.55*K, GOLD, "#8d6e00", 0.8); circle(x, y, 0.3*K, "#fbfbf8", "none", 0)   # through-hole
def pin_label(x, y, s, anchor):
    w = 7.2*len(s) + 6
    x0 = x - w if anchor == "end" else x
    rect(x0, y - 7, x0 + w, y + 7, "#ffffff", "#bbb", 0.8, rx=3)
    text(x0 + w/2, y + 4, s, 10, anchor="middle", weight="bold", color="#0d47a1")
def xiao_wires(bx0, by0, lpins, rpins, wl=100, small=False):
    fs = 10 if small else 12
    for i, (pin, col, dest) in enumerate(lpins):
        y = pin_y(by0, i)
        if col:
            wire([(bx0, y), (bx0 - wl, y)], col, 3.5)
            text(bx0 - wl - 6, y + 4, dest, fs, anchor="end", weight="bold")
        else:
            text(bx0 - 40, y + 4, dest if not small else "n/c", fs - 1, anchor="end", color="#999")
        pin_label(bx0 - 12, y, pin, "end")
    for i, (pin, col, dest) in enumerate(rpins):
        y = pin_y(by0, i)
        if col:
            wire([(bx0 + XW, y), (bx0 + XW + wl, y)], col, 3.5)
            text(bx0 + XW + wl + 6, y + 4, dest, fs, weight="bold")
        else:
            text(bx0 + XW + 40, y + 4, dest if not small else "n/c", fs - 1, color="#999")
        pin_label(bx0 + XW + 12, y, pin, "start")

# ---- front: parts side, faces the nose ----
fx0, fy0 = 385 - XW/2, 165
text(385, 150, "front: faces the nose", 11, anchor="middle", color="#777", italic=True)
xiao_wires(fx0, fy0, left, right)
xiao_board(fx0, fy0)
X = lambda mm: fx0 + mm*K
Y = lambda mm: fy0 + mm*K
rect(X(2.7), Y(3.65), X(15.05), Y(14.1), "#cfd3d8", "#8a9099", 1.2, rx=0.4*K)              # shield can
rect(X(3.4), Y(4.4), X(14.35), Y(13.35), "#eef0f2", "#c4c9cf", 0.8, rx=0.3*K)               # label on it
rtext(X(8.9), Y(8.4), "seeed studio", 11, 180, "middle", "#3c8d2f", "bold")                  # upside down: USB is down
rtext(X(8.9), Y(10.4), "XIAO ESP32S3", 8, 180, "middle", "#555")
circle(X(13.6), Y(1.72), 1.0*K, "#d9b44a", "#8d6e00", 1); circle(X(13.6), Y(1.72), 0.35*K, "#777", "none", 0)   # antenna jack
rect(X(4.57), Y(15.6), X(13.21), Y(22.53), "#b8bec6", "#6b737c", 1.2, rx=0.9*K)              # USB-C
for bxx, lab in ((2.2, "B"), (14.0, "R")):                                                    # BOOT / RESET
    rect(X(bxx), Y(19.3), X(bxx + 1.6), Y(20.7), "#e6e6e6", "#888", 0.8, rx=1)
    text(X(bxx + 0.8), Y(18.8), lab, 7, anchor="middle", color=SILK)
text(X(8.9), Y(24.4), "USB-C", 10, anchor="middle", color="#666")

# ---- back: flat side, faces the battery ----
kx0, ky0 = 385 - XW/2, 455
line([(45, 410), (725, 410)], "#ddd", 1)
text(385, 440, "back: faces the battery", 11, anchor="middle", color="#777", italic=True)
xiao_wires(kx0, ky0, right, left)
xiao_board(kx0, ky0)
X = lambda mm: kx0 + mm*K
Y = lambda mm: ky0 + mm*K
rtext(X(8.9), Y(2.9), "seeed studio", 10, 180, "middle", SILK, "bold")
rtext(X(8.9), Y(4.4), "XIAO ESP32S3", 8, 180, "middle", SILK)
for yy, sign in ((10.6, "+"), (13.0, "−")):                                                   # BAT pads
    rect(X(3.9), Y(yy - 0.5), X(5.3), Y(yy + 0.5), GOLD, "#8d6e00", 0.8, rx=2)
    text(X(3.0), Y(yy) + 4, sign, 11, anchor="middle", color=SILK, weight="bold")
text(X(4.6), Y(9.3), "BAT", 8, anchor="middle", color=SILK, weight="bold")
for (px, py, lab) in ((8.4, 14.3, "MTMS"), (11.8, 14.3, "MTCK"), (8.4, 16.3, "EN"), (11.8, 16.3, "GND"),
                      (8.4, 18.3, "MTDI"), (11.8, 18.3, "MTDO")):                              # test pads
    circle(X(px), Y(py), 0.5*K, GOLD, "#8d6e00", 0.6)
    text(X(px) - 0.8*K, Y(py) + 3, lab, 6, anchor="end", color=SILK)
rect(X(4.57), Y(15.6), X(13.21), Y(22.53), "none", "#9aa3ad", 1, dash="3 3", rx=0.9*K)       # USB-C, other side
wire([(X(4.6), Y(10.6)), (X(15.3), Y(10.6)), (X(15.3), ky0 + XH + 36), (kx0 + XW + 60, ky0 + XH + 36)], "red", 3.5)
text(kx0 + XW + 66, ky0 + XH + 40, "BAT+ pad → VBAT strip 8", 12, weight="bold", color="#b71c1c")
text(kx0 + XW + 66, ky0 + XH + 56, "BAT− unused (see the BATTERY card)", 10, color="#555")
text(45, 800, "D7–D10 run top to bottom in the order their parts sit: button (lid), stripboard, sensor (floor).", 11, color="#555")

# ======================= STRIPBOARD =======================
card(760, 85, 1470, 815, "STRIPBOARD: 3 × 8 usable holes on the 5 × 10 board, parts side",
     "Shown 2.25× the parts' scale. Border holes (shaded) stay empty at the pocket's clips. Hole 1 = nose end. No copper cuts.")
kk = 18.0
pp = 2.54*kk
sx, top = 900, 230
rows = [("", None), ("VBAT", "#ef9a9a"), ("tap", "#e0c9a6"), ("GND", "#9e9e9e"), ("", None)]
rect(sx - 0.45*kk, top - 0.5*pp - 0.6*kk, sx + 10*pp + 0.45*kk, top + 4.5*pp + 0.6*kk, "#d7b98e", "#8d6e63", 1.5, rx=3)
ry = {}
for r, (name, col) in enumerate(rows):
    y = top + r*pp
    ry[name or r] = y
    rect(sx + 3, y - 10, sx + 10*pp - 3, y + 10, col or "#e8dcc8", "none")
    text(sx - 0.45*kk - 8, y + 4, name or "border", 12 if name else 10, anchor="end",
         weight="bold" if name else "normal", color="#222" if name else "#999")
    for i in range(10):
        border = (not name) or i in (0, 9)
        circle(sx + (i + 0.5)*pp, y, 4.5, "#d8cbb5" if border else "#fff", "#b8a88e" if border else "#8d6e63")
for i in range(1, 9):
    text(sx + (i + 0.5)*pp + 10, ry["VBAT"] - 0.5*pp - 6, str(i), 11, anchor="middle", color="#2e7d32", weight="bold")
rect(sx + 0.55*pp, ry["VBAT"] - 0.5*pp, sx + 9.45*pp, ry["GND"] + 0.5*pp, stroke="#2e7d32", sw=2, dash="6 4")
Hh = lambda row, i: (sx + (i + 0.5)*pp, ry[row])
vb = {2: "switch B", 5: "Jewel POWER", 7: "screen VCC", 8: "XIAO BAT+"}
gn = {1: "sensor GND", 2: "button", 3: "battery −", 6: "Jewel GND", 7: "screen GND", 8: "XIAO GND"}
ytop = top - 0.5*pp - 0.6*kk
for i, lab in vb.items():
    x, y = Hh("VBAT", i)
    st = 14*(i % 2)
    wire([(x, y), (x, ytop - 10 - st)], "red", 3)
    dot(x, y, "red", 4)
    text(x, ytop - 15 - st, lab, 10, anchor="middle", color="#b71c1c", weight="bold")
ybot = top + 4.5*pp + 0.6*kk
for i, lab in gn.items():
    x, y = Hh("GND", i)
    st = 14*(i % 2)
    wire([(x, y), (x, ybot + 10 + st)], "black", 3)
    dot(x, y, "black", 4)
    text(x, ybot + 22 + st, lab, 10, anchor="middle", weight="bold")
x, y = Hh("tap", 8)
wire([(x, y), (x + 0.5*pp, y - 0.5*pp), (sx + 10*pp + 0.45*kk + 18, y - 0.5*pp)], "yellow", 3)
dot(x, y, "yellow", 4)
text(sx + 10*pp + 0.45*kk + 22, y - 0.5*pp + 4, "→ XIAO D8", 11, weight="bold", color="#8d6e00")
BANDS_100K = ["#795548", "#111", "#111", "#f08c00", "#795548"]   # 100 kΩ 1%: brown black black orange, brown
def ipart(row0, row1, i, label, fill, bands=None):
    (x0, y0), (x1, y1) = Hh(row0, i), Hh(row1, i)
    line([(x0, y0), (x1, y1)], "#555", 1.6)
    mx, my = (x0 + x1)/2, (y0 + y1)/2
    rect(mx - 7, my - 12, mx + 7, my + 12, fill, "#4f7f9f" if bands else "#555", rx=4)
    for j, bc in enumerate(bands or []):
        yb = my - 8.5 + j*3.6 + (2.0 if j == len(bands) - 1 else 0)   # tolerance band set apart
        rect(mx - 7, yb, mx + 7, yb + 2.2, bc, "none", 0)
    text(mx + 10, my + 4, label, 10, weight="bold", color="#333")
ipart("VBAT", "tap", 3, "R2", "#8fc1e3", BANDS_100K)
ipart("tap", "GND", 4, "R3", "#8fc1e3", BANDS_100K)
ipart("tap", "GND", 5, "C2", "#ffd21f")
text(780, 535, "R2 100k VBAT→tap · R3 100k tap→GND · C2 100 nF tap→GND. VBAT holes 1, 4 and 6 are spare.", 11, color="#555")
text(780, 553, "11 wires: 4 red, 6 black, 1 yellow. Hole 1 sits ~5 mm under the power switch's terminal tips: lay those wires flat.", 11, color="#555")

# assembly order in the stripboard card's spare space
line([(775, 580), (1455, 580)], "#ddd", 1)
text(780, 608, "ASSEMBLY ORDER", 14, weight="bold")
for j, t in enumerate([
    "1. Stripboard: solder R2, R3, C2 and all 11 wires. Its solder side faces the floor of the case, so finish it first.",
    "2. Lid: fit the button, the power switch and the screen.",
    "3. Wires: solder the sensor, screen, Jewel, button and switch, then the XIAO, one color at a time.",
    "4. Bottom: seat the parts. Sensor wires run along the floor, Jewel wires over the battery.",
    "5. No battery yet: check that VBAT and GND aren't shorted, run the self-test with the switch OFF, then unplug USB.",
    "6. Battery last, one lead at a time. Then turn the switch ON and check the battery voltage.",
]):
    text(780, 634 + j*24, t, 12, color="#333")

add('<g transform="translate(0,230)">')
# ======================= SCREEN =======================
# GMT020-02-8P back (the side you solder), 62.0 x 37.1 mm, drawn as it lies in the open lid:
# header on the right, BL at the top. Feature positions from the datasheet drawing and photos,
# given here in the board's own portrait coordinates (header at the top) and turned 90 degrees.
card(30, 605, 740, 1015, "SCREEN (GMT020-02-8P)")
sx0, sy0 = 62, 660
SX = lambda py: sx0 + (62.0 - py)*K          # portrait y (mm from the header edge) -> sheet x
SY = lambda px: sy0 + px*K                   # portrait x (mm from the BL side) -> sheet y
BLUE, SMD = "#1d4fa8", "#151515"
rect(sx0, sy0, sx0 + 62.0*K, sy0 + 37.1*K, BLUE, "#0d2f6e", 1.5, rx=0.6*K)
for (px, py) in ((4.5, 2.0), (32.6, 2.0), (4.5, 60.0), (32.6, 60.0)):                     # M2.5 holes
    circle(SX(py), SY(px), 1.6*K, "#e8e8e8", "#9aa", 1); circle(SX(py), SY(px), 1.25*K, "#fbfbf8", "none", 0)
def smd(px, py, w, h, lab=None, lab_dy=-1.6):
    rect(SX(py) - h*K/2, SY(px) - w*K/2, SX(py) + h*K/2, SY(px) + w*K/2, SMD, "#eee", 0.8, rx=1)
    if lab:
        rtext(SX(py + lab_dy), SY(px), lab, 7, 90, "middle", "#fff")
smd(4.4, 20.9, 1.6, 0.9, "R7"); smd(4.8, 24.8, 2.6, 1.4, "Q2"); smd(4.8, 29.1, 1.6, 0.9, "R6")
for j, lab in enumerate(["D1", "D2", "D3", "D4", "D5"]):
    smd(14.5 + 1.42*j, 19.4, 1.0, 1.6, lab, -2.0)
for px, lab in ((9.7, "C2"), (12.1, "R4"), (14.0, "R5"), (16.0, "R1"), (17.7, "R2"), (19.7, "R3")):
    smd(px, 27.9, 1.0, 1.6, lab, -2.0)
smd(24.2, 27.9, 3.0, 4.0, "Q1", -3.0); smd(27.9, 27.9, 1.0, 1.6, "C1", -2.0)
rtext(SX(39.5), SY(18.6), "2.0TFTSPI", 20, 90, "middle", "#fff", "bold")
rtext(SX(47.3), SY(18.6), "GMT020-02-8P", 17, 90, "middle", "#fff", "bold")
rtext(SX(53.5), SY(3.5), "VER:1.21", 12, 90, "start", "#fff", "bold")
rtext(SX(2.8), SY(7.9), "SPI", 8, 90, "middle", "#fff")
spins = [("BL", "yellow", "XIAO D1"), ("CS", "purple", "XIAO D2"), ("DC", "pink", "XIAO D3"), ("RST", "brown", "XIAO D4"),
         ("SDA", "white", "XIAO D5"), ("SCL", "green", "XIAO D6"), ("VCC", "red", "VBAT strip 7"), ("GND", "black", "GND strip 7")]
hx = SX(2.8)
for i, (n, col, dest) in enumerate(spins):
    y = SY(10.02 + 2.54*i)
    text(SX(5.2), y + 3.5, n, 9, anchor="end", color="#fff", weight="bold")     # silkscreen beside each pin
    wire([(hx, y), (628, y)], col, 3.5)
    circle(hx, y, 0.75*K, GOLD, "#8d6e00", 1); circle(hx, y, 0.35*K, "#fbfbf8", "none", 0)
    text(636, y + 4, dest, 12, weight="bold")
text(45, 1003, "Solder on this side; the glass faces the lid. Screws: 4× M2.5 × 5 into the lid bosses.", 11, color="#555")

# ======================= SENSOR =======================
# Adafruit AS7343 (6477), 25.4 x 17.78 mm, seen from the back: the side you solder (the sensor faces the tip).
# Hole and pin positions from Adafruit's board file, mirrored for the back; silkscreen from the photos.
card(760, 605, 1110, 1015, "SENSOR (AS7343)")
text(935, 650, "back: the side you solder", 11, anchor="middle", color="#777", italic=True)
ox, oy = 832, 668
SXs = lambda mm: ox + mm*K
SYs = lambda mm: oy + mm*K
rect(ox, oy, ox + 25.4*K, oy + 17.78*K, "#1e1e1e", "#111", 1.5, rx=2.0*K)
for (hx_, hy_) in ((2.54, 2.54), (22.86, 2.54), (2.54, 15.24), (22.86, 15.24)):
    circle(SXs(hx_), SYs(hy_), 1.9*K, GOLD, "#8d6e00", 1); circle(SXs(hx_), SYs(hy_), 1.25*K, "#fbfbf8", "none", 0)
text(SXs(12.7), SYs(4.0), "AS7343", 15, anchor="middle", color=SILK, weight="bold")
for yy, s_ in ((5.5, "14-Channel Multi-"), (6.8, "Spectral Sensor"), (8.3, "405, 425, 450, 475, 515nm,"),
               (9.5, "550, 555, 600, 640, 690nm,"), (10.7, "745, 855nm, Clear &amp; Flicker"), (12.1, "Default I2C addr 0x39")):
    text(SXs(12.7), SYs(yy), s_, 7, anchor="middle", color=SILK)
rtext(SXs(1.0), SYs(8.9), "STEMMA QT", 6, -90, "middle", SILK)
rtext(SXs(24.4), SYs(8.9), "STEMMA QT", 6, 90, "middle", SILK)
sen = [("VIN", "red", "XIAO 3V3"), ("GND", "black", "GND strip 1"), ("SCL", "white", "XIAO D10"), ("SDA", "blue", "XIAO D9"),
       ("GPIO", None, "n/c"), ("INT", None, "n/c")]
order = {"SDA": 0, "SCL": 1, "GND": 2, "VIN": 3}          # left to right on the back: shortest wire first
for i, (n, col, dest) in enumerate(sen):
    x = SXs(25.4 - (6.35 + 2.54*i))                       # mirrored: VIN is on the right from the back
    y = SYs(15.24)
    text(x, SYs(13.9), n, 6, anchor="middle", color=SILK, weight="bold")
    if col:
        yend = oy + 17.78*K + 22 + 16*order[n]
        wire([(x, y), (x, yend)], col, 3.5)
        text(x - 6, yend + 4, dest, 11, anchor="end", weight="bold")
    else:
        text(x, oy + 17.78*K + 14, "n/c", 9, anchor="middle", color="#999")
    circle(x, y, 0.8*K, GOLD, "#8d6e00", 1); circle(x, y, 0.4*K, "#fbfbf8", "none", 0)
text(775, 1003, "VIN, SDA and SCL run along the floor to the XIAO.", 11, color="#555")

# ======================= JEWEL =======================
# Adafruit NeoPixel Jewel 7 (2226), 22.86 mm across, seen from the back (the LEDs face the dome, so this side faces
# the nose). Pad and hole positions from Adafruit's board file, mirrored for the back.
card(1130, 605, 1470, 1015, "JEWEL (NeoPixel Jewel 7)")
text(1300, 650, "back: faces the nose", 11, anchor="middle", color="#777", italic=True)
jx, jy = 1300, 790
JX = lambda mm: jx + mm*K
JY = lambda mm: jy + mm*K
circle(jx, jy, 11.43*K, "#1e1e1e", "#111", 1.5)
for hx_ in (-9.5, 9.5):
    circle(JX(hx_), jy, 1.0*K, "#fbfbf8", "#888", 1)
pads = {"out": (2.41, -4.17), "gnd_top": (-2.32, -4.39), "gnd_side": (-4.30, 0.22), "in": (2.06, 4.08), "pwr": (-2.10, 4.17)}
# C1 lies flat below the board, leads bent up into POWER (+) and the GND beside it (stripe, −)
rect(JX(-9.0), JY(12.8), JX(1.0), JY(21.8), "#1b1b2e", "#000", 1.2, rx=4)
rect(JX(-9.0), JY(12.8), JX(-7.2), JY(21.8), "#9aa0b4", "none", 0, rx=2)
text(JX(-3.6), JY(17.0), "C1", 11, anchor="middle", color="#fff", weight="bold")
text(JX(-3.6), JY(18.7), "1000 µF", 8, anchor="middle", color="#c5cae9")
line([(JX(-6.5), JY(12.8)), (JX(-4.30), JY(0.22))], "#9e9e9e", 2.2)
line([(JX(-1.5), JY(12.8)), (JX(-2.10), JY(4.17))], "#9e9e9e", 2.2)
# spare GND -> GND strip 6
wire([(JX(-2.32), JY(-4.39)), (JX(-2.32), JY(-13.5)), (1455, JY(-13.5))], "black", 3.5)
text(1455, JY(-13.5) - 7, "spare GND → GND strip 6", 11, anchor="end", weight="bold")
# POWER -> VBAT strip 5
wire([(JX(-2.10), JY(4.17)), (JX(2.4), JY(8.2)), (JX(2.4), JY(23.6))], "red", 3.5)
text(JX(2.4) + 7, JY(23.6) + 4, "POWER → VBAT strip 5", 11, weight="bold", color="#b71c1c")
# DATA IN: R1 stands in the pad; its top lead goes to XIAO D0
wire([(JX(9.6), JY(11.6)), (JX(14.0), JY(11.6)), (JX(14.0), JY(19.0))], "orange", 3.5)
text(1455, JY(19.0) + 16, "R1 top lead → XIAO D0", 11, anchor="end", weight="bold")
for name, (u, v) in pads.items():
    circle(JX(u), JY(v), 0.9*K, GOLD, "#8d6e00", 1); circle(JX(u), JY(v), 0.45*K, "#fbfbf8", "none", 0)
# R1, 330 ohm 1% metal film (6.3 x 2.4 mm), out of DATA IN; drawn tipped over so its body and bands show
line([(JX(2.06), JY(4.08)), (JX(4.0), JY(6.0))], "#9e9e9e", 2.2)
line([(JX(8.5), JY(10.5)), (JX(9.6), JY(11.6))], "#9e9e9e", 2.2)
rcx, rcy = JX(6.25), JY(8.25)
add(f'<g transform="rotate(45 {rcx:.1f} {rcy:.1f})">')
rect(rcx - 3.15*K, rcy - 1.2*K, rcx + 3.15*K, rcy + 1.2*K, "#8fc1e3", "#4f7f9f", 1, rx=1.0*K)
for bx_r, bc in ((-1.9, "#f08c00"), (-1.1, "#f08c00"), (-0.3, "#111"), (0.5, "#111"), (1.9, "#795548")):
    rect(rcx + bx_r*K - 0.25*K, rcy - 1.2*K, rcx + bx_r*K + 0.25*K, rcy + 1.2*K, bc, "none", 0)
add('</g>')
text(JX(9.2) + 12, JY(7.4), "R1 330 Ω", 9, color="#333", weight="bold")
for (u, v, s_, anc) in ((2.41, -6.0, "DATA OUT", "middle"), (-3.5, -3.9, "GND", "end"), (-4.30, -1.5, "GND", "middle"),
                        (3.3, 4.6, "DATA IN", "start"), (-2.10, 2.5, "POWER", "middle")):
    text(JX(u), JY(v), s_, 7, anchor=anc, color=SILK, weight="bold")
text(1145, 1003, "C1 lies flat, stripe (−) on GND. R1 stands in DATA IN.", 11, color="#555")

# ======================= BUTTON / POWER SWITCH / BATTERY =======================
import math
# Button: 16 mm, seen from inside the lid. Nut 25 mm across corners, body 13 mm, lugs 6.7 mm apart (datasheet).
card(30, 1035, 500, 1395, "BUTTON (16 mm)", "Either leg works: it's just a switch.")
bcx, bcy = 265, 1205
hexpts = " ".join(f"{bcx + 12.5*K*math.cos(math.radians(30 + 60*i)):.1f},{bcy + 12.5*K*math.sin(math.radians(30 + 60*i)):.1f}" for i in range(6))
add(f'<polygon points="{hexpts}" fill="#cfcfcf" stroke="#777" stroke-width="1.5"/>')
circle(bcx, bcy, 8.0*K, "#b5b5b5", "#777", 1.2)             # M16 thread
circle(bcx, bcy, 6.5*K, "#2f6fd6", "#1d4fa8", 1.2)          # blue terminal base
for dx, col, lab, anc in ((-3.35, "pink", "XIAO D7", "end"), (3.35, "black", "GND strip 2", "start")):
    x = bcx + dx*K
    rect(x - 1.4*K, bcy - 2.0*K, x + 1.4*K, bcy + 2.0*K, "#d9d9d9", "#666", 1, rx=2)
    circle(x, bcy - 0.6*K, 0.8*K, "#eeeeee", "#666", 0.8)
    wire([(x, bcy + 1.2*K), (x, 1345), (x + (-40 if anc == "end" else 40), 1345)], col, 3.5)
    text(x + (-46 if anc == "end" else 46), 1349, lab, 12, anchor=anc, weight="bold")

# Power switch: ZF SRB22A2FBRNN, side view (datasheet): bezel 19.0 x 3.3, body 17.2 x 13.69, tabs 7.09 long, ~7 mm apart.
card(515, 1035, 985, 1395, "POWER SWITCH (SPST)", "The \"I\" (on) end faces the nose. A and B can swap: the part marks them 1 and 2.")
scx, stop = 750, 1128
text(scx - 7.0*K, stop - 14, "I", 13, anchor="middle", color="#555", weight="bold")
text(scx + 7.0*K, stop - 14, "O", 13, anchor="middle", color="#555", weight="bold")
add(f'<path d="M {scx - 8.6*K:.1f} {stop + 3.3*K:.1f} L {scx - 8.6*K:.1f} {stop:.1f} Q {scx:.1f} {stop + 1.6*K:.1f} {scx + 8.6*K:.1f} {stop - 1.0*K:.1f} '
    f'L {scx + 8.6*K:.1f} {stop + 3.3*K:.1f} Z" fill="#d32f2f" stroke="#8e0000" stroke-width="1.2"/>')   # red rocker
rect(scx - 9.5*K, stop + 2.0*K, scx + 9.5*K, stop + 3.3*K, "#222", "#000", 1.2)                       # bezel rim
rect(scx - 8.6*K, stop + 3.3*K, scx + 8.6*K, stop + (3.3 + 13.69)*K, "#2b2b2b", "#000", 1.2, rx=2)   # body
for sx_ in (-1, 1):                                                                                     # snap clips
    rect(scx + sx_*8.6*K, stop + 5.0*K, scx + sx_*9.3*K, stop + 11.0*K, "#3a3a3a", "#000", 1)
for dx, lab, dest, anc in ((-3.5, "A", "battery + (own lead)", "end"), (3.5, "B", "VBAT strip 2", "start")):
    x = scx + dx*K
    y0_ = stop + (3.3 + 13.69)*K
    rect(x - 0.4*K, y0_, x + 0.4*K, y0_ + 7.09*K, "#c0c0c0", "#666", 1)
    text(x + (-10 if anc == "end" else 10), y0_ + 20, lab, 12, anchor=anc, weight="bold", color="#555")
    wire([(x, y0_ + 7.09*K), (x, 1345), (x + (-40 if anc == "end" else 40), 1345)], "red", 3.5)
    text(x + (-46 if anc == "end" else 46), 1349, dest, 12, anchor=anc, weight="bold", color="#b71c1c")

# Battery: 503040, 5 x 30 x 42 mm (spec sheet), protection board under the tape at the lead end.
card(1000, 1035, 1470, 1395, "BATTERY (503040, 600 mAh)", "Cut and solder the leads last, one at a time, with the other one taped.")
bx_, by_ = 1110, 1096
rect(bx_, by_, bx_ + 42*K, by_ + 30*K, "#dfe3e8", "#8a939d", 1.5, rx=4)
rect(bx_, by_, bx_ + 6*K, by_ + 30*K, "#e8c547", "#b38f1e", 1, rx=3)          # tape over the protection board
text(bx_ + 24*K, by_ + 13*K, "503040", 14, anchor="middle", color="#6b737c", weight="bold")
text(bx_ + 24*K, by_ + 17*K, "3.7V 600mAh", 12, anchor="middle", color="#6b737c")
for yy, col, dest, xl in ((13.5, "red", "red → power switch A (always live)", 1030), (16.5, "black", "black → wire from GND strip 3", 1052)):
    y = by_ + yy*K
    ylab = 1372 if col == "red" else 1345
    wire([(bx_, y), (xl, y), (xl, ylab)], col, 3.5)
    text(xl + 8, ylab + 4, dest, 12, weight="bold", color="#b71c1c" if col == "red" else "#222")

# ======================= WIRE LIST =======================
ty = 1430
text(30, ty, "WIRE LIST (mm = the run inside the closed case; cut longer, as noted below)", 16, weight="bold")
rows = [
    ("Sensor", "VIN", "XIAO 3V3", "red", 70), ("Sensor", "GND", "GND strip 1", "black", 55),
    ("Sensor", "SDA", "XIAO D9", "blue", 70), ("Sensor", "SCL", "XIAO D10", "white", 70),
    ("Screen", "VCC", "VBAT strip 7", "red", 55), ("Screen", "GND", "GND strip 7", "black", 55),
    ("Screen", "SCL (SPI clock)", "XIAO D6", "green", 40), ("Screen", "SDA (SPI data)", "XIAO D5", "white", 40),
    ("Screen", "RST", "XIAO D4", "brown", 40), ("Screen", "DC", "XIAO D3", "pink", 40),
    ("Screen", "CS", "XIAO D2", "purple", 40), ("Screen", "BL", "XIAO D1", "yellow", 45),
    ("Jewel", "POWER (cap +)", "VBAT strip 5", "red", 100), ("Jewel", "GND (spare pad)", "GND strip 6", "black", 100),
    ("Jewel", "DATA IN via R1", "XIAO D0", "orange", 90), ("Button", "leg 1", "XIAO D7", "pink", 30),
    ("Button", "leg 2", "GND strip 2", "black", 20), ("Power switch", "A", "battery + (own lead)", "red", 60),
    ("Power switch", "B", "VBAT strip 2", "red", 20), ("Stripboard", "GND strip 3", "battery − lead", "black", 40),
    ("XIAO", "BAT+ pad (back)", "VBAT strip 8", "red", 25), ("XIAO", "GND pin", "GND strip 8", "black", 25),
    ("Stripboard", "tap 8", "XIAO D8", "yellow", 35),
]
cols = [30, 125, 265, 445, 560]
half = (len(rows) + 1)//2
for side in (0, 1):
    off = side*740
    for i, h in enumerate(["From", "Pin", "To", "Wire", "mm"]):
        text(cols[i] + off, ty + 30, h, 12, weight="bold")
for idx, (frm, pin, to, col, mm) in enumerate(rows):
    off = 0 if idx < half else 740
    r = idx if idx < half else idx - half
    y = ty + 52 + r*21
    text(cols[0] + off, y, frm, 12)
    text(cols[1] + off, y, pin, 12)
    text(cols[2] + off, y, to, 12)
    rect(cols[3] + off, y - 10, cols[3] + off + 34, y + 2, C[col], "#555" if col == "white" else C[col], 1)
    text(cols[3] + off + 42, y, col, 11, color="#555")
    text(cols[4] + off + 22, y, str(mm), 12, anchor="end")
ny = ty + 52 + half*21 + 20
for i, n in enumerate([
    "• Cut the wires to the lid (screen, button, power switch) about 120 mm long, so the halves can lie side by side. Add about 30 mm to the others.",
    "• All six black wires land on the stripboard's GND strip, so every ground meets there.",
    "• Every color is unique along each XIAO edge. Pink, yellow and white appear once per edge (DC/button, BL/sense, SPI data/sensor SCL).",
    "• The screen's SCL/SDA pins are SPI (clock, data), not I2C.",
    "• Sensor VIN goes to the XIAO's 3V3 pin so its I2C lines stay at 3.3 V. Leave the XIAO's 5V pin unconnected.",
    "• Battery + to switch A is live even with the switch OFF, so the battery leads go last. The switch must be ON to charge.",
    "• Route: screen wires drop straight down to the XIAO's right edge; the Jewel wire comes over the battery and goes in low, under the screen fan, to D0.",
]):
    text(30, ny + i*22, n, 12, color="#333")

add('</g>')

open(out, "w", encoding="utf-8").write(
    f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
    f'font-family="Segoe UI, Arial, sans-serif">\n' + "\n".join(el) + "\n</svg>\n")
print("wrote", out, len(el), "elements")
