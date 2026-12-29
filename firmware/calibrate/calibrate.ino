// iDropper calibration. Measures the 24 patches of a ColorChecker Classic, works out this
// unit's correction, and prints it as a finished calibration.h for the main firmware.
//
// 1. Upload this sketch, and keep the computer connected from start to finish: it powers the
//    session and receives the results, so there is no battery handling here.
// 2. For each patch the screen asks for: hold the button until the title turns green, let go, and
//    press to move on.
// 3. Open the Serial Monitor (115200) and save the last printout as firmware/idropper/calibration.h.
//    Then upload firmware/idropper.
//
// Needs the full-size chart: the tip is 20.2 mm across and has to sit inside one patch.
// States, transitions and screens: docs/calibrate-states.md. The math: fit.h. Wiring: docs/wiring.png.
// The screens and button follow the main firmware, so both look and act the same.
// Board: XIAO_ESP32S3, Tools > USB CDC On Boot: Enabled.
// Libraries: Adafruit ST7789 (pulls in Adafruit GFX), Adafruit AS7343, Adafruit NeoPixel.

#include <SPI.h>
#include <Wire.h>
#include <Preferences.h>
#include <Ticker.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Adafruit_AS7343.h>
#include <Adafruit_NeoPixel.h>
#include "color_math.h"
#include "fit.h"
#include "ui_text.h"

// ---------------- pins (docs/wiring.png) ------------
const int PIN_JEWEL = D0;   // via R1 330R
const int PIN_BL    = D1;   // backlight, PWM
const int PIN_CS    = D2;
const int PIN_DC    = D3;
const int PIN_RST   = D4;
const int PIN_MOSI  = D5;   // screen "SDA"
const int PIN_SCK   = D6;   // screen "SCL"
const int PIN_BTN   = D7;   // to GND, internal pull-up
const int PIN_VBAT  = D8;   // 100k/100k divider
const int PIN_SDA   = D9;   // sensor
const int PIN_SCL   = D10;  // sensor

// ---------------- settings ----------------
// The LED current, timing and band order must match firmware/idropper.
const uint16_t SENSOR_LED_MA = 12;
const uint16_t FULL_SCALE    = 18000;                   // AS7343 counts at the library's default timing
const int      READINGS      = 6;                       // averaged, about 2 s
const int      NUDGED        = 2;                       // readings the hand may spoil while letting go
const float    BAD_PATCH     = 15;                      // over this dE, a patch was probably mismeasured
const uint32_t HOLD_MS       = 500;                     // a press this long is a hold, and measures
const uint32_t IDLE_MS       = 2UL * 60 * 1000;         // no input -> dim
const uint32_t MESSAGE_MS    = 10000;                   // no computer: message shown, then the display goes off
const float    V_SCREEN      = 3.30f;                   // screen supply needed before its setup
const uint8_t  BL_FULL = 255, BL_DIM = 45;              // backlight PWM, of 255
const uint8_t  JEWEL_ON = 60, JEWEL_DIMMED = 12;        // NeoPixel brightness, of 255
const size_t   PRINT_SIZE    = 4096;                    // room for one printout, about 3.7 KB
const uint8_t  SCREEN_ROTATION = 2;                     // portrait, right side up in the case

const as7343_channel_t CHANNELS[cm::BANDS_ALL] = {
  AS7343_CHANNEL_F1, AS7343_CHANNEL_F2, AS7343_CHANNEL_FZ, AS7343_CHANNEL_F3, AS7343_CHANNEL_F4, AS7343_CHANNEL_F5,
  AS7343_CHANNEL_FY, AS7343_CHANNEL_FXL, AS7343_CHANNEL_F6, AS7343_CHANNEL_F7, AS7343_CHANNEL_F8, AS7343_CHANNEL_NIR,
};
const float BAND_NM[cm::BANDS_VISIBLE] = {405, 425, 450, 475, 515, 550, 555, 600, 640, 690, 745};

// White goes first, because it sets the sensor gain for all the others.
const int WHITE_PATCH = 18;
const uint32_t GRAYS = 0x3FUL << fit::FIRST_GRAY;   // the six grays, as bits of Session.done
const int ORDER[fit::PATCHES] = {18, 19, 20, 21, 22, 23, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};

const uint16_t BLACK = ST77XX_BLACK, WHITE = ST77XX_WHITE, RED = ST77XX_RED, GREEN = ST77XX_GREEN,
               YELLOW = ST77XX_YELLOW, GRAY = 0x8410, LIGHT = 0xC618, LINE = 0x39E7, FOOT_BG = 0x10A2;

// ---------------- hardware ----------------
Adafruit_ST7789 tft(PIN_CS, PIN_DC, PIN_RST);
Adafruit_AS7343 sensor;
Adafruit_NeoPixel jewel(7, PIN_JEWEL, NEO_GRB + NEO_KHZ800);
Preferences prefs;

// ---------------- saved data (flash) ----------------
// Written after every patch, so a reset or a loose cable doesn't lose the session.
const uint32_t MAGIC = 0x43433235;   // "CC25": sessions from before the gain was chosen this way are dropped
const uint32_t ALL_DONE = (1UL << fit::PATCHES) - 1;
struct Session { uint32_t magic, done; uint8_t gain; float counts[fit::PATCHES][cm::BANDS_ALL]; };
Session session;                     // done has one bit per patch

