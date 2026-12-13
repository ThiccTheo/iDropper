# iDropper

**A handheld spectral color picker.** Touch the tip to anything, hold the button, and it tells you
the color: name, hex, RGB, Lab and the reflectance spectrum, while the dome glows the same color.

![iDropper](images/hero.jpg)

<table>
  <tr>
    <td><img src="images/demo.gif" height="300" alt="Demo: tip on a blue panel, the screen and dome switch to blue"></td>
    <td><img src="images/scan.jpg" height="300" alt="A saved scan: Wild Chestnut, #B95D55, with its spectrum"></td>
    <td><img src="images/in-hand.jpg" height="300" alt="Held in hand, showing Coastal Surf"></td>
  </tr>
  <tr>
    <td>Hold the button: it reads live, then saves on release</td>
    <td>A saved scan: name, hex, Lab, spectrum</td>
    <td>Held like a remote</td>
  </tr>
</table>

Inside: an AS7343 spectral sensor at the tip, a XIAO ESP32-S3, a 2" 240 × 320 screen, a NeoPixel
Jewel behind a printed diffuser dome, and a 600 mAh LiPo, in a three-part printed case.

![Cutaway of the case with the parts inside](docs/render-cutaway.png)

*Cutaway, dome (left) to sensor tip (right): screen (navy) over the battery (grey), XIAO (blue),
button over the stripboard (tan), power switch (red), sensor (green).*

## How it works

**spectrum → reflectance (÷ white) → XYZ (CIE 1931, D65) → sRGB and Lab → nearest of 32,004 names**

The AS7343 has its own white LED. Each reading is taken twice, LED on and LED off, and subtracted,
so room light cancels out. Dividing by a stored reading of a white card gives the surface's
reflectance in 11 visible bands from 405 to 745 nm. The firmware interpolates that into a
380–780 nm curve, lights it with D65 daylight and weights it with the CIE 1931 color-matching
functions to get XYZ, the same way the standard defines an object's color. From XYZ it computes
sRGB and CIELAB, then searches 32,004 named colors for the closest match by ΔE (CIE76). It all runs
on the XIAO, about three readings a second.

## How close is it?

A simulation, not a measurement: the 24 ColorChecker patches, from their published spectra. Each
of the 11 bands is modeled as a bell curve as wide as its filter (22–100 nm), and the readings go
through the same math as the firmware. Mean ΔE is **6.2** (CIE76, median 5.8). Greys come out
within 2. Saturated colors are worst (blue 15.1, red and magenta 13.9) because broad bands blur
the steep edges in their spectra. Sampled at single wavelengths instead, the mean drops to 2.3, so
most of the error comes from band width, not interpolation. Sensor noise, the LED and the white
card aren't modeled.

