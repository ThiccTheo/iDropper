# iDropper calibration: states

How the calibration sketch behaves: its states, every screen, and the reasoning behind the compromises. Every screen is
drawn on the [calibration screen sheet](calibrate-screens.png), numbered as in the [table](#screens) below.
All on-screen text lives in [`ui_text.h`](../firmware/calibrate/ui_text.h).

The sketch follows the [main firmware](states.md): the same terms, layout, colors and button. The header
shows the screen name and how many patches are done, the footer says what the button does, and the outlined box between
them says what is happening.

**Keep the computer connected from start to finish.** It powers the session and receives the result through the Serial
Monitor. That is why the sketch has no battery, charging or sleep screens.

## State diagram

The names match the firmware's own, without the `S_`. STARTUP is not a state in the code: it is the 2 seconds before the
others begin.

```mermaid
stateDiagram-v2
    [*] --> STARTUP
    STARTUP --> READY: patches left
    STARTUP --> RESULT: all 24 measured
    STARTUP --> NO_SENSOR: patches left, no sensor

    READY --> PRESSED: pressed
    PRESSED --> MEASURING: released
    PRESSED --> READY: held, back one patch
    PRESSED --> RESULT: held, redo cancelled
    MEASURING --> READY: next patch, or rejected
    MEASURING --> RESULT: last patch, or sensor lost in a redo
    MEASURING --> NO_SENSOR: sensor lost
    NO_SENSOR --> READY: sensor responds

    RESULT --> RESULT_PRESSED: pressed
    RESULT_PRESSED --> RESULT: released
    RESULT_PRESSED --> READY: held, redo or start over
    RESULT_PRESSED --> NO_SENSOR: held, start over with no sensor

    READY --> IDLE: 2 min
    RESULT --> IDLE: 2 min
    NO_SENSOR --> IDLE: 2 min
    IDLE --> READY: pressed
    IDLE --> RESULT: pressed
    IDLE --> NO_SENSOR: pressed
```

## Inputs

What every input does in every state. A dash means it is ignored.

| State | Press | Release | Hold 1 s | 2 min without input | Sensor responds again |
|---|---|---|---|---|---|
| STARTUP | – | – | still held when it closes: discards saved progress, READY | – | – |
| READY | PRESSED | – | – | IDLE | – |
| PRESSED | – | MEASURING | back one patch: READY. While redoing: cancels, RESULT. On the first patch: – | – | – |
| MEASURING | – | – | – | – | – |
| NO_SENSOR | – | – | – | IDLE | READY |
| RESULT | RESULT_PRESSED | – | – | IDLE | – |
| RESULT_PRESSED | – | prints, RESULT | redo the worst patch: READY, or RESULT with no sensor. With no result: start over, READY, or NO_SENSOR with no sensor | – | – |
| IDLE | back to the state it dimmed from | – | – | – | stays dimmed; the next press opens READY |

A press that has already done something, such as waking the screen or going back, counts for nothing more until the
button is released. MEASURING ends by itself after about 2 seconds, or up to 6 on the first patch.

## Screens

| # | Screen | State | Button | Leaves when |
|---|---|---|---|---|
| **Startup** | | | | |
| 1 | Startup | STARTUP | held until it closes → start over (only offered with progress saved) | after 2 s |
| **Measuring** | | | | |
| 2 | Ready | READY | press → 3 | press; 2 min → 22 |
| 3 | Button held | PRESSED | release → 4; hold 1 s → 7, or 14 or 15 while redoing | release, or held 1 s |
| 4 | Measuring | MEASURING | – | reading done |
| 5 | Measured | READY | press → 3; hold → 7 | press; 2 min → 22 |
| 6 | Wrong patch? | READY | hold → 7; press → 3 if the patch was right | press; 2 min → 22 |
| 7 | Once more (went back, or redoing the worst patch) | READY | press → 3; hold → 7, or 14 or 15 while redoing | press; 2 min → 22 |
| 8 | It moved | READY | press → 3; hold → 7 | press; 2 min → 22 |
| 9 | No white found (first patch only) | READY | press → 3 | press; 2 min → 22 |
| 10 | Too much light | READY | press → 3; hold → 7 | press; 2 min → 22 |
| 11 | Was White right? | READY | press → 3; hold → 7 | press; 2 min → 22 |
| 12 | Sensor not found | NO_SENSOR | – | sensor responds → 13 (retried every 2 s); 2 min → 22 |
| 13 | Sensor found | READY | press → 3; hold → 7 | press; 2 min → 22 |
| **Result** | | | | |
| 14 | Calibrated | RESULT | press → 17; hold → redo the worst patch, 7 | press; 2 min → 22 |
| 15 | Check it (worst patch over dE 15) | RESULT | press → 17; hold → redo the worst patch, 7 | press; 2 min → 22 |
| 16 | No result (the greys don't step from white to black) | RESULT | press → 18; hold → start over | press; 2 min → 22 |
| 17 | Button held on a result | RESULT_PRESSED | release → prints, 19 or 20; hold 1 s → 7, or 21 with no sensor | release, or held 1 s |
| 18 | Button held on no result | RESULT_PRESSED | release → 16; hold 1 s → start over, 2, or 12 with no sensor | release, or held 1 s |
| 19 | Printed | RESULT | same as 14 or 15 | press; 2 min → 22 |
| 20 | Not printed (earlier printouts are still unread) | RESULT | same as 14 or 15 | press; 2 min → 22 |
| 21 | No sensor to redo with | RESULT | same as 14 or 15 | press; 2 min → 22 |
| **Idle** | | | | |
| 22 | Idle | IDLE | first press only wakes | press |

## Robustness

- Progress is saved after every patch, so a reset or a loose cable loses nothing. A saved session that is corrupt is
  discarded.
- Starting over takes a button held until the startup screen closes, so a stray tap can't discard a session.
- Measuring starts on release, so the press can't tilt the tip.
- A reading is rejected if the tip moved or outside light reached the sensor.
- White can't be checked by itself, because everything else is measured against it. If a later patch turns out brighter
  than White, or Neutral 8 isn't darker, the sketch says so and going back leads to White.
- The reading appears beside the card's color. "Wrong patch?" warns when another patch fits it much better, or when a grey
  isn't darker than the one before it.
- Redoing the worst patch replaces nothing until the new reading is in. Holding the button again, a reset or a lost sensor
  all lead back to the finished set.
- White sets the sensor's gain. Redoing it later keeps that gain, so the other 23 readings stay valid.
- If the sensor stops responding, the session waits and continues on the same patch.
- Near-infrared is only displayed. If the LED gives too little of it to measure, the calibration does without it.
- Moving between patches redraws only what changed, straight over the old, so nothing flickers.
- Closing the Serial Monitor can't stall the sketch. A printout waits in memory until it is read, and the sketch says so
  instead of printing one that would be cut short.
- A finished calibration clears the main firmware's saved color, which was measured with the previous one.

## Compromises

- **The result has to be copied by hand.** The main firmware compiles it in, so it can't be lost or go missing on the
  device. The cost is one copy and one more upload.
- **Nothing protects the battery.** On battery power the screen dims but never sleeps, so don't leave it running
  unplugged.
- **"Wrong patch?" is only a warning.** Before there is a matrix, a correct reading can be some way off, so the sketch
  never refuses one.
