# Build guide

How to print, wire, calibrate and flash an iDropper. Gather everything on the
[bill of materials](bom.md) first; it also lists the tools.

1. [Print the case](#1-print-the-case)
2. [Wire it](#2-wire-it)
3. [Run the self-test](#3-run-the-self-test)
4. [Close the case](#4-close-the-case)
5. [Calibrate](#5-calibrate)
6. [Install the main firmware](#6-install-the-main-firmware)

## 1. Print the case

Print `lid`, `bottom` and `dome` from [`hardware/stl`](../hardware/stl). They are already in print orientation.

| Setting | Value |
|---|---|
| Material | PLA: any color for the shell, white for the dome so that it diffuses |
| Walls and infill | 3 walls, 15% infill |
| Supports | Tree, touching the bed only |
| Printer used | Bambu Lab H2D, textured PEI plate |

If parts fit too tightly or loosely on your printer, change `fit` and `self_tap_d` in
[`params.scad`](../hardware/params.scad) and export again. The command is at the top of
[`idropper.scad`](../hardware/idropper.scad).

> [!NOTE]
> The current `bottom.stl` has a revised stripboard pocket, with four separate snap walls, that hasn't been
> test-printed. The unit in the photos uses the previous version, with one pocket wall cut away to fit the
> board. If the new pocket is too tight, do the same.

## 2. Wire it

Follow the [wiring sheet](wiring.svg). It shows every pin, wire color and stripboard hole, part by part, and
gives the assembly order.

[![Wiring sheet: each part's pins, wire colors and destinations](wiring.png)](wiring.svg)

Cut a 5 × 10-hole piece of stripboard and file its edges until it fits the pocket (26.3 × 13.9 mm).

> [!WARNING]
> Solder the battery last, one lead at a time. Its side of the power switch is live even when the switch is off.

Start with the small parts, before any wires:

<table>
  <tr>
    <td><img src="../images/stripboard-parts.jpg" width="250" alt="Stripboard from the side, with two standing resistors and a small capacitor"></td>
    <td><img src="../images/jewel-capacitor.jpg" width="250" alt="Capacitor lying on the back of the Jewel, soldered to GND and 5V DC Power"></td>
    <td><img src="../images/jewel-resistor.jpg" width="250" alt="Resistor standing in the Jewel's Data Input hole, beside the capacitor"></td>
  </tr>
  <tr>
    <td>Stripboard: R2 and R3 stand up, with C2 beside them</td>
    <td>Jewel: C1 lies flat, with its stripe on the GND side</td>
    <td>Jewel: R1 stands in Data Input, with its top lead left long</td>
  </tr>
</table>

Then add the wires and fit everything into the case:

<table>
  <tr>
    <td><img src="../images/stripboard.jpg" width="190" alt="Stripboard with its parts and wires"></td>
    <td><img src="../images/sensor-nose.jpg" width="190" alt="Sensor board seated behind the tip"></td>
    <td><img src="../images/button-rocker.jpg" width="190" alt="Button and power switch in the lid"></td>
    <td><img src="../images/screen-pins.jpg" width="190" alt="Screen header with its wires"></td>
  </tr>
  <tr>
    <td>Stripboard: power buses and battery divider</td>
    <td>Sensor behind the tip</td>
    <td>Button and power switch in the lid</td>
    <td>Screen header: BL to SCL go to D1–D6 in order</td>
  </tr>
  <tr>
    <td><img src="../images/jewel-back.jpg" width="190" alt="Back of the NeoPixel Jewel with its capacitor"></td>
    <td><img src="../images/xiao-back.jpg" width="190" alt="Back of the XIAO in its cradle"></td>
    <td><img src="../images/battery-dome.jpg" width="190" alt="Battery and dome in place"></td>
    <td><img src="../images/inside-overview.jpg" width="190" alt="Both halves open with all parts installed"></td>
  </tr>
  <tr>
    <td>Jewel, with the 1000 µF capacitor flat on its back</td>
    <td>XIAO in its cradle, with the BAT+ pad wired</td>
    <td>Battery snapped in, dome in its slot</td>
    <td>Everything in place, ready to close</td>
  </tr>
</table>

## 3. Run the self-test

Test before closing the case, while every joint is still within reach.

**Set up the tools once.** Use the Arduino IDE or `arduino-cli` with:

- the **esp32** board package, version 3.x, and the board **XIAO_ESP32S3** (leave *USB CDC On Boot* at its
  default, *Enabled*)
- three libraries from the Library Manager: **Adafruit ST7735 and ST7789 Library**, **Adafruit AS7343** and
  **Adafruit NeoPixel**

**Upload [`firmware/selftest`](../firmware/selftest):**

```shell
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 firmware/selftest
arduino-cli upload --fqbn esp32:esp32:XIAO_ESP32S3 -p <port> firmware/selftest
```

**What a pass looks like:**

1. The screen fills with red, green, blue, then white.
2. The backlight goes dark three times.
3. The Jewel shows red, green, blue, then white.
4. A dashboard reports the sensor as OK, with live counts, button presses and battery voltage. Hold white paper
   against the tip and the counts rise. Take it away and they fall.

## 4. Close the case

Seat the dome's lip in its slot, bring the halves together, and drive six M2.5 × 10 mm screws from below.

<img src="../images/underside.jpg" width="500" alt="Underside of the case: six screws and the USB-C port">

## 5. Calibrate

<img src="../images/calibration-hero.jpg" width="640" alt="iDropper lying on a ColorChecker Classic, showing the calibration sketch's startup screen">

Calibration measures the 24 patches of a ColorChecker Classic, whose true colors are published, and works out
how to correct this unit's readings. Do it with the case closed. The README explains
[how it works](../README.md#calibration).

> [!IMPORTANT]
> Every unit needs its own calibration. Sensors, LEDs and printed tips all vary, so another unit's file gives
> wrong colors. The main firmware won't compile without one.

Use the **full-size** chart, made in November 2014 or later. The tip is 20.2 mm across and has to sit entirely
inside one patch, which rules out the Mini and Nano. Keep the chart clean and out of direct sun.

1. Upload [`firmware/calibrate`](../firmware/calibrate) the same way as the self-test. **Keep the computer connected
   until you finish:** it powers the session and receives the results. If it comes unplugged, calibration pauses and
   continues once it is back.
2. Lay the chart on a table with **Dark Skin** at the top left and **White** at the bottom left.
3. The screen frames the next patch, starting with White. Rest the tip flat inside it, pointing straight down, then
   **hold** the button. Keep still until the title turns green, about 2 seconds (up to 6 on White), and let go. The dome
   lights up in the patch's color.
4. Compare the two halves of the color on the screen. The reading isn't fully corrected yet, so expect a similar color,
   not an exact match. To measure it again, hold the button again, as often as you like. When it looks right, **press**
   the button for the next patch.
5. After the last patch, press once more for the results. **CALIBRATED** means it worked. If it says **FAILED**, press
   the button to redo the suspect. If it still fails after that, it moves on to the next one.
6. Open the Serial Monitor at 115200 baud. The results have already printed. Save everything between the two dashed
   lines of the last printout as `firmware/idropper/calibration.h`.

You can stop there. To improve the results, press the button to redo the worst patch, for as long as it helps. Each new
set prints too, so use the last one.

If the dome stays off when you let go, the reading didn't count, and the bottom of the screen says why. **Wrong White**
means that White was measured on another patch, which only shows on the next one, so the sketch goes back to White.

Progress is saved after every patch, so a reset or a loose cable doesn't lose it. To start over, hold the button during
the startup screen until it closes. The [calibration screen sheet](calibrate-screens.png) shows every screen, and the
[calibration states](calibrate-states.md) explain how it behaves.

**When to repeat it:** after replacing the sensor or opening the case, or when the white patch no longer reads close to
L\* 95. Hold the button during the startup screen, or it shows the previous session's results.

## 6. Install the main firmware

With `calibration.h` in place, upload [`firmware/idropper`](../firmware/idropper):

```shell
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 firmware/idropper
arduino-cli upload --fqbn esp32:esp32:XIAO_ESP32S3 -p <port> firmware/idropper
```

Turn the power switch on and unplug USB. While connected to a computer, iDropper shows its charging screen and
doesn't measure. Check a few patches against the chart, and it's ready to use.
