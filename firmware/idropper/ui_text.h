// Every piece of text the device shows, in one place.
// tools/make_screens.py reads this file, so the screen renders always match the firmware.
//
// Terms, used consistently: "power switch" (the rocker), "button", "tip" (the sensor end).
// Layout: header = screen name + battery. Footer = what the button does right now.
// Live warnings (T_WARN_*) replace the "Reflectance" label: <= 26 chars.
// Limits: footer <= 33 chars. Header <= 13. Size-1 text wraps at 36.
#pragma once

// Startup
#define T_SPLASH_1          "iDropper"
#define T_SPLASH_2          "Designed by Theo Lee"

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
