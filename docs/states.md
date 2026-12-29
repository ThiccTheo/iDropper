# iDropper firmware: states

How the main firmware behaves: its states, every screen, and the reasoning behind the compromises. Every screen is
drawn on the [screen sheet](screens.png), grouped and numbered as in the [table](#screens) below. All
on-screen text lives in [`ui_text.h`](../firmware/idropper/ui_text.h).

**Terms:** the **power switch** is the rocker, the **button** is the round push button, and the **tip** is the sensor
end. Every screen after startup has the same layout: a header with the screen name and battery, and a footer that says
what the button does, what is wrong, or when the display turns off.

**Two things the firmware can't sense directly:**

- **The power switch.** Turning it on is simply a startup.
- **USB power.** USB is detected only on a **computer**, through a software check of the USB link, because no spare pin
  can sense the supply. A wall charger or power bank charges the battery without the charging screens.

## State diagram

The diagram uses the screen names. The firmware's own names, printed on Serial, differ for a few: MEASURED is `SHOW`,
MEASURING is `LIVE`, VIEW is `PEEK`, ASLEEP is `NAP`, DRAINED is `LOW_BATTERY`, DRAINED_VIEW is `LOW_VIEW`,
DRAINED_ASLEEP is `LOW_SLEEP`, and IDLE is `SHOW`, dimmed.

```mermaid
stateDiagram-v2
    [*] --> STARTUP
    STARTUP --> CHARGING: computer USB connected
    STARTUP --> DRAINED: below 3.50 V
    STARTUP --> MEASURED: otherwise

    MEASURED --> MEASURING: button pressed
    MEASURING --> MEASURED: button released, or sensor lost
    MEASURED --> IDLE: 2 min without input
    IDLE --> MEASURED: press
    IDLE --> ASLEEP: 10 min without input
    ASLEEP --> MEASURED: press
    ASLEEP --> DRAINED: below 3.50 V

    MEASURED --> CHARGING: computer USB
    MEASURING --> CHARGING: computer USB
    IDLE --> CHARGING: computer USB
    DRAINED --> CHARGING: computer USB
    CHARGING --> VIEW: held
    VIEW --> CHARGING: released
    CHARGING --> MEASURED: USB disconnected

    MEASURED --> DRAINED: below 3.50 V for 5 s
    IDLE --> DRAINED: below 3.50 V for 5 s
    VIEW --> MEASURED: USB disconnected
    MEASURING --> DRAINED: below 3.50 V for 5 s
    DRAINED --> DRAINED_VIEW: held
    DRAINED_VIEW --> DRAINED_ASLEEP: released
    DRAINED_VIEW --> CHARGING: computer USB
    DRAINED --> DRAINED_ASLEEP: 10 s
    DRAINED_ASLEEP --> DRAINED_VIEW: held
    DRAINED_ASLEEP --> STARTUP: charging
```

However MEASURING ends, the last good color of that press is saved. Presses that wake the screen do nothing else. From
DRAINED_ASLEEP, charging is recognized above 3.70 V, or by a rise of 0.10 V after 60 s of rest.

## Screens

| # | Screen | Brightness, Jewel | Button | Leaves when |
|---|---|---|---|---|
| **Startup** | | | | |
| 1 | Startup | full, off | – | after 2 s |
| **Color** | | | | |
| 2 | Measured | full, measured color (Jewel shows the shade at a visible brightness: 35% for black up to 100% for white) | hold → 3 | hold, idle, USB, drained battery |
| 3 | Measuring | full, color being measured | release → keeps the color, 2 | release, USB, drained battery; sensor lost → 8 |
| 4 | Idle | dim (~18%), measured color dimmed | first press only wakes | press; 10 min → 5 |
| 5 | Asleep (10 min without input) | off, off; light sleep | press wakes to the same screen, nothing else | press; battery below 3.50 V → 13 |
| 6 | Failed: too bright | full, last good color; the footer says what is wrong | release → keeps the color shown, 2 | a good reading → 3; otherwise as 3 |
| 7 | Failed: no surface | full, last good color; the footer says what is wrong | release → keeps the color shown, 2 | a good reading → 3; otherwise as 3 |
| 8 | Failed: no sensor | full, measured color; the footer says what is wrong | measuring unavailable | sensor responds → 2 (retried every 2 s); 2 min → 4 |
| **Charging (computer USB)** | | | | |
| 9 | Charging | dim, off; live 10 s countdown, then display off | hold → 11 | 10 s → 10; USB disconnected → 2 |
| 10 | Charging, display off | off, off | hold → 11 or 12 | USB disconnected → 2 |
| 11 | Charging view | dim, off | release → 10 | release; USB disconnected → 2 |
| 12 | Charged (from 4.15 V until below 4.10 V) | full, green; both during the countdown and while held | as 9 or 11 | as 9 or 11; below 4.10 V → 9 or 11 |
| **Drained battery** | | | | |
| 13 | Drained | dim, off; live 10 s countdown | hold → 14 | USB → Charging; 10 s → 15 |
| 14 | Drained: view | dim, off | release → display off (15) | release; USB → Charging |
| 15 | Drained: asleep | off, off; light sleep | hold → 14 | voltage rising → restart |
| – | Power switch OFF / battery drained | – | – | power switch ON → Startup |

**Brightness follows the battery.** While it needs power (charging or drained), the screen is dim and the Jewel is off.
Once it is charged, the screen is bright and the Jewel green. The gap between 4.15 V and 4.10 V keeps the extra load
from switching the two back and forth.

## Robustness

- The calibration is compiled in, so it can't be lost, corrupted or missing at startup. Without a `calibration.h` the
  firmware doesn't compile.
- The last color is saved as reflectance, and its name and numbers are worked out again at startup. If the saved copy is
  missing or corrupt, as on the first startup, the screen shows white until the first reading.
- If the processor resets in the middle of a sensor read, the I2C bus is cleared before the sensor restarts.
- The button is sampled every 5 ms: 30 ms held = press, 50 ms released = release (no bounce).
- The battery reading is smoothed, and "low" must last 5 s, so a load spike can't trigger it.
- A hold counts only on the screen where it started. If the screen changes for another reason, such as waking up, a USB
  connection or a drained battery, it does nothing more until the button is released. So a message is never cut short by
  letting go, and a button still held when the display turns off doesn't turn it back on.
- A button that stays pressed while waking from sleep blocks nothing else, such as the battery check. One held since
  before the drained battery screen keeps the processor awake until it is released, but the battery is still checked.
- Every press takes at least one reading, even a tap shorter than one measurement (~0.3 s).
- A reading that can't be used (too bright, or no surface) never replaces the color on the screen. The header says
  FAILED, the footer says why, and the last good color stays and is what gets saved. Lifting the tip before letting go
  is safe.
- If the sensor stops mid-scan, the last good reading is saved, so the screen and the stored color agree.
- Sleep (Asleep and Drained: asleep) wakes on the button itself, so even a short tap is caught; the
  battery is checked every 2 s.
- Static screens pause 5 ms per loop instead of spinning; live updates redraw only what
  changed, and draw it straight over the old, so nothing flickers.
- Countdowns are live: the charging and drained-battery footers ("Display off in N s") tick down every second.
- On the charging and drained-battery screens, the display stays on for as long as the button is held. Letting go turns
  it off, so a quick tap only shows it for a moment.

## Compromises (no hardware changes)

- **Surfaces that reflect less than 1.5% can't be saved.** They look the same as no surface at all. Ordinary black
  objects reflect about 3% or more.
- **Charging is only recognized on a computer's USB port** (see above). A computer that goes to sleep stops the
  USB link, so the device leaves the charging screens (charging itself continues).
- **The device can't tell whether the power switch is ON while on USB.** With the switch OFF the battery is
  disconnected and not charging, but the charger's output still reads like a battery. So the charging screens
  state it plainly: charging requires the power switch ON; if it is OFF, the battery is not charging.
- **The charge percentage is approximate.** Voltage reads high while charging, and the XIAO doesn't report
  "charge complete". So 100% is 4.15 V, where the screen says CHARGED, and the charger tops off the rest by itself.
- **The device can't be used while connected to a computer.** For firmware work, set
  `USB_MEANS_CHARGING = false` near the top of `idropper.ino`.
- **0% = 3.50 V**, the Jewel's minimum supply. A reserve remains before the battery's protection cuts off.
  The battery icon fades from green to red on the way down.
- **A power switch left ON** goes to sleep after 10 min without input (a few mA instead of ~100 mA), so the
  battery lasts days. Computer USB connected during that sleep is noticed after the next press; charging itself
  is hardware and continues regardless.
- **Asleep is not off.** A few mA still flow (the Jewel's idle current, the display board), so turn the power
  switch OFF if charging isn't possible soon.
