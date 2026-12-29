# iDropper calibration: states

How the calibration sketch behaves: its states, every screen, and the reasoning behind the compromises. Every screen is
drawn on the [calibration screen sheet](calibrate-screens.png), numbered as in the [table](#screens) below.
All on-screen text lives in [`ui_text.h`](../firmware/calibrate/ui_text.h).

The sketch follows the [main firmware](states.md): the same terms, layout, colors and button. The header says what is
happening and how many patches are done. The footer says what the button does, or what is wrong. Between them are the
chart, then the patch's color with your measurement beside it.

**The button does two things.** On a patch, holding it measures, as often as you like, and a press (under half a second)
moves on. On the results, which are the finish, any press redoes the framed patch.

**The count is what is done.** It goes up when a reading counts and down when that patch is measured again, so it always
matches the filled patches. At 24/24, the results are one press away.

**It only works while a computer is connected.** The computer powers the session and receives the results through the
Serial Monitor. Unplug it and everything pauses, the mirror image of the main firmware, which stops measuring while it
is plugged in.

## State diagram

The names match the firmware's own, without the `S_`. STARTUP is not a state in the code: it is the 2 seconds before the
others begin.

```mermaid
stateDiagram-v2
    [*] --> STARTUP
    STARTUP --> READY: patches left
    STARTUP --> RESULT: all 24 measured
    STARTUP --> NO_SENSOR: patches left, no sensor

    READY --> MEASURING: held
    MEASURING --> READY: released
    READY --> RESULT: pressed, all 24 done or a redo canceled
    RESULT --> READY: pressed, redo the framed patch

    MEASURING --> NO_SENSOR: sensor lost
    READY --> NO_SENSOR: held, no sensor
    RESULT --> NO_SENSOR: pressed, no sensor
    NO_SENSOR --> READY: sensor responds
    NO_SENSOR --> RESULT: pressed, during a redo

    READY --> IDLE: 2 min
    RESULT --> IDLE: 2 min
    NO_SENSOR --> IDLE: 2 min
    IDLE --> READY: pressed
    IDLE --> RESULT: pressed
    IDLE --> NO_SENSOR: pressed
```

A missing computer pauses all of it:

```mermaid
stateDiagram-v2
    state "any state above" as ACTIVE
    STARTUP --> DISCONNECTED: no computer
    ACTIVE --> DISCONNECTED: computer unplugged
    DISCONNECTED --> ACTIVE: computer connected
    DISCONNECTED --> VIEW: pressed
    VIEW --> DISCONNECTED: released
    VIEW --> ACTIVE: computer connected
```

## Inputs

What every input does in every state. A dash means it is ignored.

| State | Press (under 0.5 s) | Hold | Release after a hold | 2 min without input | Sensor responds again |
|---|---|---|---|---|---|
| STARTUP | – | still held when it closes: discards saved progress, READY | – | – | – |
| READY | measured: next patch, or RESULT at 24/24. A wrong color: counts it, then the same. In a redo: puts the old reading back, RESULT. Otherwise a reminder to hold | MEASURING, or NO_SENSOR if it doesn't respond | – | IDLE | – |
| MEASURING | – | keeps measuring, for any length of time | green: it counts. Otherwise it doesn't. READY either way | – | – |
| NO_SENSOR | in a redo: puts the old reading back, RESULT. Otherwise – | as a press | – | IDLE | READY |
| RESULT | redo: READY, or NO_SENSOR | as a press | – | IDLE | – |
| IDLE | back to the state it dimmed from | as a press | – | – | stays dimmed; the next press opens READY |
| DISCONNECTED | VIEW | VIEW, for as long as it is held | display off | display off after 10 s | – |

Unplugging the computer leads to DISCONNECTED from every state. Plugging it back in returns to the same screen, awake. A
measurement that was in progress doesn't count, and results print again.

A hold counts only on the screen where it started. If the screen changes for another reason, such as waking up, the
sensor coming back or the results opening, it does nothing more until the button is released.

## Screens

| # | Screen | State | Button | Leaves when |
|---|---|---|---|---|
| **Startup** | | | | |
| 1 | Startup | STARTUP | held until it closes → start over (only offered with progress saved) | after 2 s → 2, 12, 13 or 14; no computer → 15 |
| **Calibrating** | | | | |
| 2 | Calibrating | READY | hold → 3; press → 8, or back to the results in a redo | button; 2 min → 7 |
| 3 | Measuring | MEASURING | release → 8 | steady for 2 s → 4, 10 or 11; outside light → 9; sensor lost → 12 |
| 4 | Measured: still holding | MEASURING | release → it counts, 5 or 6 | release; tip moves → 3 |
| 5 | Measured | READY | press → next patch, 2; hold → 3 | button; 2 min → 7 |
| 6 | Measured: all 24 | READY | press → results, 13 or 14; hold → 3 | button; 2 min → 7 |
| 7 | Idle | IDLE | first press only wakes | press |
| **Failed** | | | | |
| 8 | Too early | READY | hold → 3 | button; 2 min → 7 |
| 9 | Too bright | MEASURING, then READY once released | hold → 3 | light blocked → 3; 2 min → 7 |
| 10 | Wrong patch | MEASURING, then READY once released (if a gray isn't darker than the one before it: on that one, saying "Wrong gray") | hold → 3; press → counts it and moves on (colors only) | button; 2 min → 7 |
| 11 | Wrong White | MEASURING, then READY on White once released | hold → 3 | button; 2 min → 7 |
| 12 | Sensor not found | NO_SENSOR | only in a redo: press → back to the results | sensor responds → 2 (retried every 2 s); 2 min → 7 |
| **Results** | | | | |
| 13 | Calibrated | RESULT | press → redo, 2 | press; 2 min → 7 |
| 14 | Failed (a patch is over dE 15) | RESULT | press → redo, 2 | press; 2 min → 7 |
| **Disconnected** | | | | |
| 15 | Disconnected | DISCONNECTED | hold → 16 | computer connected → the screen it came from; 10 s → 17 |
| 16 | Disconnected: view | VIEW | release → 17 | release; computer connected → the screen it came from |
| 17 | Disconnected: display off | DISCONNECTED | hold → 16 | computer connected → the screen it came from |

**Redoing a patch** has no screens of its own. It takes the patch out of the set, so the count drops to 23/24, and the
same screens follow.

**dE** is how the screens write ΔE, the color difference.

**Colors** mean the same as in the main firmware: yellow is in progress, green is done, and red is a problem.

**The Jewel** lights up in a patch's own color once its reading counts, and in the framed patch's color on the results.
It dims with the screen. Everywhere else it is off, so if it stays off when you let go, the reading didn't count.

## Robustness

- Progress is saved after every patch, so a reset or a loose cable loses nothing. A saved session that is corrupt is
  discarded.
- Starting over takes a button held until the startup screen closes, so a stray tap can't discard a session.
- A reading counts once 6 in a row agree, which takes about 2 seconds. Holding longer keeps averaging the newest 6. If
  the tip moves, the 2 seconds start again.
- Letting go can nudge the tip, so the reading taken at that moment is skipped, and the last steady average counts if it
  is under a second old.
- White can't be checked by itself, because everything else is measured against it. If the gray after it doesn't fit, or
  a later gray is brighter, White was measured on the wrong patch, and the sketch goes back to it.
- A gray has to be darker than the one before it. If it isn't, either could be the wrong one, so the sketch goes back to
  the earlier one. It can't be far too dark either, which catches a tip off the chart. These checks can't be
  skipped, so the readings can always be fitted.
- A color is "Wrong patch" when another patch fits it much better. Before there is a matrix, that can be a mistake, so a
  press accepts it.
- Only the results show dE. Before all 24 patches are in, even a perfect reading would show a large one.
- On the results, the frame, the name, the dome and the footer are always about the same patch: the worst one not redone
  yet, called the suspect when it FAILED. One patch may stay the worst however well it is measured, and it shouldn't keep
  the others from their turn. A wrong reading also throws off patches of a similar color, and one of those can look worse
  than the mistake itself. The name says "Next" while a patch that was already redone is still worse. After all 24, it
  starts from the worst again.
- A redo that raises that patch's own dE by more than 1 was probably a bad reading, so the patch keeps its turn and can
  come up again right away.
- The newest reading always counts, not the best one: picking lucky readings would make the score meaningless.
- Until a redone patch is measured, the finished set stays in flash. A press, a reset or a lost sensor all lead back to
  it.
- White sets the sensor's gain, the highest one that fits, which is saved together with its reading. Outside light can
  lower it for a moment, and it goes back up once the light is blocked. Redoing White from the results keeps the gain, so
  the other 23 readings stay valid.
- If the sensor stops responding, the session waits and continues on the same patch.
- Near-infrared is only displayed. If the LED gives too little of it to measure, the calibration does without it.
- Moving between patches redraws only what changed, straight over the old, so nothing flickers.
- The results print by themselves, after every redo too. Closing the Serial Monitor can't stall the sketch: printouts
  wait in memory until they are read, and a new one waits until there is room for all of it, so none is cut short.
- A finished calibration clears the main firmware's saved color, which was measured with the previous one.

## Compromises

- **Calibration is a separate sketch.** It is done once, so the main firmware stays as simple as possible: hold to
  measure, and nothing else. Being on USB the whole time also spares the sketch every battery screen.
- **The results have to be copied by hand.** The main firmware compiles them in, so they can't be lost or go missing on
  the device. The cost is one copy and one more upload.
- **Disconnected is not off.** The screen turns off, but the processor stays awake to notice the computer, so turn the
  power switch off if you can't connect it soon.
- **A wall charger counts as disconnected.** It can't receive the results.
