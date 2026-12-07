// Every piece of text the device shows, in one place.
// tools/make_screens.py reads this file, so the screen renders always match the firmware.
//
// Terms, used consistently: "power switch" (the rocker), "button", "tip" (the sensor end).
// Layout: header = screen name + battery. Footer = what the button does right now.
// Live warnings (T_WARN_*) replace the "Reflectance" label: <= 26 chars.
// Limits: footer <= 33 chars. Header <= 13. Status title <= 16. Size-1 text wraps at 36 (32 in the status box).
#pragma once

// Startup
#define T_SPLASH_1          "iDropper"
#define T_SPLASH_2          "Spectral color picker"
#define T_SPLASH_CREDIT     "Designed by Theo Lee"
#define T_FOOT_SPLASH       "Hold now to calibrate"

// Calibration
#define T_CAL_TITLE         "CALIBRATE"
#define T_CAL_STEP1         "Place the tip on white"
#define T_CAL_STEP1_SUB     "Card or paper, held flat"
#define T_CAL_STEP2         "Press and release"
#define T_CAL_STEP2_SUB     "Hold still while it measures"
#define T_CAL_NOTE          "Sets the white reference for all readings. To redo it, hold the button while turning the power switch on."
#define T_CHIP_READY_T      "Ready"
#define T_CHIP_READY_S      "Waiting for the button."
#define T_CHIP_HELD_T       "Button held"
#define T_CHIP_HELD_S       "Release it to start measuring."
#define T_CHIP_PRESSED_T    "Release"
#define T_CHIP_PRESSED_S    "Measuring starts on release."
#define T_CHIP_MEAS_T       "Measuring"
#define T_CHIP_MEAS_S       "Hold still for a moment."
#define T_CHIP_DONE_T       "Calibrated"
#define T_CHIP_DONE_S       "White reference saved."
#define T_CHIP_DARK_T       "No white found"
#define T_CHIP_DARK_S       "Place the tip flat on white and press again."
#define T_CHIP_BRIGHT_T     "Too much light"
#define T_CHIP_BRIGHT_S     "Shade the tip from bright light and press again."
#define T_CHIP_NOSENSOR_T   "Sensor not found"
#define T_CHIP_NOSENSOR_S   "Check the sensor wiring. Retrying automatically."
#define T_CHIP_LOST_T       "Sensor not found"
#define T_CHIP_LOST_S       "It stopped responding. Retrying automatically."
#define T_CHIP_BACK_T       "Sensor found"
#define T_CHIP_BACK_S       "Ready to calibrate."
#define T_FOOT_CAL_PRESS    "Press and release to measure"
#define T_FOOT_CAL_RELEASE  "Release to measure"
#define T_FOOT_CAL_WAIT     "Hold still"
#define T_FOOT_CAL_DONE     "Opening the color screen"
#define T_FOOT_CAL_NONE     "Waiting for the sensor"

// Color screens
#define T_SAVED             "SAVED"
#define T_LIVE              "LIVE"
#define T_SPECTRUM          "Reflectance"
#define T_PEAK_FMT          "peak %d%%"
#define T_MATCH_FMT         "match dE %.1f"
#define T_FOOT_SAVED        "Hold to measure a color"
#define T_FOOT_LIVE         "Release to save this color"
#define T_WARN_BRIGHT       "Too bright: hold tip flat"
#define T_WARN_NO_SURFACE   "No surface: touch the tip"
#define T_FOOT_NO_SENSOR    "Sensor not found: check wiring"
#define T_FOOT_SENSOR_LOST  "Sensor not found: retrying"
#define T_FOOT_WAKE         "Press to wake"

// Charging
#define T_CHG_TITLE         "CHARGING"
#define T_CHG_FULL_TITLE    "CHARGED"
#define T_CHG_NOTE          "Charges only while the power switch is ON. The percentage is approximate."
#define T_CHG_FULL_NOTE     "Battery full, or the power switch is OFF. Turn it ON to charge."
#define T_CHG_UNPLUG        "Disconnect USB to use the device."
#define T_FOOT_OFF_FMT      "Off in %d s. Hold to keep on"      // live countdown; charging and low battery
#define T_FOOT_PEEK         "Release to turn off the display"   // charging and low battery, while held

// Low battery
#define T_LOW_TITLE         "LOW BATTERY"
#define T_LOW_SUB           "Charge required"
#define T_LOW_NOTE1         "Charges only while the power switch is ON. Connect USB to a computer or charger."
#define T_LOW_NOTE2         "If charging is not possible soon, turn the power switch OFF."