// ---------------- state ----------------
enum State { S_READY, S_MEASURING, S_NO_SENSOR, S_RESULT, S_IDLE, S_DISCONNECTED, S_VIEW };
State state = S_READY;
State wakeTo = S_READY;   // the state to return to from S_IDLE
State pausedIn;           // the state to return to once a computer is connected. S_MEASURING = ask for the patch

int current = 0;          // the patch being asked for, or -1 on the results screen
bool rejected = false;    // the reading in live.steady looks wrong. It is shown, but doesn't count
cm::Calibration result;
fit::Score score;
bool printDue = false;

// Measuring patches of a finished set again, from the results screen.
bool redoing = false;
int target = 0;           // the patch the next press redoes
uint32_t ruledOut = 0;    // patches redone from the results, one bit each like Session.done

// The measurement in progress. While the button is held, readings keep coming in and the newest
// READINGS of them are averaged. An average counts once they all agree.
enum Status { FILLING, TOO_BRIGHT, STEADY, WRONG_PATCH, WRONG_WHITE };
struct Live {
  Status status;
  uint8_t gain, gainLimit;         // gainLimit: the highest one that isn't too much for White
  float window[READINGS][cm::BANDS_ALL];
  int count, next;                 // readings in the window, and where the next one goes
  float steady[cm::BANDS_ALL];     // the last average that counted
  uint8_t steadyGain;              // ... the gain it was read at
  Status steadyAs;                 // ... and what it was: STEADY, WRONG_PATCH or WRONG_WHITE
  int age;                         // ... and how many readings ago, or -1 if there was none
} live;

struct Face { const char *title; uint16_t color; char footer[36]; };
Face face;                // the header's title and the footer

bool sensorOK = false, ignoreUntilRelease = false, prevDown = false;
bool usbPresent = false, screenAwake = true;
uint32_t lastActivity = 0, pressedAt = 0, lastSensorRetry = 0, usbSeenAt = 0, screenOffAt = 0, printAt = 0;

// ---------------- button: sampled every 5 ms ----------------
// A press counts once the pin has been LOW for 30 ms straight; it must be HIGH for
// 50 ms before it counts as released. Contact bounce and glitches never last that long.
Ticker buttonTicker;
volatile bool buttonDown = false;
void pollButton() {
  static uint8_t lowFor = 0, highFor = 0;
  if (digitalRead(PIN_BTN) == LOW) {
    highFor = 0;
    if (lowFor < 255) lowFor++;
    if (!buttonDown && lowFor >= 6) buttonDown = true;
  } else {
    lowFor = 0;
    if (highFor < 255) highFor++;
    if (buttonDown && highFor >= 10) buttonDown = false;
  }
}

// ---------------- sensor ----------------
// If the XIAO resets in the middle of an I2C read (an upload does this), the sensor
// can be left holding SDA low. Clocking SCL until it lets go, then a STOP, frees it.
void i2cBusRecover() {
  pinMode(PIN_SDA, INPUT_PULLUP);
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_SCL, HIGH);
  for (int i = 0; i < 9 && digitalRead(PIN_SDA) == LOW; i++) {
    digitalWrite(PIN_SCL, LOW);  delayMicroseconds(10);
    digitalWrite(PIN_SCL, HIGH); delayMicroseconds(10);
  }
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_SDA, LOW);  delayMicroseconds(10);
  digitalWrite(PIN_SDA, HIGH); delayMicroseconds(10);
}

bool startSensor() {
  Wire.end();
  i2cBusRecover();
  Wire.begin(PIN_SDA, PIN_SCL);
  return sensor.begin() && sensor.setGain((as7343_gain_t)session.gain) && sensor.setLEDCurrent(SENSOR_LED_MA) &&
         sensor.enableLED(false);
}

// One reading: LED on minus LED off, per band, so room light cancels. About 0.3 s.
bool readBands(float *out, uint16_t &maxLit, uint16_t &maxDark) {
  uint16_t lit[18], dark[18];
  if (!sensor.enableLED(true)) return false;
  delay(10);
  bool ok = sensor.readAllChannels(lit);
  sensor.enableLED(false);
  if (!ok) return false;
  delay(10);
  if (!sensor.readAllChannels(dark)) return false;
  maxLit = maxDark = 0;
  for (int i = 0; i < cm::BANDS_ALL; i++) {
    uint16_t l = lit[CHANNELS[i]];
    uint16_t d = dark[CHANNELS[i]];
    if (l > maxLit) maxLit = l;
    if (d > maxDark) maxDark = d;
    out[i] = (float)l - (float)d;
  }
  return true;
}

void saveSession() { prefs.putBytes("session", &session, sizeof(session)); }

float visibleTotal(const float *counts) {
  float t = 0;
  for (int i = 0; i < cm::BANDS_VISIBLE; i++) t += counts[i];
  return t;
}

// ---------------- color of a patch ----------------
void trueLab(int patch, double *lab) {
  double xyz[3];
  fit::targetXYZ(patch, xyz);
  fit::toLab(xyz, lab);
}

uint16_t trueColor(int patch) {
  double t[3];
  uint8_t r, g, b;
  fit::targetXYZ(patch, t);
  cm::xyzToSrgb(t[0], t[1], t[2], r, g, b);
  return tft.color565(r, g, b);
}

bool measured() { return session.done >> current & 1; }

// A first look at a reading of the current patch, before there is a matrix: good enough to spot a
// wrong patch. Uses White alone until all six grays are in, then the grays, which correct it
// better. A gray being redone is left out, so its old reading can't speak against the new one.
bool graysDone() { return redoing || (session.done & GRAYS) == GRAYS; }

