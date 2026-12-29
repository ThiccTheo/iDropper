# Build guide

How to print, wire, test and calibrate an iDropper, then install its firmware. Gather everything on the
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

Follow the [wiring sheet](wiring.svg). It shows every pin, wire color, wire length and stripboard hole, part by part.

[![Wiring sheet: each part's pins, wire colors and destinations](wiring.png)](wiring.svg)

> [!WARNING]
> A shorted LiPo battery can catch fire.
>
> - Connect it last, with USB unplugged. Its side of the power switch is live even when the switch is off.
> - First check at the plug which lead is **+**, with a multimeter. Don't trust the wire colors.
> - Then cut the plug off **one lead at a time**, and tape the first end before cutting the second. Cutting both at
>   once shorts the battery through the cutters.
> - Don't use a battery that is swollen, dented or punctured, and don't leave it charging unattended.

**Start with the small parts, before any wires.** Cut a 5 × 10-hole piece of stripboard with the copper strips running
along the 10-hole side. Cut through the next row of holes on each side, not between rows, or it ends up too small. File
its edges down to 26.3 × 13.9 mm, then solder the resistors and capacitors:

<table>
  <tr>
    <td><img src="../images/stripboard-parts.jpg" width="250" alt="Stripboard from the side, with two standing resistors and a small capacitor"></td>
    <td><img src="../images/jewel-capacitor.jpg" width="250" alt="Capacitor lying on the back of the Jewel, soldered to GND and 5V DC Power"></td>
    <td><img src="../images/jewel-resistor.jpg" width="250" alt="Resistor standing in the Jewel's Data Input hole, beside the capacitor"></td>
  </tr>
  <tr>
    <td>Stripboard: R2 and R3 stand up, with C2 beside them</td>
    <td>Jewel: C1 lies flat, with its stripe on the GND side</td>
    <td>Jewel: R1 stands in Data Input, with its top lead left long. Insulate that lead after soldering its wire</td>
  </tr>
</table>

**Then add the wires and fit everything into the case:**

1. Solder all 11 wires to the stripboard. In the case its solder side faces the floor, so finish it first: trim the
   joints flush and check that no two strips are bridged. One of the 11 is a short black wire in GND hole 3. The
   battery's **−** lead joins it in step 6, so tape its free end until then.
2. Fit the lid. Push the power switch in from outside, with its **I** end toward the tip, until it snaps. Put the
   button in from outside and tighten its nut inside. Set the screen face down against the lid and fasten it with M2.5
   × 5 mm screws, because longer ones go through the lid. It takes four. The unit in the photos has none at the end
   with the wires.
3. Solder the wires to the sensor, screen, Jewel, button and power switch, including the ones that go straight to the
   XIAO. Then solder the XIAO's ends. Wires go straight into the holes, without header pins.
4. Fit the bottom half: the stripboard in its pocket, the sensor behind the tip with its LED at the top, the XIAO in
   its cradle, and the Jewel and dome at the far end. Run the sensor's wires along the floor.
5. With no battery connected yet, check with the multimeter that VBAT and GND aren't shorted. The resistance climbs
   as the 1000 µF capacitor charges, and shouldn't stay near zero. Then [run the self-test](#3-run-the-self-test).
6. **Unplug USB and leave the power switch OFF.** Snap the battery in under the Jewel's wires and connect it: **−** to
   the black wire from step 1, then **+** to the power switch. If the **+** lead is too short, join a wire to it. Insulate
   each joint before starting the next. Then run the self-test again.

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
    <td>XIAO in its cradle, with the BAT+ pad wired. Keep that joint clear of BAT−</td>
    <td>Battery snapped in, dome in its slot</td>
    <td>Everything in place, ready to close</td>
  </tr>
</table>

## 3. Run the self-test

Test twice before closing the case, while every joint is still within reach: once on USB alone, with the power switch
**OFF**, and again once the battery is connected, with the switch **ON**.

**Set up the tools once.** Use the Arduino IDE or `arduino-cli` with:

- the **esp32** board package, version 3.x, and the board **XIAO_ESP32S3** (leave *USB CDC On Boot* at its
  default, *Enabled*)
- three libraries from the Library Manager: **Adafruit ST7735 and ST7789 Library**, **Adafruit AS7343** and
  **Adafruit NeoPixel**. Install the other libraries it asks for, too

If something no longer compiles, go back to the versions this was tested with: esp32 3.3.12, ST7735 and ST7789 1.12.0,
AS7343 1.1.0, NeoPixel 1.15.6, GFX 2.0.0 and BusIO 1.17.4.

**Upload [`firmware/selftest`](../firmware/selftest):**

```shell
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 firmware/selftest
arduino-cli upload --fqbn esp32:esp32:XIAO_ESP32S3 -p <port> firmware/selftest
```

**What a pass looks like:**

1. The screen fills with red, green, blue, then white.
2. The backlight goes dark three times.
3. The Jewel shows red, green, blue, then white.
4. A dashboard reports the sensor as OK, with live counts, button presses and battery voltage. Hold white paper against
   the tip and the counts rise. Take it away and they fall. With the switch OFF, the battery row shows the charger's
   output, not the battery.
5. With the battery connected and the switch ON, unplug USB. Everything keeps running, and the battery reads between
   3.5 and 4.2 V.

## 4. Close the case

Seat the dome's lip in its slot and tuck the wires clear of the XIAO's top edge. Bring the halves together so that edge
slides between the two jaws in the lid, without forcing it. Then drive six M2.5 × 10 mm screws from below.

<img src="../images/underside.jpg" width="500" alt="Underside of the case: six screw holes and the USB-C port">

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

1. Turn the power switch **ON** and upload [`firmware/calibrate`](../firmware/calibrate) the same way as the self-test.
   **Keep the computer connected until you finish:** it powers the session and receives the results. If it comes
   unplugged, calibration pauses and continues once it is back.
2. Lay the chart on a table with **Dark Skin** at the top left and **White** at the bottom left.
3. The screen frames the next patch, starting with White. Rest the tip flat inside it, pointing straight down, then
   **hold** the button. Keep still until the title turns green, about 2 seconds (up to 6 on White), and let go. The dome
   lights up in the patch's color.
4. Compare the two halves of the color on the screen. The reading isn't fully corrected yet, so expect a similar color,
   not an exact match. To measure it again, hold the button again, as often as you like. When it looks right, **press**
   the button for the next patch.
5. After the last patch, press once more for the results. **CALIBRATED** means it worked. If it says **FAILED**, one
   patch was probably measured wrong. Press the button to redo the one it names. If it still fails, it names the next
   most likely one.
6. Open the Serial Monitor at 115200 baud. The results have already printed. Save everything between the two dashed
   lines of the last printout as `firmware/idropper/calibration.h`.

You can stop there. If one patch stands out, press the button to redo it, in case the tip moved or tilted. After that,
the screen moves on to the next worst. Don't keep redoing patches just to lower the score. Each new set of results prints
too, so use the last one.

If the dome stays off when you let go, the reading didn't count, and the bottom of the screen says why. **Wrong White**
means that White was measured on another patch, which only shows on the next one, so the sketch goes back to White.

Progress is saved after every patch, so a reset or a loose cable doesn't lose it. To start over, hold the button during
the startup screen until it closes. The [calibration screen sheet](calibrate-screens.png) shows every screen, and the
[calibration states](calibrate-states.md) explain how it behaves.

**When to repeat it:** after replacing the sensor or opening the case, or when the white patch no longer reads close to
L\* 95. To start fresh, hold the button during the startup screen. Otherwise the sketch opens the previous
results.

## 6. Install the main firmware

With `calibration.h` in place, upload [`firmware/idropper`](../firmware/idropper):

```shell
arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3 firmware/idropper
arduino-cli upload --fqbn esp32:esp32:XIAO_ESP32S3 -p <port> firmware/idropper
```

Turn the power switch on and unplug USB. While connected to a computer, iDropper shows its charging screen and
doesn't measure. Check a few patches against the chart, and it's ready to use.
