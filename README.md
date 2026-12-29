# iDropper

[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
[![Arduino: ESP32 core 3.x](https://img.shields.io/badge/Arduino-ESP32%20core%203.x-00878F)](https://github.com/espressif/arduino-esp32)
[![Board: XIAO ESP32-S3](https://img.shields.io/badge/board-XIAO%20ESP32--S3-8DC21F)](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/)
[![CAD: OpenSCAD](https://img.shields.io/badge/CAD-OpenSCAD-F9D72C)](https://openscad.org/)

**A handheld spectral color picker. Touch it to a surface, and it tells you the color.**

<img src="images/hero.jpg" width="640" alt="iDropper on a desk, showing its startup screen">

A photo of a color changes with the lighting and the camera, so iDropper brings its own light. It measures how a
surface reflects 11 bands of the visible spectrum, corrects the result with its own ColorChecker calibration, and shows
the color's name, hex, RGB and CIELAB values. A dome on the end glows to match. Measuring needs no phone, computer or
network.

The project covers the whole device: electronics, a 3D-printed case, firmware and color calibration. Inside are an
AS7343 spectral sensor, a Seeed XIAO ESP32-S3 microcontroller, a 2-inch screen and a 600 mAh battery. On a ColorChecker,
its average error is [ΔE 2.5](#accuracy), close to the smallest difference people notice.

<img src="images/demo.gif" width="360" alt="Demo: with the tip on a blue-gray chair, the screen and dome change from red to blue, and the screen names the color">

*Hold the button to read live. The screen and the dome follow whatever the tip touches.*

<table>
  <tr>
    <td><img src="images/scan.jpg" height="300" alt="A measured red on the screen, with its name, hex code and spectrum, and the dome glowing red"></td>
    <td><img src="images/in-hand.jpg" height="300" alt="iDropper held in one hand like a remote"></td>
  </tr>
  <tr>
    <td>Release the button to keep the color</td>
    <td>Sized like a TV remote</td>
  </tr>
</table>

*The camera exaggerates the colors on the screen. The hex codes are the measured values.*

## Highlights

- **Spectral, not RGB.** An AS7343 sensor reads 11 visible bands from 405 to 745 nm, instead of only red, green
  and blue.
- **Calibrated and scored.** A separate sketch measures the 24 patches of a ColorChecker Classic and fits a correction
  for that unit's sensor, LED and optics. On patches left out of the fit, the average error is ΔE 2.5.
- **Unaffected by steady room light.** Each reading is taken with the LED on, then off, and subtracted.
- **32,004 named colors**, searched on the device for every reading, about three times a second.
- **Built to be held.** A 151 × 43 × 30 mm printed case, a 2-inch screen, one button and a 600 mAh battery that
  charges over USB-C.

## How it works

```mermaid
flowchart LR
    A["AS7343 sensor<br/>LED on − LED off"] --> B["Reflectance<br/>in 11 bands"]
    B --> C["XYZ<br/>CIE 1931, D65"]
    C --> D["Corrected XYZ<br/>3 × 3 matrix"]
    D --> E["sRGB, hex<br/>and CIELAB"]
    E --> F["Nearest of<br/>32,004 names"]
    G[("calibration.h")] -.-> B
    G -.-> D
```

1. **Measure.** The sensor's white LED lights the surface. Subtracting a reading with the LED off removes the room
   light.
2. **Convert to reflectance.** The calibration turns each band's raw count into the fraction of light the surface
   reflects.
3. **Compute the color.** The firmware interpolates the 11 bands into a 380–780 nm curve, lights it with standard
   daylight (D65), and weights it by the CIE 1931 color-matching functions. This is how the standard defines an
   object's color.
4. **Correct it.** A 3 × 3 matrix from the calibration removes the skew that broad sensor bands leave behind.
5. **Name it.** The result becomes sRGB and CIELAB, and the closest named color is the one with the smallest color
   difference (ΔE, CIE76).

### Calibration

The sensor's bands are 22 to 100 nm wide, so they blur sharp edges in a spectrum and shift saturated colors in a
repeatable way. The more light reaches the sensor, the larger the share that spills into every band. Units also differ
in LED brightness and filter response. The [calibration sketch](firmware/calibrate) corrects for all of it:

1. **Gray patches set the scale.** The six grays reflect a known share of every wavelength, which gives each band its
   gain. They also show how much light spills into it. The LED emits almost no violet, so the 405 nm band sees little
   but that spill, and a share of it is subtracted from the others.
2. **All 24 patches set the matrix.** A least-squares fit finds the 3 × 3 matrix that brings the measured colors
   closest to the published ones. It is weighted to minimize visible difference in CIELAB, not raw XYZ error.
3. **Leave-one-out scores it.** Each patch is predicted by a calibration fitted to the other 23, which estimates
   the error on similar colors the calibration hasn't seen.

The sketch does the math on the ESP32 and prints a finished `calibration.h`, which is compiled into the main
firmware.

<img src="images/calibration.gif" width="480" alt="Calibrating: the tip is held on the cyan patch until the title turns green, the dome lights up cyan, and the results appear">

*Hold on a patch and let go when the title turns green. After all 24, the results appear.*

### Accuracy

| ColorChecker Classic, leave-one-out | ΔE (CIE76) |
|---|--:|
| Mean of 24 patches | 2.5 |
| Worst patch (Cyan) | 5.7 |

As a rule of thumb, a ΔE of about 2 is just noticeable when two colors are side by side.

The first version of the calibration math scored 4.8 on the same readings. Most of the extra error came from
light spilling into every band, and correcting for it brought the score down to 2.5. That correction was
developed on these same patches, so expect slightly larger errors on other surfaces.

<img src="images/calibrated.jpg" width="480" alt="iDropper on a ColorChecker Classic, showing CALIBRATED, an average dE of 2.5 and one error bar per patch">

*The same score on the device, with one bar per patch.*

![The 24 ColorChecker patches, each split into its true color and iDropper's reading, with the ΔE below](docs/accuracy.svg)

*Left half: the patch's published color. Right half: iDropper's reading of it, corrected by a calibration that has never
seen that patch.*

## Using it

<img src="images/top.jpg" width="420" alt="iDropper from the tip end, showing the power switch, button and screen">

| To | Do this |
|---|---|
| Measure a color | Set the tip flat on the surface and hold the button |
| Keep it | Release the button. The color stays saved with the power off |
| Wake the screen | Press once. It dims after 2 minutes and sleeps after 10 |
| Charge | Connect USB-C with the power switch **on** |

The [screen sheet](docs/screens.png) shows every screen and what leads to it, and the [state notes](docs/states.md)
cover the behavior in full. The calibration sketch has its own [screen sheet](docs/calibrate-screens.png) and
[state notes](docs/calibrate-states.md).

## Build your own

The [build guide](docs/build.md) covers printing, wiring, testing and calibration, and the
[bill of materials](docs/bom.md) lists every part and tool.

![Cutaway of the case with the electronics inside](docs/cutaway.png)

*From the dome (left) to the tip (right): screen (navy) over the battery (gray), XIAO microcontroller (blue), button over the
stripboard (tan), power switch (red) and sensor (green).*

> [!IMPORTANT]
> Calibrating needs a full-size ColorChecker Classic, and each unit needs its own calibration. The main firmware
> won't compile without one.

## Known limitations

- **Not a lab instrument.** Eleven broad bands can't resolve fine spectral detail, so two materials that differ
  only in detail can read the same.
- **Daylight only.** Colors are computed for D65. A surface can look different under other lighting.
- **Flat, matte surfaces read best.** The chart is matte, so glossy, textured, translucent or fluorescent materials are
  less certain.
- **The ends of the spectrum are rough.** The LED emits very little at 405 nm, at 745 nm and in the near-infrared, so
  those three bars are unreliable. They barely affect the color, but strongly violet surfaces may read slightly dark.
- **No recalibration on the device.** It takes the chart, a computer and two uploads.
- **No measuring while connected to a computer.** It shows the charging screen instead. A wall charger charges it
  without that screen.
- **Sleep isn't off.** It still draws a few milliamps, so use the power switch for storage.

## Repository layout

```text
firmware/
  idropper/     main firmware
  calibrate/    ColorChecker calibration, which prints calibration.h
  selftest/     self-test for the screen, lights, sensor, button and battery
hardware/       OpenSCAD source and printable STLs
docs/           guides, parts list, wiring and screen sheets, accuracy chart
tools/          Python scripts for the color names, sheets and chart
images/         photos
```

## Credits

Designed and built by Theo Lee. Claude (AI) helped with the CAD, firmware and docs; I specified and
verified it.

iDropper builds on:

- [color-names](https://github.com/meodai/color-names) by David Aerne, under the
  [MIT License](tools/colornames-license.txt).
- The Adafruit [AS7343](https://github.com/adafruit/Adafruit_AS7343),
  [ST7735 and ST7789](https://github.com/adafruit/Adafruit-ST7735-Library),
  [GFX](https://github.com/adafruit/Adafruit-GFX-Library) and
  [NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel) libraries.
- Dan Bruton's [wavelength-to-RGB approximation](https://www.physics.sfasu.edu/astro/color/spectra.html), for the colors
  of the spectrum bars.
- Espressif's [Arduino core for the ESP32](https://github.com/espressif/arduino-esp32).
- ColorChecker reference values published by X-Rite, and average patch spectra from
  [BabelColor](https://babelcolor.com/colorchecker.htm).

## License

The firmware, CAD and documentation are under the [MIT License](LICENSE). The color-name data keeps its own MIT
license.