uint16_t roughColor(const float *counts, double *lab) {
  cm::Calibration c = {};
  if (!graysDone() || !fit::fitGrays(session.counts, current, c)) {
    const float *white = current == WHITE_PATCH ? counts : session.counts[WHITE_PATCH];
    for (int i = 0; i < cm::BANDS_ALL; i++) {
      c.scale[i] = white[i] > 0 ? fit::GRAY[0][i] / white[i] : 0;
      c.spill[i] = 0;
    }
  }
  float refl[cm::BANDS_ALL], X, Y, Z;
  cm::toReflectance(c, counts, refl);
  cm::reflToXYZ(BAND_NM, refl, cm::BANDS_VISIBLE, X, Y, Z);
  double xyz[3] = {X, Y, Z};
  fit::toLab(xyz, lab);
  uint8_t r, g, b;
  cm::xyzToSrgb(X, Y, Z, r, g, b);
  return tft.color565(r, g, b);
}

// Each gray must be clearly darker than the one before it.
bool notDarker(const float *counts) {
  return current > WHITE_PATCH && visibleTotal(counts) > 0.9f * visibleTotal(session.counts[current - 1]);
}

// What a steady reading says: STEADY if it fits the current patch, otherwise WRONG_PATCH or WRONG_WHITE.
Status judge(const float *counts) {
  bool gray = current > WHITE_PATCH, wrong = false;
  float total = visibleTotal(counts), white = visibleTotal(session.counts[WHITE_PATCH]);
  if (gray) {
    // Far too dark means the tip is off the chart, or on a dark patch. A good reading can be 40% low here,
    // because White has more spill in it than the darker grays.
    float expected = 0;
    for (int i = 0; i < cm::BANDS_VISIBLE; i++)
      expected += session.counts[WHITE_PATCH][i] * fit::GRAY[current - WHITE_PATCH][i] / fit::GRAY[0][i];
    if (total < 0.4f * expected) return WRONG_PATCH;
    wrong = notDarker(counts);
  }
  // No other patch may fit at least twice as well. While the grays are still being measured, only their
  // color is compared, because the spill makes their brightness uncertain: a gray should have almost none.
  double lab[3], own = 0, best = INFINITY;
  roughColor(counts, lab);
  for (int p = 0; p < fit::PATCHES; p++) {
    double t[3];
    trueLab(p, t);
    double d = sqrt((graysDone() ? sq(t[0] - lab[0]) : 0) + sq(t[1] - lab[1]) + sq(t[2] - lab[2]));
    if (p == current) own = d;
    else if (d < best) best = d;
  }
  if (own > 15 && (!graysDone() || best < 0.5 * own)) wrong = true;
  // White can't be checked by itself, because everything is measured against it. It must have been the
  // wrong patch if the one right after it doesn't fit, or if a later gray is brighter.
  if (gray && !redoing && ((wrong && current == ORDER[1]) || total > 1.1f * white)) return WRONG_WHITE;
  return wrong ? WRONG_PATCH : STEADY;
}

// ---------------- measuring ----------------
void restartWindow(Status s) { live.count = live.next = 0; live.status = s; }

// Takes the current patch's reading out of the set and starts a new one. False = no answer from the sensor.
bool startMeasuring() {
  session.done &= ~(1UL << current);
  rejected = false;
  restartWindow(FILLING);
  live.age = -1;
  live.gain = session.gain;
  live.gainLimit = AS7343_GAIN_2048X;
  return sensor.setGain((as7343_gain_t)live.gain);   // an attempt that didn't count may have changed it
}

// Adds one reading and works out where the measurement stands. False = the sensor didn't respond.
bool takeReading() {
  float counts[cm::BANDS_ALL];
  uint16_t mx = 0, room = 0;
  if (!readBands(counts, mx, room)) return false;
  if (!buttonDown) return true;                      // letting go can nudge the tip: skip this one
  if (live.age >= 0) live.age++;

  // White sets the gain: the highest one that keeps it under 90% of full scale, because the sensor responds
  // less to weak signals. Each step doubles it, more or less. Once other patches are in, it stays.
  bool white = current == WHITE_PATCH, gainOpen = white && (session.done & ~(1UL << WHITE_PATCH)) == 0;
  if (gainOpen) {
    int step = mx >= FULL_SCALE * 0.90f ? -1 : mx < FULL_SCALE * 0.43f && live.gain < live.gainLimit ? 1 : 0;
    if (step < 0 && live.gain == 0) { restartWindow(TOO_BRIGHT); return true; }
    if (step) {
      live.gain += step;
      // White alone sets the limit: outside light can pass.
      if (step < 0 && mx - room >= FULL_SCALE * 0.90f) live.gainLimit = live.gain;
      restartWindow(FILLING);
      return sensor.setGain((as7343_gain_t)live.gain);
    }
  }
  bool roomBright = room > FULL_SCALE / 4;
  if (mx >= FULL_SCALE) {   // outside light or, if the room is dark, a sign that White was a darker patch
    restartWindow(current > WHITE_PATCH && !redoing && !roomBright ? WRONG_WHITE : TOO_BRIGHT);
    return true;
  }
  if (white)                // no White there, or outside light has turned the gain too far down to see it
    for (int i = 0; i < cm::BANDS_VISIBLE; i++)
      if (counts[i] < 200) { restartWindow(roomBright ? TOO_BRIGHT : WRONG_PATCH); return true; }

  // The newest readings have to agree with each other. If this one doesn't, start again from it.
  float total = visibleTotal(counts), lo = total, hi = total;
  for (int n = 0; n < live.count; n++) {
    float t = visibleTotal(live.window[n]);
    lo = fminf(lo, t);
    hi = fmaxf(hi, t);
  }
  float reference = white ? total : visibleTotal(session.counts[WHITE_PATCH]);
  if (hi - lo > fmaxf(0.03f * total, 0.005f * reference)) restartWindow(FILLING);
  memcpy(live.window[live.next], counts, sizeof(counts));
  live.next = (live.next + 1) % READINGS;
  if (live.count < READINGS) live.count++;
  if (live.count < READINGS) { live.status = FILLING; return true; }

  for (int i = 0; i < cm::BANDS_ALL; i++) {
    live.steady[i] = 0;
    for (int n = 0; n < READINGS; n++) live.steady[i] += live.window[n][i] / READINGS;
  }
  live.status = live.steadyAs = judge(live.steady);
  live.steadyGain = live.gain;
  live.age = 0;
  return true;
}