![Simulated readings of the 24 ColorChecker patches, true color beside the iDropper's](docs/accuracy-sim.png)

*Left: each patch's true color (left half) beside the simulated reading (right half), with its
ΔE. Right: the red patch's real spectrum and what the 11 bands see of it.* Source:
[`tools/simulate_accuracy.py`](tools/simulate_accuracy.py).

## Specs

- Live readings while you hold the button; let go and the color is saved, even through power-off
- 600 mAh LiPo, charges over USB-C; dims after 2 min idle, sleeps after 10
- 151 × 43 × 30 mm, three printed parts, ten screws

## Build one

Parts and tools: **[BOM](docs/bom.md)**.

**1. Print** `lid`, `bottom` and `dome` from [`hardware/stl`](hardware/stl), already in print
orientation. I used a Bambu H2D: PLA, textured PEI, 3 walls, 15% infill, tree supports touching the
bed only. White PLA for the dome so it diffuses. If parts fit too tight or too loose on your printer,
change `fit` and `self_tap_d` in [`hardware/params.scad`](hardware/params.scad) and re-export; the
command is at the top of [`idropper.scad`](hardware/idropper.scad).

> The current `bottom.stl` has a revised stripboard pocket (four separate snap walls) that I haven't
> printed yet. My unit uses the previous bottom, where I cut one pocket wall off to get the board in.
> If the new pocket fights you, do the same. The lid is unchanged.

**2. Wire** it per the [wiring sheet](docs/wiring.svg): every pin, wire color and stripboard hole,
part by part. Cut a 5 × 10-hole piece of stripboard and file the edges until it fits its pocket
(26.3 × 13.9 mm). Solder the battery last: its side of the power switch is always live.

[![Wiring sheet (click to zoom)](docs/wiring.png)](docs/wiring.svg)

<table>
  <tr>
    <td><img src="images/stripboard.jpg" width="170" alt="Stripboard"></td>
    <td><img src="images/sensor-nose.jpg" width="170" alt="Sensor in the tip"></td>
    <td><img src="images/button-rocker.jpg" width="170" alt="Button and power switch"></td>
    <td><img src="images/screen-pins.jpg" width="170" alt="Screen header"></td>
  </tr>
  <tr>
    <td>Stripboard: power buses and battery divider</td>
    <td>Sensor behind the tip</td>
    <td>Button and power switch in the lid</td>
    <td>Screen header, BL…GND, to D1–D6 in order</td>
  </tr>
  <tr>
    <td><img src="images/jewel-back.jpg" width="170" alt="Jewel back"></td>
    <td><img src="images/xiao-back.jpg" width="170" alt="XIAO back"></td>
    <td><img src="images/battery-dome.jpg" width="170" alt="Battery and dome"></td>
    <td><img src="images/inside-overview.jpg" width="170" alt="Both halves open"></td>
  </tr>
  <tr>
    <td>Jewel with the 1000 µF cap flat on its back</td>
    <td>XIAO in its cradle, BAT+ pad wired</td>
    <td>Battery snapped in, dome in its slot</td>
    <td>Everything in place, before closing</td>
  </tr>
</table>

**3. Flash**, before closing the case, so a bad joint is still reachable. Use the Arduino IDE or
arduino-cli with the esp32 board package 3.x (board XIAO_ESP32S3; its default *USB CDC On Boot:
Enabled* is what the firmware expects) and three libraries from the Library Manager: **Adafruit
ST7735 and ST7789 Library**, **Adafruit AS7343** and **Adafruit NeoPixel**.

Flash [`firmware/test`](firmware/test) first. A passing run: the screen cycles red, green, blue and
white, the backlight blinks off three times, the Jewel cycles the same colors, then a dashboard shows
SENSOR OK, live counts, button presses and battery volts. Cover the tip and the counts drop. Then flash
[`firmware/idropper`](firmware/idropper):

```
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 firmware/idropper
arduino-cli upload  --fqbn esp32:esp32:XIAO_ESP32S3 -p <port> firmware/idropper
```

For the self-test, run the same two commands with `firmware/test`.

**4. Close it.** Seat the dome's lip in its slot, put the halves together, and drive six M2.5 × 10
screws from below.

![Underside: six screws and USB-C](images/underside.jpg)

**5. Calibrate.** Turn the power switch ON and unplug USB (on a computer it shows the charging
screen and won't measure). With no calibration stored it opens the calibration screen: put the tip
flat on white paper, then press and release.

## Using it

<img src="images/top.jpg" width="420" alt="Tip, power switch and button"><br>
*Tip, power switch and button.*

Hold the button to measure, release to save. Hold it while switching on to recalibrate. It charges
from USB-C only with the power switch ON.

Every screen and what leads to it: **[screen sheet](docs/screens.png)** (details in
[states.md](firmware/idropper/states.md)).

## Known limits

- Close, not lab grade: 11 broad bands (about ΔE 6 on average, [simulated](#how-close-is-it)), and
  every color is computed for daylight (D65).
- The charging screen only appears on a computer's USB port; a wall charger charges without it.
- It can't take readings while plugged into a computer.
- Asleep isn't off. Use the power switch.

## Repo

```
firmware/idropper/   the firmware
firmware/test/       self-test: screen, backlight, Jewel, sensor, button, battery
hardware/            OpenSCAD source (idropper.scad, params.scad) and the STLs
docs/                BOM, wiring sheet, screen sheet, cutaway render, accuracy simulation
tools/               rebuild the color-name table and both sheets (SVG; the PNGs are renders of them),
                     and run the accuracy simulation (draws its PNG directly)
images/              photos
```

## Credits

Designed and built by Theo Lee. Claude (AI) helped with the CAD, firmware and docs; I specified and
verified it.

Color names from [meodai/color-names](https://github.com/meodai/color-names) by David Aerne (MIT,
notice in [`tools/colornames-license.txt`](tools/colornames-license.txt)). Built on the Adafruit
ST7735 and ST7789, GFX, AS7343 and NeoPixel libraries and the Espressif Arduino core.

## License

MIT for my work: firmware, CAD and docs. See [LICENSE](LICENSE). The color-name data keeps its own
MIT license.
