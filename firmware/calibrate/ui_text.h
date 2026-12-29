// Every piece of text the calibration sketch shows, in one place.
// tools/make_screens.py reads this file, so the text in the screen sheets always matches the sketch.
//
// Layout and style follow the main firmware: the header says what is happening, the footer what the
// button does or what is wrong. Start with the action, one idea per line, no periods or commas, a colon
// only for "problem: fix". Names are in title case.
// Limits: titles <= 13 characters, footers <= 34, body lines <= 36 (18 at double size).
#pragma once

// Startup
#define T_SPLASH_1          "iDropper"
#define T_SPLASH_2          "ColorChecker Classic calibration"
#define T_FOOT_SPLASH       "Hold button to start over"      // only when there is progress to discard

// Titles
#define T_CALIBRATING       "CALIBRATING"
#define T_MEASURING         "MEASURING"
#define T_MEASURED          "MEASURED"
#define T_CALIBRATED        "CALIBRATED"
#define T_FAILED            "FAILED"

// Patch
#define T_COUNT_FMT         "%d/%d"
#define T_PATCH             "Patch"
#define T_MEASUREMENT       "Measurement"
#define T_POSITION_FMT      "Row %d Column %d"
#define T_TOP_LEFT          " at chart top left"             // after the position, on the corner patches
#define T_TOP_RIGHT         " at chart top right"
#define T_BOTTOM_LEFT       " at chart bottom left"
#define T_BOTTOM_RIGHT      " at chart bottom right"

// Footers
#define T_FOOT_HOLD         "Hold button to measure"
#define T_FOOT_KEEP         "Keep holding until measured"
#define T_FOOT_FINISH       "Release button to finish"
#define T_FOOT_NEXT         "Press button for next patch"
#define T_FOOT_RESULTS      "Press button for results"
#define T_FOOT_WAKE         "Press button to wake"

// Footers that say what is wrong
#define T_ERR_EARLY         "Too early: hold until measured"
#define T_ERR_BRIGHT        "Too bright: block outside light"
#define T_ERR_PATCH         "Wrong patch: measure again"
#define T_ERR_GRAY          "Wrong gray: measure both again"  // back at the gray before it
#define T_ERR_WHITE         "Wrong White: measure White again"
#define T_ERR_SENSOR        "Sensor not found: check wiring"

// Results
#define T_AVERAGE_FMT       "Average dE %.1f"
#define T_WORST_FMT         "Worst patch: %s"
#define T_NEXT_WORST_FMT    "Next worst: %s"                 // the worst one was redone already
#define T_SUSPECT_FMT       "Suspect patch: %s"              // in their place when it FAILED
#define T_NEXT_SUSPECT_FMT  "Next suspect: %s"
#define T_PATCH_DE_FMT      "dE %.1f"
#define T_PATCH_DE_BIG_FMT  "dE %.0f"                        // from 100 up, to leave room for the longest name
#define T_GOOD_1            "Copy results from USB Serial Monitor"
#define T_GOOD_2            "Save as calibration.h"
#define T_BAD_1             "Set tip flush on framed patch"
#define T_BAD_2             "If still failing: restart and hold"
#define T_FOOT_REDO_FMT     "Press button to redo %s"

// No computer connected
#define T_DISCONNECTED      "DISCONNECTED"
#define T_USB_NOTE          "Connect USB to calibrate"
#define T_USB_SAVED         "Calibration progress saved"
#define T_USB_NEXT          "If no USB: turn power switch OFF"
#define T_FOOT_OFF_FMT      "Display off in %d s"            // live countdown
#define T_FOOT_PEEK         "Release button to sleep"        // while held