void backlight(uint8_t v) { ledcWrite(PIN_BL, v); }

float readVbat() {
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_VBAT);
  return mv / 16.0f * 2.0f / 1000.0f;   // x2 undoes the divider
}

// With the power switch OFF, a USB cable feeds the screen and Jewel only a few mA until their supply is up. Replugged
// quickly, the screen can take all of that and hold the supply near 2 V, where its setup fails and it stays blank.
// Held in reset, it lets the supply rise (about 0.2 s). A charged battery is above this already, so there's no wait.
// After 1.5 s the setup goes ahead anyway: a drained battery can stay below this.
void waitForSupply() {
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW);
  for (uint32_t t0 = millis(); readVbat() < V_SCREEN && millis() - t0 < 1500; ) delay(10);
}

void screenOn() {
  if (!screenAwake) { tft.enableSleep(false); delay(120); screenAwake = true; }
}
void screenOff() {
  backlight(0);
  if (screenAwake) { tft.enableSleep(true); screenAwake = false; }
}

// Whether a computer is connected. A wall charger doesn't count: it can't receive the results. The
// link check can flap for a few ms, so "gone" means not seen for 1.5 s.
void updateUsb() {
  if (HWCDC::isPlugged()) usbSeenAt = millis();
  usbPresent = usbSeenAt != 0 && millis() - usbSeenAt < 1500;
}

// ---------------- drawing ----------------
// The main firmware's layout: the header says what is happening, the footer what the button does or what
// is wrong. Between them are the chart, then the patch's color beside its reading, or the results.
//
// Nothing that changes in place is erased first, or it would flicker. Text is drawn with its
// background, straight over the old text, in a slot of fixed width.

bool footerDrawn = false;
void clearScreen() {
  tft.fillScreen(BLACK);
  footerDrawn = false;
}

int textWidth(const char *s, uint8_t size) {
  int16_t x1, y1;
  uint16_t w, h;
  tft.setTextSize(size);
  tft.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return w;
}
void textAt(int x, int y, const char *s, uint8_t size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  tft.setCursor(x, y);
  tft.print(s);
}
void centered(int y, const char *s, uint8_t size, uint16_t color) { textAt((tft.width() - textWidth(s, size)) / 2, y, s, size, color); }

// Text over what was there, in a slot w wide that starts at x. The rest of the slot is cleared.
void textOver(int x, int y, int w, const char *s, uint8_t size, uint16_t color, uint16_t bg = BLACK) {
  int used = strlen(s) * 6 * size;
  tft.setTextSize(size);
  tft.setTextColor(color, bg);
  tft.setCursor(x, y);
  tft.print(s);
  if (used < w) tft.fillRect(x + used, y, w - used, 8 * size, bg);
}
// The same, in a slot that ends at xr.
void rightOver(int xr, int y, int w, const char *s, uint8_t size, uint16_t color) {
  int used = strlen(s) * 6 * size;
  if (used < w) tft.fillRect(xr - w, y, w - used, 8 * size, BLACK);
  textOver(xr - used, y, used, s, size, color);
}

void drawHeader(const char *label, uint16_t color) {
  textOver(12, 7, 156, label, 2, color);
  tft.drawFastHLine(12, 28, 216, LINE);
}

void drawFooter(const char *text) {
  if (!footerDrawn) tft.fillRect(0, 292, tft.width(), 28, FOOT_BG);
  footerDrawn = true;
  tft.drawCircle(18, 305, 6, LIGHT);   // the button
  tft.fillCircle(18, 305, 2, LIGHT);
  textOver(32, 302, 204, text, 1, LIGHT, FOOT_BG);
}

void drawSplash(bool progress) {
  clearScreen();
  centered(125, T_SPLASH_1, 4, WHITE);
  for (int i = 0; i < cm::BANDS_VISIBLE; i++) {        // a strip of the 11 visible bands
    uint8_t r, g, b;
    cm::wavelengthRGB(BAND_NM[i], r, g, b);
    tft.fillRect(44 + i * 14, 171, 12, 4, tft.color565(r, g, b));
  }
  centered(187, T_SPLASH_2, 1, GRAY);
  if (progress) drawFooter(T_FOOT_SPLASH);
}

// What the screen shows now, so moving on redraws only what changed.
struct Drawn { bool asking, reading; int framed; uint32_t done; } drawn;

