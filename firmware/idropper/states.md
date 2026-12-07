# iDropper firmware: states

Terms: **power switch** (the rocker), **button**, **tip** (the sensor end). Every screen has the same
layout: a header with the screen name and battery, and a footer that states what the button does.
All on-screen text lives in `ui_text.h`. Every screen is drawn in [docs/screens.png](../../docs/screens.png), grouped and numbered the same way as the table below.

The firmware cannot read the power switch. Turning it on is a startup; "button held while turning the
power switch on" means "button held at startup". USB is detected only on a **computer** (a software
check of the USB link; no spare pin can sense USB power), so a wall charger or power bank charges the
battery without the device showing the charging screens.

The diagram uses the screen names. The firmware's own names (printed on Serial) differ for a few:
SAVED = SHOW, VIEW = PEEK, ASLEEP = NAP, LOW_ASLEEP = LOW_SLEEP. IDLE and CAL_IDLE are SHOW and
CALIBRATE, dimmed.

```mermaid
stateDiagram-v2
    [*] --> STARTUP
    STARTUP --> CHARGING: computer USB connected
    STARTUP --> LOW_BATTERY: below 3.50 V
    STARTUP --> CALIBRATE: no calibration stored, or button held / pressed during the startup screen
    STARTUP --> SAVED: otherwise

    CALIBRATE --> CALIBRATE: no white found / sensor missing
    CALIBRATE --> SAVED: button released -> white reference stored
    CALIBRATE --> CAL_IDLE: 2 min without input
    CAL_IDLE --> CALIBRATE: press (wakes only)

    SAVED --> LIVE: button pressed
    LIVE --> SAVED: button released -> color stored
    SAVED --> IDLE: 2 min without input
    IDLE --> SAVED: press (wakes only)
    IDLE --> ASLEEP: 10 min without input
    CAL_IDLE --> ASLEEP: 10 min without input
    ASLEEP --> SAVED: press (wakes only; back to Calibration if it was there)
    ASLEEP --> LOW_BATTERY: below 3.50 V

    SAVED --> CHARGING: computer USB
    LIVE --> CHARGING: computer USB (current reading stored)
    IDLE --> CHARGING: computer USB
    CALIBRATE --> CHARGING: computer USB
    LOW_BATTERY --> CHARGING: computer USB
    CHARGING --> VIEW: button held
    VIEW --> CHARGING: button released
    CHARGING --> SAVED: USB disconnected (CALIBRATE if never calibrated)

    SAVED --> LOW_BATTERY: below 3.50 V for 5 s
    IDLE --> LOW_BATTERY: below 3.50 V for 5 s
    CAL_IDLE --> LOW_BATTERY: below 3.50 V for 5 s
    VIEW --> SAVED: USB disconnected
    LIVE --> LOW_BATTERY: below 3.50 V for 5 s (reading stored)
    CALIBRATE --> LOW_BATTERY: below 3.50 V for 5 s
    LOW_BATTERY --> LOW_VIEW: button held
    LOW_VIEW --> LOW_ASLEEP: button released
    LOW_BATTERY --> LOW_ASLEEP: 10 s
    LOW_ASLEEP --> LOW_VIEW: button held (a quick tap shows LOW_BATTERY again)
    LOW_ASLEEP --> STARTUP: charging detected (above 3.70 V, or +0.10 V after 60 s settled) -> restart
```

| # | Screen | Brightness, Jewel | Button | Leaves when |
|---|---|---|---|---|
| **Startup** | | | | |
| 1 | Startup | full, off | held at power-on or pressed during it → Calibration | after 2 s |
| **Calibration** | | | | |
| 2 | Ready | full, off | press and release → measure white | press and release; 2 min → 9 |
| 3 | Button held | full, off | release → measure | release |
| 4 | Measuring | full, off | – | done (0.3 to 3 s) |
| 5 | Calibration complete | full, off | – | after 1.2 s → 10 |
| 6 | No white found | full, off | press and release → measure again | press and release |
| 7 | Too much light | full, off; previous calibration kept | press and release → measure again | press and release |
| 8 | Sensor not found | full, off | – | sensor responds (retried automatically) |
| 9 | Calibration idle | dimmed (~12%), off | first press only wakes | press; 10 min → 15 |
| **Color** | | | | |
| 10 | Saved color | full, saved color (Jewel shows the shade at a visible brightness: 35% for black up to 100% for white) | hold → Live | hold, idle, USB, low battery |
| 11 | Live | full, live color | release → store, Saved | release, USB, low battery |
| 12 | Live: overexposed | full, live color; yellow warning above the spectrum | release → store, Saved | release |
| 13 | Live: no surface | full, live color; yellow warning above the spectrum | release → store, Saved | release |
| 14 | Idle | dimmed, dimmed | first press only wakes | press; 10 min → 15 |
| 15 | Asleep (10 min without input) | off, off; light sleep | press wakes to the same screen, nothing else | press; battery below 3.50 V → Low battery |
| 16 | Saved, no sensor | full, saved color | measuring unavailable | sensor responds (retried automatically) |
| **Charging (computer USB)** | | | | |
| 17 | Charging | dim (~18%), off; live 10 s countdown, then display off | hold → View | USB disconnected |
| 18 | Charging, display off | off, off | hold → View | USB disconnected |
| 19 | Charging view | dim, red → green by % | release → display off | release, USB disconnected |
| 20 | Charged (≥ 4.15 V) | dim, red → green by % | release → display off | release, USB disconnected |
| **Low battery** | | | | |
| 21 | Low battery | dim, off; live 10 s countdown | hold → Low battery view | USB → Charging; 10 s → 23 |
| 22 | Low battery view | dim, off | release → display off (23) | release; USB → Charging |
| 23 | Low battery, asleep | off, off; light sleep | hold → 22 (quick tap → 21) | voltage rising → restart |
| – | Power switch OFF / battery dead | – | – | power switch ON → Startup |

## Robustness

- A corrupt stored calibration is rejected at startup (treated as "not calibrated").
- If the processor resets in the middle of a sensor read, the I2C bus is cleared before the sensor restarts.
- The button is sampled every 5 ms: 30 ms held = press, 50 ms released = release (no bounce).
- The battery reading is smoothed, and "low" must last 5 s, so a load spike can't trigger it.
- A button held from a previous screen never starts a measurement on the next one.
- Every press takes at least one reading, even a tap shorter than one measurement (~0.3 s).
- A failed calibration ("No white found", "Too much light") restores the stored sensor gain, so the previous
  calibration stays valid.
- If the sensor stops mid-scan, the last good reading is saved, so the screen and the stored color agree.
- The calibration screen never measures without a fresh press and release: a button held over from startup
  with no sensor, from the charging view, or across a sensor reconnect is ignored until released.
- Calibration stores the gain the white counts were actually measured at.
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
