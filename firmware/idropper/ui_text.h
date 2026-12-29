// Every piece of text the device shows, in one place.
// tools/make_screens.py reads this file, so the text in the screen sheets always matches the firmware.
//
// Terms, used consistently: "power switch" (the rocker), "button", "tip" (the sensor end).
// Layout: header = screen name + battery. Footer = what the button does, what is wrong, or when the
// display turns off.
// Style: start with the action, one idea per line, no periods or commas, a colon only for "problem: fix",
// ON and OFF in capitals.
// Limits: footer <= 33 chars. Header <= 13. Size-1 text wraps at 36.
#pragma once

// Startup
#define T_SPLASH_1          "iDropper"
#define T_SPLASH_2          "Designed by Theo Lee"

// Color screens
#define T_MEASURED          "MEASURED"
#define T_MEASURING         "MEASURING"
#define T_FAILED            "FAILED"
#define T_MATCH_FMT         "Match dE %.1f"
#define T_FOOT_MEASURED     "Hold button to measure"
#define T_FOOT_MEASURING    "Release button to finish"
#define T_FOOT_WAKE         "Press button to wake"
#define T_WARN_BRIGHT       "Too bright: block outside light"
#define T_WARN_NO_SURFACE   "No surface: set tip flush"
#define T_FOOT_NO_SENSOR    "Sensor not found: check wiring"

// Battery screens: what is happening, the power switch, what to do next
#define T_LOW_TITLE         "DRAINED"
#define T_LOW_NOTE          "Connect USB to charge"
#define T_LOW_NEXT          "If no USB: turn power switch OFF"
#define T_CHG_TITLE         "CHARGING"
#define T_CHG_NOTE          "Charging from USB"
#define T_CHG_FULL_TITLE    "CHARGED"
#define T_CHG_FULL_NOTE     "Battery fully charged"
#define T_CHG_FULL_SWITCH   "If power switch OFF: turn it ON"
#define T_CHG_NEXT          "Disconnect USB to use iDropper"
#define T_KEEP_ON           "Keep power switch ON"             // charging and drained
#define T_FOOT_OFF_FMT      "Display off in %d s"               // live countdown
#define T_FOOT_PEEK         "Release button to sleep"          // while held