// The chart as it lies in front of you: filled = measured, outlined = to do, white frame = this one.
// The patches span the margins, and the frame goes around them.
void drawPatch(int p, bool framed) {
  int x = 12 + (p % 6) * 37, y = 38 + (p / 6) * 23;
  uint16_t c = trueColor(p), frame = framed ? WHITE : BLACK;
  tft.drawRect(x - 3, y - 3, 37, 23, frame);
  tft.drawRect(x - 2, y - 2, 35, 21, frame);
  tft.drawRect(x, y, 31, 17, c);
  tft.fillRect(x + 1, y + 1, 29, 15, session.done & (1UL << p) ? c : BLACK);
}

// The USB symbol, in the place and size of the battery on the main firmware's screens.
void drawUsbSymbol(uint16_t c) {
  tft.fillCircle(66, 110, 9, c);
  tft.fillRect(66, 108, 97, 4, c);
  tft.fillTriangle(162, 100, 162, 120, 182, 110, c);
  for (int i = 0; i <= 18; i++) {
    tft.fillRect(86 + i, 108 - i, 4, 4, c);
    tft.fillRect(102 + i, 108 + i, 4, 4, c);
  }
  tft.fillRect(104, 90, 28, 4, c);
  tft.fillCircle(134, 92, 6, c);
  tft.fillRect(120, 126, 20, 4, c);
  tft.fillRect(138, 121, 13, 13, c);
}

int countdownShown = -1;
void drawCountdown() {
  int32_t left = (int32_t)(screenOffAt - millis());
  int secs = left <= 0 ? 0 : (int)((left + 999) / 1000);
  if (secs == countdownShown) return;
  countdownShown = secs;
  char buf[36];
  snprintf(buf, sizeof(buf), T_FOOT_OFF_FMT, secs);
  drawFooter(buf);
}

// Same layout as the main firmware's battery screens, with the progress in place of the charge.
void drawDisconnected() {
  char buf[12];
  snprintf(buf, sizeof(buf), T_COUNT_FMT, __builtin_popcount(session.done), fit::PATCHES);
  clearScreen();
  drawHeader(T_DISCONNECTED, RED);
  rightOver(228, 10, 30, buf, 1, LIGHT);
  drawUsbSymbol(RED);
  centered(154, buf, 3, WHITE);
  centered(196, T_USB_NOTE, 1, LIGHT);
  centered(213, T_USB_SAVED, 1, LIGHT);
  centered(230, T_USB_NEXT, 1, GRAY);
}

void setFace(const char *title, uint16_t color, const char *footer) {
  face.title = title;
  face.color = color;
  snprintf(face.footer, sizeof(face.footer), "%s", footer);
}

void drawFace() {
  drawHeader(face.title, face.color);
  drawFooter(face.footer);
}

// The patch's color and its reading share one swatch, touching, so a difference is easy to see. The
// reading's half stays empty until there is a finished one.
void drawHalf(bool right, uint16_t color) {
  tft.fillRoundRect(right ? 120 : 13, 139, 107, 82, 7, color);   // inside the border
  tft.fillRect(right ? 120 : 113, 139, 7, 82, color);            // square where they meet
}

void drawReading() {
  double lab[3];
  const float *counts = measured() ? session.counts[current]
                      : rejected || (state == S_MEASURING && live.age == 0) ? live.steady : nullptr;
  if (counts) drawHalf(true, roughColor(counts, lab));
  else if (drawn.reading) drawHalf(true, BLACK);
  drawn.reading = counts;
}

void drawPatchText() {
  char buf[40];
  const char *corner = current == 0 ? T_TOP_LEFT : current == 5 ? T_TOP_RIGHT : current == 18 ? T_BOTTOM_LEFT
                     : current == 23 ? T_BOTTOM_RIGHT : "";
  textOver(12, 248, 216, fit::CHART[current].name, 2, WHITE);
  snprintf(buf, sizeof(buf), T_POSITION_FMT "%s", current / 6 + 1, current % 6 + 1, corner);
  textOver(12, 271, 216, buf, 1, GRAY);
}

bool resultBad() { return score.worst > BAD_PATCH; }

// The average, the patch to redo, and one bar per patch in its own color: the taller, the further off.
void drawResults() {
  char buf[40];
  snprintf(buf, sizeof(buf), T_AVERAGE_FMT, score.mean);
  textAt(12, 138, buf, 2, WHITE);
  bool next = target != score.worstPatch;
  snprintf(buf, sizeof(buf), resultBad() ? (next ? T_NEXT_SUSPECT_FMT : T_SUSPECT_FMT) : (next ? T_NEXT_WORST_FMT : T_WORST_FMT),
           fit::CHART[target].name);
  textAt(12, 161, buf, 1, GRAY);
  snprintf(buf, sizeof(buf), score.each[target] < 99.95f ? T_PATCH_DE_FMT : T_PATCH_DE_BIG_FMT, score.each[target]);
  textAt(228 - textWidth(buf, 1), 161, buf, 1, GRAY);
  for (int p = 0; p < fit::PATCHES; p++) {
    int h = score.worst > 0 ? max(1, (int)lroundf(72 * score.each[p] / score.worst)) : 1;
    tft.fillRect(12 + 9 * p, 250 - h, 7, h, trueColor(p));
  }
  tft.drawFastHLine(12, 250, 216, LINE);
  textAt(12, 260, resultBad() ? T_BAD_1 : T_GOOD_1, 1, LIGHT);
  textAt(12, 274, resultBad() ? T_BAD_2 : T_GOOD_2, 1, GRAY);
}

