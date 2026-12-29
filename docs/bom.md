# Bill of materials

Everything for one iDropper. **In the build** is what ends up inside the device, and **Order** is what to buy. The small
capacitors and resistors include spares in case one gets damaged. The wire, screws and stripboard only come in larger packs.

| Part | Description | In the build | Order | Link |
|---|---|---|---|---|
| Spectral sensor | Adafruit AS7343 breakout (6477). 14-channel spectral sensor, 405–855 nm, with an onboard white LED. I2C. | 1 | 1 | [Adafruit](https://www.adafruit.com/product/6477) |
| Microcontroller | Seeed XIAO ESP32-S3 (113991114). USB-C, Wi-Fi/BLE, built-in LiPo charger with BAT pads on the back. 21 × 17.8 mm. | 1 | 1 | [Mouser](https://www.mouser.com/ProductDetail/713-113991114) |
| Screen | GMT020-02-8P, 2.0" TFT, 240 × 320, ST7789 over SPI. 62 × 37 mm board, four Ø2.5 mm holes, 8-pin header. | 1 | 1 | [Amazon](https://www.amazon.com/dp/B0H6VZD3LW) |
| LED ring (NeoPixel Jewel) | Adafruit NeoPixel Jewel 7 (2226). Seven 5050 RGB LEDs with built-in drivers on a 23 mm disc. Lights the dome. | 1 | 1 | [Adafruit](https://www.adafruit.com/product/2226) |
| Battery | 503040 LiPo, 3.7 V 600 mAh, with protection circuit. 5 × 30 × 42 mm. The JST plug gets cut off, [one lead at a time](build.md#2-wire-it). | 1 | 1 | [Amazon](https://www.amazon.com/dp/B0H82Z2K45) |
| Power switch | ZF SRB22A2FBRNN. On/off rocker, black body, red I/O rocker. Snaps into a 19.8 × 12.9 mm cutout. | 1 | 1 | [Digi-Key](https://www.digikey.com/en/products/detail/zf-electronics/SRB22A2FBRNN/446027) |
| Button | 16 mm momentary push button, normally open, stainless steel. M16 thread with a 25 mm nut, two terminals. | 1 | 1 | [Amazon](https://www.amazon.com/dp/B0GYJ75V7P) |
| Capacitor, 1000 µF (C1) | Rubycon 10WXA1000MEFCT810X9. 10 V electrolytic, 10 × 9 mm can. Sits flat on the LED ring's back and steadies its power. | 1 | 2 | [Mouser](https://www.mouser.com/ProductDetail/232-10WXA1000MEFCT81) |
| Capacitor, 100 nF (C2) | KEMET C320C104K5R. 50 V X7R ceramic, through-hole. Filters the battery-sense line. | 1 | 2 | [Mouser](https://www.mouser.com/ProductDetail/80-C320C104K5R) |
| Resistor, 330 Ω (R1) | TE LR1F330R. 1% metal film, through-hole. In series with the LED ring's data line. | 1 | 5 | [Mouser](https://www.mouser.com/ProductDetail/279-LR1F330R) |
| Resistor, 100 kΩ (R2, R3) | TE LR1F100K. 1% metal film, through-hole. The battery voltage divider. | 2 | 5 | [Mouser](https://www.mouser.com/ProductDetail/279-LR1F100K) |
| Stripboard | StripBoard-1, single-sided, 50 × 80 mm, 0.1" pitch. | A 5 × 10-hole piece, edges filed down to 26.3 × 13.9 mm | 1 board | [Mouser](https://www.mouser.com/ProductDetail/854-ST1) |
| Wire | BNTECHGO 30 AWG silicone wire, 11-strand tinned copper. 10 colors × 50 ft. | ~2.5 m | 1 kit | [BNTECHGO](https://bntechgo.com/bntechgo-30-gauge-silicone-wire-kit-ultra-flexible-10-colors-each-50-ft-high-temp-200-c-600v-30-awg-silicone-wire-11-strands-of-tinned-copper-wire-stranded-wire-for-model-battery/) |
| Screws | M2.5 self-tapping, Phillips pan head, black. Kit of 500 in 5, 6, 8, 10 and 12 mm. | 6× 10 mm (case), 4× 5 mm (screen) | 1 kit | [Amazon](https://www.amazon.com/dp/B0GHQWR35Z) |
| PLA | Black for the shell, white for the dome. | ~55 g | 1 spool of each color | – |
| USB-C cable | Must carry data, not charge-only. For flashing the firmware and charging. | – | 1 | – |

## Tools

- **ColorChecker Classic**, full size, for [calibration](build.md#5-calibrate). One chart can calibrate any number of
  units. The Mini and Nano won't work, because their patches are smaller than the tip. Sold by
  [B&H](https://www.bhphotovideo.com/c/product/1649331-REG/calibrite_ccc_colorchecker_classic.html), among others.
- Soldering station: iron, solder, flux, wick
- Flush cutters
- Wire strippers with a 30 AWG stranded setting
- Fine saw or scoring knife, file and dust mask, for cutting the stripboard to size
- Small Phillips screwdriver
- Multimeter, to check for shorts and the battery's polarity
- Heat-shrink tubing or electrical tape, to insulate joints and the battery leads
- 3D printer
