# iDropper firmware: states

How the main firmware behaves: its states, every screen, and the reasoning behind the compromises. Every screen is
drawn on the [screen sheet](../../docs/screens.png), grouped and numbered as in the [table](#screens) below. All
on-screen text lives in [`ui_text.h`](ui_text.h).

**Terms:** the **power switch** is the rocker, the **button** is the round push button, and the **tip** is the
sensor end. Every screen after startup has the same layout: a header with the screen name and battery, and a footer that says what
the button does.

**Two things the firmware can't sense directly:**

- **The power switch.** Turning it on is simply a startup.
- **USB power.** USB is detected only on a **computer**, through a software check of the USB link, because no spare pin
  can sense the supply. A wall charger or power bank charges the battery without the charging screens.

## State diagram

The diagram uses the screen names. The firmware's own names, printed on Serial, differ for a few: SAVED is `SHOW`, VIEW
is `PEEK`, ASLEEP is `NAP`, LOW_BATTERY's sleep (LOW_ASLEEP) is `LOW_SLEEP`, and IDLE is `SHOW`, dimmed.

```mermaid
stateDiagram-v2
    [*] --> STARTUP
    STARTUP --> CHARGING: computer USB connected
    STARTUP --> LOW_BATTERY: below 3.50 V
    STARTUP --> SAVED: otherwise

    SAVED --> LIVE: button pressed
    LIVE --> SAVED: button released -> color stored
    SAVED --> IDLE: 2 min without input
    IDLE --> SAVED: press (wakes only)
    IDLE --> ASLEEP: 10 min without input
    ASLEEP --> SAVED: press (wakes only)
    ASLEEP --> LOW_BATTERY: below 3.50 V

    SAVED --> CHARGING: computer USB
    LIVE --> CHARGING: computer USB (current reading stored)
    IDLE --> CHARGING: computer USB
    LOW_BATTERY --> CHARGING: computer USB
    CHARGING --> VIEW: button held
    VIEW --> CHARGING: button released
    CHARGING --> SAVED: USB disconnected

    SAVED --> LOW_BATTERY: below 3.50 V for 5 s
    IDLE --> LOW_BATTERY: below 3.50 V for 5 s
    VIEW --> SAVED: USB disconnected
    LIVE --> LOW_BATTERY: below 3.50 V for 5 s (reading stored)
    LOW_BATTERY --> LOW_VIEW: button held
    LOW_VIEW --> LOW_ASLEEP: button released
    LOW_VIEW --> CHARGING: computer USB
    LOW_BATTERY --> LOW_ASLEEP: 10 s
    LOW_ASLEEP --> LOW_VIEW: button held (a quick tap shows LOW_BATTERY again)
    LOW_ASLEEP --> STARTUP: charging detected (above 3.70 V, or +0.10 V after 60 s settled) -> restart
```

## Screens

| # | Screen | Brightness, Jewel | Button | Leaves when |
|---|---|---|---|---|
| **Startup** | | | | |
| 1 | Startup | full, off | – | after 2 s |
| **Color** | | | | |
| 2 | Saved color | full, saved color (Jewel shows the shade at a visible brightness: 35% for black up to 100% for white) | hold → Live | hold, idle, USB, low battery |
| 3 | Live | full, live color | release → store, Saved | release, USB, low battery |
| 4 | Live: overexposed | full, live color; yellow warning above the spectrum | release → store, Saved | release |
| 5 | Live: no surface | full, live color; yellow warning above the spectrum | release → store, Saved | release |
| 6 | Idle | dimmed, dimmed | first press only wakes | press; 10 min → 7 |
| 7 | Asleep (10 min without input) | off, off; light sleep | press wakes to the same screen, nothing else | press; battery below 3.50 V → Low battery |
| 8 | Saved, no sensor | full, saved color | measuring unavailable | sensor responds (retried automatically) |
| **Charging (computer USB)** | | | | |
| 9 | Charging | dim (~18%), off; live 10 s countdown, then display off | hold → View | USB disconnected |
| 10 | Charging, display off | off, off | hold → View | USB disconnected |
| 11 | Charging view | dim, red → green by % | release → display off | release, USB disconnected |
| 12 | Charged (≥ 4.15 V) | dim, red → green by % | release → display off | release, USB disconnected |
| **Low battery** | | | | |
| 13 | Low battery | dim, off; live 10 s countdown | hold → Low battery view | USB → Charging; 10 s → 15 |
| 14 | Low battery view | dim, off | release → display off (15) | release; USB → Charging |
| 15 | Low battery, asleep | off, off; light sleep | hold → 14 (quick tap → 13) | voltage rising → restart |
| – | Power switch OFF / battery dead | – | – | power switch ON → Startup |

## Robustness

- The calibration is compiled in, so it can't be lost, corrupted or missing at startup. Without a `calibration.h` the
  firmware doesn't compile.
- The last color is saved as reflectance, and its name and numbers are worked out again at startup. If the saved copy is
  missing or corrupt, as on the first startup, the screen shows white until the first reading.
- If the processor resets in the middle of a sensor read, the I2C bus is cleared before the sensor restarts.
- The button is sampled every 5 ms: 30 ms held = press, 50 ms released = release (no bounce).
- The battery reading is smoothed, and "low" must last 5 s, so a load spike can't trigger it.
- A button held from a previous screen never starts a measurement on the next one.
- Every press takes at least one reading, even a tap shorter than one measurement (~0.3 s).
- If the sensor stops mid-scan, the last good reading is saved, so the screen and the stored color agree.
- Sleep (Asleep and Low battery asleep) wakes on the button itself, so even a short tap is caught; the
  battery is checked every 2 s.
- Live warnings (too bright, no surface) appear in yellow above the spectrum; the footer keeps saying
  "Release to save this color".
- Static screens pause 5 ms per loop instead of spinning; live updates redraw only what changed (no flicker).
- Countdowns are live: the charging and low-battery footers ("Off in N s. ...") tick down every second, and a press on
  the low-battery screen restarts it.

## Compromises (no hardware changes)

- **Charging is only recognized on a computer's USB port** (see above). A computer that goes to sleep stops the
  USB link, so the device leaves the charging screens (charging itself continues).
- **The device can't tell whether the power switch is ON while on USB.** With the switch OFF the battery is
  disconnected and not charging, but the charger's output still reads like a battery. So the charging screens
  state it plainly: charging requires the power switch ON; if it is OFF, the battery is not charging.
- **The charge percentage is approximate.** Voltage reads high while charging, and the XIAO doesn't report
  "charge complete".
- **The device can't be used while connected to a computer.** For firmware work, set
  `USB_MEANS_CHARGING = false` near the top of `idropper.ino`.
- **0% = 3.50 V**, the Jewel's minimum supply. A reserve remains before the battery's protection cuts off.
  The battery icon turns red at 3.65 V.
- **A power switch left ON** goes to sleep after 10 min without input (a few mA instead of ~100 mA), so the
  battery lasts days. Computer USB connected during that sleep is noticed after the next press; charging itself
  is hardware and continues regardless.
- **Asleep is not off.** A few mA still flow (the Jewel's idle current, the display board), so turn the power
  switch OFF if charging isn't possible soon.