// Draws the screen for the current patch, or the results. Between two patches only the differences are
// drawn. fresh = true starts from an empty screen.
void drawScreen(bool fresh = false) {
  char buf[12];
  bool asking = current >= 0, all = fresh || !asking || !drawn.asking;
  int framed = asking ? current : target;
  if (all) clearScreen();
  drawFace();
  if (all || session.done != drawn.done) {
    snprintf(buf, sizeof(buf), T_COUNT_FMT, __builtin_popcount(session.done), fit::PATCHES);
    rightOver(228, 10, 30, buf, 1, LIGHT);
  }
  for (int p = 0; p < fit::PATCHES; p++)
    if (all || ((session.done ^ drawn.done) & (1UL << p)) || (p == framed) != (p == drawn.framed)) drawPatch(p, p == framed);

  if (!asking) drawResults();
  else {
    if (all) {
      tft.drawRoundRect(12, 138, 216, 84, 8, LINE);
      textAt(66 - textWidth(T_PATCH, 1) / 2, 228, T_PATCH, 1, GRAY);                // under each half
      textAt(174 - textWidth(T_MEASUREMENT, 1) / 2, 228, T_MEASUREMENT, 1, GRAY);
      drawn.reading = false;
    }
    if (all || framed != drawn.framed) {
      drawHalf(false, trueColor(current));
      drawPatchText();
    }
    drawReading();
  }
  drawn.asking = asking;
  drawn.framed = framed;
  drawn.done = session.done;
}

// ---------------- printout ----------------
void printRow(const char *before, const float *v, int n, const char *fmt, const char *after) {
  Serial.print(before);
  for (int i = 0; i < n; i++) {
    if (i) Serial.print(", ");
    Serial.printf(fmt, v[i]);
  }
  Serial.print(after);
}

void printCalibration() {
  Serial.println("\n---------------- copy from the next line ----------------");
  Serial.println("// One iDropper's calibration, printed by firmware/calibrate. It only fits the unit it was");
  Serial.println("// measured on: another sensor, LED or tip needs its own.");
  Serial.printf("// Leave-one-out error on the ColorChecker: mean dE %.2f, worst dE %.2f (%s).\n", score.mean, score.worst,
                fit::CHART[score.worstPatch].name);
  if (resultBad()) Serial.println("// FAILED: at least one patch was probably mismeasured. Redo it before using this.");
  Serial.println("#pragma once\n#include \"color_math.h\"\n\nconst cm::Calibration CAL = {");
  Serial.printf("  %u,  // sensor gain (as7343_gain_t)\n", session.gain);
  printRow("  {", result.scale, cm::BANDS_ALL, "%.6ef", "},\n");
  printRow("  {", result.spill, cm::BANDS_ALL, "%.6ef", "},\n");
  for (int i = 0; i < 3; i++) printRow(i ? "   {" : "  {{", result.matrix[i], 3, "%.6ff", i < 2 ? "},\n" : "}},\n");
  Serial.println("};\n\n// Raw readings (counts, LED on minus LED off), 405 nm to near-infrared, and each patch's error:");
  for (int p = 0; p < fit::PATCHES; p++) {
    Serial.printf("// %-13s ", fit::CHART[p].name);
    printRow("", session.counts[p], cm::BANDS_ALL, "%.1f", "");
    Serial.printf("  dE %.1f\n", score.each[p]);
  }
  Serial.println("---------------- to the line above ----------------");
}

// ---------------- dome ----------------
// The dome lights up in a patch's color once its reading counts, and in the framed patch's color on
// the results. Same rule as the main firmware: the hue at full strength, and lightness sets how strongly it
// glows (35% for black up to 100% for white). Everywhere else it is off.
void showDome() {
  int p = state == S_DISCONNECTED || state == S_VIEW ? -1 : current < 0 ? target : measured() ? current : -1;
  if (p < 0) jewel.clear();
  else {
    double xyz[3];
    uint8_t r, g, b;
    fit::targetXYZ(p, xyz);
    cm::xyzToSrgb(xyz[0], xyz[1], xyz[2], r, g, b);
    uint32_t lin = jewel.gamma32(jewel.Color(r, g, b));
    r = lin >> 16; g = lin >> 8; b = lin;
    float k = 255.0f / max(1, (int)max(r, max(g, b))), level = 0.35f + 0.65f * fit::CHART[p].L / 100;
    jewel.setBrightness((uint8_t)lroundf((state == S_IDLE ? JEWEL_DIMMED : JEWEL_ON) * level));
    jewel.fill(jewel.Color((uint8_t)lroundf(r * k), (uint8_t)lroundf(g * k), (uint8_t)lroundf(b * k)));
  }
  jewel.show();
}

// ---------------- state entry ----------------
// Every new screen comes through here. A press counts only on the screen where it started, so one
// that is still down when the screen changes does nothing until it is released.
void enter(State s) {
  state = s;
  showDome();
  screenOn();
  if (s == S_DISCONNECTED) drawDisconnected();
  else drawScreen();
  backlight(s == S_DISCONNECTED ? BL_DIM : BL_FULL);
  lastActivity = millis();
  prevDown = ignoreUntilRelease = buttonDown;
}

void showState(State s, const char *title, uint16_t color, const char *footer) {
  setFace(title, color, footer);
  enter(s);
}

void fail(const char *reason) { showState(S_READY, T_FAILED, RED, reason); }

void enterNoSensor() {
  sensorOK = false;
  lastSensorRetry = millis();
  showState(S_NO_SENSOR, T_FAILED, RED, T_ERR_SENSOR);
}

// Asks for a patch.
void ask(int patch) {
  current = patch;
  rejected = false;
  if (sensorOK) showState(S_READY, T_CALIBRATING, YELLOW, T_FOOT_HOLD);
  else enterNoSensor();
}

void startOver() {
  memset(&session, 0, sizeof(session));
  session.magic = MAGIC;
  session.gain = AS7343_GAIN_16X;
  prefs.remove("session");
  redoing = rejected = false;
  ruledOut = 0;
}

// Back to White. The readings after it, only grays at this point, were taken at the wrong gain.
void redoWhite() {
  startOver();
  current = WHITE_PATCH;
  fail(T_ERR_WHITE);
}

// The finish: works out the calibration from the 24 readings and prints it.
void enterResults() {
  float before = redoing ? score.each[current] : 0;
  // The checks on the grays leave nothing that can't be fitted, short of a damaged session.
  if (!fit::fitAll(session.counts, BAND_NM, -1, result) || !fit::score(session.counts, BAND_NM, score)) { redoWhite(); return; }
  Preferences saved;                       // the main firmware's saved color used the previous calibration: drop it
  if (saved.begin("idropper", false)) { saved.clear(); saved.end(); }

  // The next press redoes the worst patch that hasn't been redone yet. One may stay the worst however well it is
  // measured, and a wrong reading also throws off the patches near its color, which can then look worse than it.
  // A redo that made its own patch clearly worse was probably a bad reading, so that patch keeps its turn.
  if (redoing && score.each[current] > before + 1) ruledOut &= ~(1UL << current);
  if (ruledOut == ALL_DONE) ruledOut = 0;
  target = -1;
  for (int p = 0; p < fit::PATCHES; p++)
    if (!(ruledOut >> p & 1) && (target < 0 || score.each[p] > score.each[target])) target = p;

  char footer[36];
  snprintf(footer, sizeof(footer), T_FOOT_REDO_FMT, fit::CHART[target].name);
  current = -1;
  redoing = rejected = false;
  printDue = true;
  printAt = millis();
  showState(S_RESULT, resultBad() ? T_FAILED : T_CALIBRATED, resultBad() ? RED : GREEN, footer);
}

// On to the first patch still to do, or to the results when all 24 are in.
void moveOn() {
  for (int p : ORDER)
    if (!(session.done >> p & 1)) { ask(p); return; }
  enterResults();
}

// Takes the target patch out of the set. Flash keeps the finished set until there is a new reading.
void redo() {
  redoing = true;
  session.done &= ~(1UL << target);
  sensorOK = startSensor();                // nothing checked it on the results screen
  ask(target);
}

// Puts back the reading that redo() took out.
void cancelRedo() {
  session.done = ALL_DONE;
  enterResults();
}

// Where the measurement stands, while the button is held.
void setLiveFace() {
  switch (live.status) {
    case FILLING:     setFace(T_MEASURING, YELLOW, T_FOOT_KEEP); break;
    case TOO_BRIGHT:  setFace(T_FAILED, RED, T_ERR_BRIGHT); break;
    case STEADY:      setFace(T_MEASURED, GREEN, T_FOOT_FINISH); break;
    case WRONG_PATCH: setFace(T_FAILED, RED, T_ERR_PATCH); break;
    case WRONG_WHITE: setFace(T_FAILED, RED, T_ERR_WHITE); break;
  }
}

// The steady reading becomes the current patch's.
void accept() {
  memcpy(session.counts[current], live.steady, sizeof(live.steady));
  session.done |= 1UL << current;
  session.gain = live.steadyGain;
  if (redoing) ruledOut |= 1UL << current;
  rejected = false;
  saveSession();
  Serial.printf("%2d/24  %s\n", __builtin_popcount(session.done), fit::CHART[current].name);
}

// The button was let go. The last steady reading counts, even if the hand nudged the tip right after it.
void endMeasuring() {
  bool steady = live.age >= 0 && live.age <= NUDGED;
  Status s = steady ? live.steadyAs : live.status;
  if (s == WRONG_WHITE) redoWhite();
  else if (s == TOO_BRIGHT) fail(T_ERR_BRIGHT);
  else if (s == WRONG_PATCH && steady && notDarker(live.steady) && !redoing) {
    session.done &= ~(1UL << --current);   // either gray can be the wrong one, so do the earlier one again too
    fail(T_ERR_GRAY);
  }
  else if (s == WRONG_PATCH) { rejected = steady; fail(T_ERR_PATCH); }
  else if (s == STEADY && steady) {
    accept();
    showState(S_READY, T_MEASURED, GREEN, session.done == ALL_DONE ? T_FOOT_RESULTS : T_FOOT_NEXT);
  }
  else fail(T_ERR_EARLY);
}

// A press moves on once the patch has a reading. One that only looks wrong can be accepted that way,
// because without a matrix the check can be mistaken about a color. About a gray it can't.
void press() {
  if (rejected && current < WHITE_PATCH) accept();
  if (measured()) moveOn();
  else if (redoing) cancelRedo();
  else if (!rejected) fail(T_ERR_EARLY);
}

// No computer: the mirror image of the main firmware's charging screen. It pauses everything, and a
// measurement in progress doesn't count.
void enterDisconnected(State from) {
  pausedIn = from;
  screenOffAt = millis() + MESSAGE_MS;
  countdownShown = -1;
  enter(S_DISCONNECTED);
}

void reconnect() {
  drawn.asking = false;                    // draw everything
  if (pausedIn == S_MEASURING) { moveOn(); return; }
  if (pausedIn == S_RESULT) {              // print again: the Serial Monitor may have missed them
    printDue = true;
    printAt = millis() + 1000;             // the computer may still be setting up the connection
  }
  enter(pausedIn);
}

void enterIdle() {
  wakeTo = state;
  state = S_IDLE;
  showDome();
  backlight(BL_DIM);
  drawFooter(T_FOOT_WAKE);
}

void wake() {
  state = wakeTo;
  showDome();
  backlight(BL_FULL);
  drawFooter(face.footer);
  ignoreUntilRelease = true;               // the first press only wakes it
}

// ---------------- setup ----------------
void setup() {
  // Room for whole printouts and no waiting, so closing the Serial Monitor can't stall the sketch.
  Serial.setTxBufferSize(2 * PRINT_SIZE);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  pinMode(PIN_BTN, INPUT_PULLUP);
  buttonTicker.attach_ms(5, pollButton);
  ledcAttach(PIN_BL, 5000, 8);
  backlight(0);

  prefs.begin("calibrate", false);
  bool saved = prefs.getBytes("session", &session, sizeof(session)) == sizeof(session) && session.magic == MAGIC &&
               session.gain <= (uint8_t)AS7343_GAIN_2048X && session.done <= ALL_DONE;
  if (!saved) startOver();
  bool progress = session.done != 0;

  jewel.begin();
  jewel.clear();
  jewel.show();
  waitForSupply();
  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);   // no MISO, so SPI never takes a pin
  tft.init(240, 320);
  tft.setSPISpeed(20000000);
  tft.setRotation(SCREEN_ROTATION);
  drawSplash(progress);
  backlight(BL_FULL);

  sensorOK = startSensor();
  // Startup screen for 2 s: long enough to read, to press for starting over, and for the USB link to show up.
  for (uint32_t t0 = millis(); millis() - t0 < 2000; delay(20)) updateUsb();
  if (progress && buttonDown) startOver();   // still held at the end, so a stray tap can't discard anything
  drawn.asking = false;                    // the startup screen is showing: draw everything
  if (usbPresent) moveOn();
  else enterDisconnected(S_MEASURING);
}

// ---------------- loop ----------------
void loop() {
  updateUsb();
  bool paused = state == S_DISCONNECTED || state == S_VIEW;
  if (!usbPresent && !paused) { enterDisconnected(state == S_IDLE ? wakeTo : state); return; }
  if (usbPresent && paused) { reconnect(); return; }

  uint32_t now = millis();
  bool down = buttonDown;
  bool pressed = down && !prevDown, released = !down && prevDown;
  prevDown = down;
  if (pressed) { lastActivity = pressedAt = now; }
  if (ignoreUntilRelease) {                // a press left over from the previous screen
    pressed = released = false;
    if (!down) ignoreUntilRelease = false;
  }

  // Sensor missing: retry every 2 s.
  bool waiting = state == S_NO_SENSOR || (state == S_IDLE && wakeTo == S_NO_SENSOR);
  if (waiting && now - lastSensorRetry > 2000) {
    lastSensorRetry = now;
    sensorOK = startSensor();
    if (sensorOK && state == S_NO_SENSOR) { ask(current); return; }
    if (sensorOK) {                        // stays dimmed: the next press only wakes it
      wakeTo = S_READY;
      setFace(T_CALIBRATING, YELLOW, T_FOOT_HOLD);
      drawHeader(face.title, face.color);
    }
  }

  // The newest results print as soon as there is room for all of it. Printouts wait in memory until the
  // Serial Monitor is open, so earlier ones can fill it.
  bool atResult = state == S_RESULT || (state == S_IDLE && wakeTo == S_RESULT);
  if (printDue && atResult && (int32_t)(now - printAt) >= 0 && Serial.availableForWrite() >= (int)PRINT_SIZE) {
    printCalibration();
    printDue = false;
  }

  bool held = down && !ignoreUntilRelease && now - pressedAt >= HOLD_MS;
  switch (state) {
    case S_READY:
      if (held) {
        if (!startMeasuring()) { enterNoSensor(); break; }
        state = S_MEASURING;
        setLiveFace();
        showDome();
        drawScreen();
      } else if (released) press();
      else if (now - lastActivity > IDLE_MS) enterIdle();
      break;

    case S_MEASURING: {
      if (!down) { endMeasuring(); break; }
      Status was = live.status;
      if (!takeReading()) { enterNoSensor(); break; }
      if (live.status != was) { setLiveFace(); drawFace(); }
      drawReading();
      break;
    }

    case S_NO_SENSOR:
      if (released && redoing) cancelRedo();
      else if (now - lastActivity > IDLE_MS) enterIdle();
      break;

    case S_RESULT:
      if (pressed) redo();
      else if (now - lastActivity > IDLE_MS) enterIdle();
      break;

    case S_IDLE:
      if (pressed) wake();
      break;

    case S_DISCONNECTED:                   // a countdown, then the display is off
      if (pressed) {
        state = S_VIEW;
        if (!screenAwake) { screenOn(); drawDisconnected(); }
        drawFooter(T_FOOT_PEEK);
        backlight(BL_DIM);
      } else if (screenAwake) {
        drawCountdown();
        if ((int32_t)(now - screenOffAt) > 0) screenOff();
      }
      break;

    case S_VIEW:                           // while held
      if (!down) { state = S_DISCONNECTED; screenOff(); }
      break;
  }
  delay(5);
}
