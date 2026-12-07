// iDropper: main firmware.
//
// States, transitions and the compromises behind them: states.md. Wiring: docs/wiring.png.
// Board: XIAO_ESP32S3, Tools > USB CDC On Boot: Enabled.
// Libraries: Adafruit ST7789 (pulls in Adafruit GFX), Adafruit AS7343, Adafruit NeoPixel.
// Color names: meodai/color-names (MIT), built into colornames.h by tools/make_colornames.py (repo root).

#include <SPI.h>
#include <Wire.h>
#include <Preferences.h>
#include <Ticker.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Adafruit_AS7343.h>
#include <Adafruit_NeoPixel.h>
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "colornames.h"
#include "color_math.h"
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
const bool     USB_MEANS_CHARGING = true;     // false: ignore USB, to work on the screens while plugged into a computer
const uint32_t IDLE_MS            = 2UL * 60 * 1000;    // no input -> dim
const uint32_t NAP_MS             = 10UL * 60 * 1000;   // no input -> display and Jewel off, light sleep
const uint8_t  BL_FULL = 255, BL_DIM = 45, BL_IDLE = 30;      // backlight PWM, of 255
const uint8_t  JEWEL_ON = 60, JEWEL_DIMMED = 12;              // NeoPixel brightness, of 255
const float    V_EMPTY = 3.50f;     // 0%. Below this the Jewel is out of spec: "charge me"
const float    V_WARN  = 3.65f;     // red battery icon
const float    V_FULL  = 4.15f;     // charging screen: "charged" (or the power switch is OFF; see states.md)
const float    V_RECOVER = 3.70f;   // LOW_SLEEP restarts above this (or on a clear rise after it settles)
const uint32_t LOW_CONFIRM_MS = 5000, LOW_MESSAGE_MS = 10000, CHARGE_MESSAGE_MS = 10000;
const uint16_t SENSOR_LED_MA = 12;
const uint8_t  SCREEN_ROTATION = 2;            // portrait, right side up in the case
const uint16_t FULL_SCALE = 18000;             // AS7343 counts at the library's default timing

// Bands in wavelength order. The first 11 are visible light and make the color; NIR is shown only.
struct Band { as7343_channel_t ch; float nm; const char *label; };
const Band BANDS[] = {
  {AS7343_CHANNEL_F1, 405, "405"}, {AS7343_CHANNEL_F2, 425, "425"}, {AS7343_CHANNEL_FZ, 450, "450"},
  {AS7343_CHANNEL_F3, 475, "475"}, {AS7343_CHANNEL_F4, 515, "515"}, {AS7343_CHANNEL_F5, 550, "550"},
  {AS7343_CHANNEL_FY, 555, "555"}, {AS7343_CHANNEL_FXL, 600, "600"}, {AS7343_CHANNEL_F6, 640, "640"},
  {AS7343_CHANNEL_F7, 690, "690"}, {AS7343_CHANNEL_F8, 745, "745"}, {AS7343_CHANNEL_NIR, 855, "NIR"},
};
const int NB = 12, NVIS = 11;
float BAND_NM[NVIS];

// Screen colors
const uint16_t BLACK = ST77XX_BLACK, WHITE = ST77XX_WHITE, RED = ST77XX_RED, GREEN = ST77XX_GREEN,
               YELLOW = ST77XX_YELLOW, GREY = 0x8410, LIGHT = 0xC618, LINE = 0x39E7, FOOT_BG = 0x10A2;

// ---------------- hardware ----------------
Adafruit_ST7789 tft(PIN_CS, PIN_DC, PIN_RST);
Adafruit_AS7343 sensor;
Adafruit_NeoPixel jewel(7, PIN_JEWEL, NEO_GRB + NEO_KHZ800);
Preferences prefs;

// ---------------- saved data (flash) ----------------
const uint32_t MAGIC = 0x57414E31;   // "WAN1"
struct Cal { uint32_t magic; uint8_t gain; float white[NB]; };
struct Saved { uint32_t magic; float refl[NB]; };
Cal cal;
Saved saved;
bool haveCal = false;

// ---------------- state ----------------
enum State { S_CAL, S_SHOW, S_LIVE, S_CHARGING, S_PEEK, S_LOW, S_LOWSLEEP, S_NAP, S_LOWVIEW };
State state = S_SHOW;
const char *STATE_NAMES[] = {"CALIBRATE", "SHOW", "LIVE", "CHARGING", "PEEK", "LOW_BATTERY", "LOW_SLEEP", "NAP", "LOW_VIEW"};
State napFrom = S_SHOW;   // the screen to return to when a nap ends
bool liveGot = false;     // LIVE has taken at least one reading since the press

enum CalResult { CAL_OK, CAL_DARK, CAL_BRIGHT, CAL_FAIL };

struct Color { float refl[NB]; uint8_t r, g, b; float L, A, B; uint32_t name; float dE; };
Color shown;

bool sensorOK = false;
bool idle = false, ignoreUntilRelease = false, calWaitRelease = false, screenAwake = true;
bool prevDown = false;
uint32_t lastActivity = 0, lastBattery = 0, lastSensorRetry = 0, lastBarRedraw = 0, lastChargeRedraw = 0;
uint32_t lowSince = 0, lowUntil = 0, chargeScreenUntil = 0, sleepTicks = 0;
float vbat = 0, sleepStartV = 0;
int shownPct = -1;
bool shownWarn = false;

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

// ---------------- battery ----------------
float readVbatRaw() {
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_VBAT);
  return mv / 16.0f * 2.0f / 1000.0f;   // x2 undoes the divider
}
void updateBattery() {
  float v = readVbatRaw();
  vbat = (vbat == 0) ? v : vbat * 0.8f + v * 0.2f;   // smooth out the Jewel's load steps
}
// LiPo resting-voltage curve, rescaled so 3.50 V (the cutoff) reads 0%.
int batteryPercent(float v) {
  static const float V[] = {3.50f, 3.61f, 3.69f, 3.71f, 3.73f, 3.75f, 3.77f, 3.79f, 3.80f, 3.82f, 3.84f,
                            3.85f, 3.87f, 3.91f, 3.95f, 3.98f, 4.02f, 4.08f, 4.11f, 4.15f, 4.20f};
  if (v <= V[0]) return 0;
  if (v >= V[20]) return 100;
  for (int i = 1; i <= 20; i++)
    if (v < V[i]) return (int)lroundf(5.0f * (i - 1) + 5.0f * (v - V[i - 1]) / (V[i] - V[i - 1]));
  return 100;
}

// ---------------- USB (computer only; see states.md) ----------------
bool usbPresent = false;
uint32_t usbSeenAt = 0;
void updateUsb() {
  if (!USB_MEANS_CHARGING) { usbPresent = false; return; }
  if (HWCDC::isPlugged()) usbSeenAt = millis();
  // The link check can flap for a few ms, so "gone" means not seen for 1.5 s.
  usbPresent = usbSeenAt != 0 && millis() - usbSeenAt < 1500;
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

bool startSensor(uint8_t gain) {
  Wire.end();
  i2cBusRecover();
  Wire.begin(PIN_SDA, PIN_SCL);
  return sensor.begin() && sensor.setGain((as7343_gain_t)gain) && sensor.setLEDCurrent(SENSOR_LED_MA) &&
         sensor.enableLED(false);
}

// One reading: LED on minus LED off, per band, so room light cancels. About 0.3 s.
bool readBands(float *out, uint16_t &maxLit) {
  uint16_t lit[18], dark[18];
  if (!sensor.enableLED(true)) return false;
  delay(10);
  bool ok = sensor.readAllChannels(lit);
  sensor.enableLED(false);
  if (!ok) return false;
  delay(10);
  if (!sensor.readAllChannels(dark)) return false;
  maxLit = 0;
  for (int i = 0; i < NB; i++) {
    uint16_t l = lit[BANDS[i].ch];
    if (l > maxLit) maxLit = l;
    out[i] = (float)l - (float)dark[BANDS[i].ch];
  }
  return true;
}

// ---------------- color ----------------
uint32_t nearestName(float L, float a, float b, float &dE) {
  int32_t l = lroundf(L * 100), A = lroundf(a * 100), B = lroundf(b * 100);
  int64_t best = INT64_MAX;
  uint32_t bi = 0;
  for (uint32_t i = 0; i < COLOR_COUNT; i++) {
    int32_t dl = COLOR_LAB[i][0] - l, da = COLOR_LAB[i][1] - A, db = COLOR_LAB[i][2] - B;
    int64_t d = (int64_t)dl * dl + (int64_t)da * da + (int64_t)db * db;
    if (d < best) { best = d; bi = i; }
  }
  dE = sqrtf((float)best) / 100.0f;
  return bi;
}

void computeColor(const float *refl, Color &c) {
  memcpy(c.refl, refl, sizeof(c.refl));
  float X, Y, Z;
  cm::reflToXYZ(BAND_NM, refl, NVIS, X, Y, Z);
  cm::xyzToSrgb(X, Y, Z, c.r, c.g, c.b);
  cm::xyzToLab(X, Y, Z, c.L, c.A, c.B);
  c.name = nearestName(c.L, c.A, c.B, c.dE);
}

void countsToRefl(const float *counts, float *refl) {
  for (int i = 0; i < NB; i++) refl[i] = constrain(counts[i] / cal.white[i], 0.0f, 2.0f);
}

void saveColor(const float *refl) {
  saved.magic = MAGIC;
  memcpy(saved.refl, refl, sizeof(saved.refl));
  prefs.putBytes("color", &saved, sizeof(saved));
}

// ---------------- outputs ----------------
void backlight(uint8_t v) { ledcWrite(PIN_BL, v); }

void screenOn() {
  if (!screenAwake) { tft.enableSleep(false); delay(120); screenAwake = true; }
}
void screenOff() {
  backlight(0);
  if (screenAwake) { tft.enableSleep(true); screenAwake = false; }
}

void jewelShow(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness) {   // r, g, b already linear (LED) values
  jewel.setBrightness(brightness);
  jewel.fill(jewel.Color(r, g, b));
  jewel.show();
}
void jewelOff() { jewel.clear(); jewel.show(); }

// The Jewel shows a color's shade, always visibly: hue and saturation are kept, the
// brightest channel is scaled to full, and lightness only sets how strongly it glows
// (35% for black up to 100% for white). Otherwise most real objects look almost off.
void jewelShowColor(const Color &c, uint8_t cap) {
  uint32_t lin = jewel.gamma32(jewel.Color(c.r, c.g, c.b));
  uint8_t r = lin >> 16, g = lin >> 8, b = lin;
  uint8_t m = max(r, max(g, b));
  if (m == 0) { r = g = b = m = 255; }                 // pure black: a dim neutral glow
  float k = 255.0f / m;
  float level = 0.35f + 0.65f * constrain(c.L, 0.0f, 100.0f) / 100.0f;
  jewelShow((uint8_t)lroundf(r * k), (uint8_t)lroundf(g * k), (uint8_t)lroundf(b * k), (uint8_t)lroundf(cap * level));
}

// Plain color, no gamma (the charging view uses this for its red-to-green level).
void jewelShowRaw(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness) {
  jewel.setBrightness(brightness);
  jewel.fill(jewel.Color(r, g, b));
  jewel.show();
}

uint16_t lerpRedGreen(int pct) {
  pct = constrain(pct, 0, 100);
  return tft.color565(255 * (100 - pct) / 100, 255 * pct / 100, 0);
}

// ---------------- drawing ----------------
// Layout system, the same on every screen:
//   header (y 0-28):    screen name on the left, battery on the right
//   body   (y 30-290):  one main element (swatch or big battery), then a headline, then grey detail
//   footer (y 292-320): a shaded bar that always says what the button does right now
// Margins are 12 px. Size-3 text for the main number, size 2 for headlines, size 1 grey for detail.

const char *headerLabel = "";
uint16_t headerColor = WHITE;
const char *calFooter = T_FOOT_CAL_PRESS;

// Word-wraps text into width w at text size 'size', at most maxLines lines. Returns the next free y.
int drawWrapped(int x, int y, int w, const char *text, uint8_t size, uint16_t color, int maxLines) {
  int perLine = w / (6 * size), lineH = 8 * size + 3, lines = 0;
  tft.setTextSize(size);
  tft.setTextColor(color);
  String rest = text;
  while (rest.length() && lines < maxLines) {
    String line;
    if ((int)rest.length() <= perLine) { line = rest; rest = ""; }
    else {
      int cut = rest.lastIndexOf(' ', perLine);
      if (cut <= 0) cut = perLine;
      line = rest.substring(0, cut);
      rest = rest.substring(cut);
      rest.trim();
    }
    if (lines == maxLines - 1 && rest.length()) {           // out of room: end with "..."
      if ((int)line.length() > perLine - 3) line = line.substring(0, perLine - 3);
      line += "...";
    }
    tft.setCursor(x, y + lines * lineH);
    tft.print(line);
    lines++;
  }
  return y + lines * lineH;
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
void rightAt(int xr, int y, const char *s, uint8_t size, uint16_t color) { textAt(xr - textWidth(s, size), y, s, size, color); }

void drawBattery(int x, int y, int w, int h, int pct, uint16_t fill) {
  tft.drawRect(x, y, w, h, LIGHT);
  tft.fillRect(x + w, y + h / 4, 2, h / 2, LIGHT);
  tft.fillRect(x + 2, y + 2, w - 4, h - 4, BLACK);
  tft.fillRect(x + 2, y + 2, (w - 4) * constrain(pct, 0, 100) / 100, h - 4, fill);
}

void drawHeader(const char *label, uint16_t color) {
  headerLabel = label;
  headerColor = color;
  tft.fillRect(0, 0, tft.width(), 29, BLACK);
  textAt(12, 7, label, 2, color);
  int pct = batteryPercent(vbat);
  bool warn = vbat < V_WARN;
  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  rightAt(196, 10, buf, 1, warn ? RED : LIGHT);
  drawBattery(202, 8, 24, 12, pct, warn ? RED : lerpRedGreen(pct));
  tft.drawFastHLine(12, 28, 216, LINE);
  shownPct = pct;
  shownWarn = warn;
}
void refreshHeader() { drawHeader(headerLabel, headerColor); }

void drawFooter(const char *text, uint16_t color = LIGHT);

// Countdown footers ("Off in N s. ...") are redrawn each time the whole second changes.
int countdownShown = -1;
void drawCountdownFooter(const char *fmt, uint32_t until, bool force = false) {
  int32_t left = (int32_t)(until - millis());
  int secs = left <= 0 ? 0 : (int)((left + 999) / 1000);
  if (!force && secs == countdownShown) return;
  countdownShown = secs;
  char buf[40];
  snprintf(buf, sizeof(buf), fmt, secs);
  drawFooter(buf);
}

void drawFooter(const char *text, uint16_t color) {
  tft.fillRect(0, 292, tft.width(), 28, FOOT_BG);
  tft.drawCircle(20, 305, 6, color);   // the button
  tft.fillCircle(20, 305, 2, color);
  textAt(34, 302, text, 1, color);
}

// full = false redraws only what changes (label row and bar heights), so live updates don't flicker.
// warn replaces the "Reflectance" label with a yellow warning (the footer keeps saying what the button does).
void drawSpectrum(const float *refl, const char *warn = nullptr, bool full = true) {
  const int top = 238, bottom = 276, slot = 18, x0 = 12;
  if (full) {
    tft.fillRect(0, 224, tft.width(), 66, BLACK);
    tft.drawFastHLine(12, bottom + 1, 216, LINE);
    const int ticks[] = {0, 6, 9, 11};   // 405, 555, 690 nm and near-infrared
    for (int t : ticks) {
      int w = textWidth(BANDS[t].label, 1);
      textAt(x0 + t * slot + 9 - w / 2, 281, BANDS[t].label, 1, GREY);
    }
  }
  float mx = 0.01f;
  for (int i = 0; i < NB; i++) mx = fmaxf(mx, refl[i]);
  char buf[20];
  snprintf(buf, sizeof(buf), T_PEAK_FMT, (int)lroundf(mx * 100));
  tft.fillRect(0, 224, tft.width(), 10, BLACK);
  textAt(12, 226, warn ? warn : T_SPECTRUM, 1, warn ? YELLOW : GREY);
  rightAt(228, 226, buf, 1, GREY);
  for (int i = 0; i < NB; i++) {
    int h = (int)((bottom - top) * fmaxf(0, refl[i]) / mx);
    uint8_t r = 110, g = 110, b = 110;
    if (i < NVIS) cm::wavelengthRGB(BANDS[i].nm, r, g, b);
    int x = x0 + i * slot + 2;
    if (bottom - h > top) tft.fillRect(x, top, 14, bottom - h - top, BLACK);   // above the bar
    if (h > 0) tft.fillRect(x, bottom - h, 14, h, tft.color565(r, g, b));
  }
}

uint32_t bodyKey = 0xFFFFFFFF;   // color + name last drawn, so unchanged text isn't redrawn
void drawColorBody(const Color &c, const char *warn = nullptr, bool full = true) {
  uint32_t key = ((uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b) ^ (c.name * 2654435761u);
  if (!full && key == bodyKey) { drawSpectrum(c.refl, warn, false); return; }
  bodyKey = key;
  tft.fillRoundRect(12, 38, 216, 104, 8, tft.color565(c.r, c.g, c.b));
  tft.drawRoundRect(12, 38, 216, 104, 8, LINE);
  tft.fillRect(0, 146, tft.width(), 78, BLACK);
  drawWrapped(12, 152, 216, COLOR_NAMES + COLOR_NAME_OFS[c.name], 2, WHITE, 2);
  char buf[40];
  snprintf(buf, sizeof(buf), "#%02X%02X%02X", c.r, c.g, c.b);
  textAt(12, 192, buf, 2, WHITE);
  snprintf(buf, sizeof(buf), T_MATCH_FMT, c.dE);
  rightAt(228, 197, buf, 1, GREY);
  snprintf(buf, sizeof(buf), "RGB %u %u %u", c.r, c.g, c.b);
  textAt(12, 212, buf, 1, LIGHT);
  snprintf(buf, sizeof(buf), "Lab %d %d %d", (int)lroundf(c.L), (int)lroundf(c.A), (int)lroundf(c.B));   // no "-0"
  rightAt(228, 212, buf, 1, LIGHT);
  drawSpectrum(c.refl, warn, full);
}

void drawColorScreen(bool live) {
  tft.fillScreen(BLACK);
  drawHeader(live ? T_LIVE : T_SAVED, live ? RED : GREEN);
  drawColorBody(shown);
  drawFooter(live ? T_FOOT_LIVE : T_FOOT_SAVED);
}

void drawSplash() {
  tft.fillScreen(BLACK);
  centered(126, T_SPLASH_1, 4, WHITE);                 // iDropper
  for (int i = 0; i < NVIS; i++) {                     // a strip of the 11 visible bands
    uint8_t r, g, b;
    cm::wavelengthRGB(BANDS[i].nm, r, g, b);
    tft.fillRect(43 + i * 14, 172, 12, 4, tft.color565(r, g, b));
  }
  centered(188, T_SPLASH_2, 1, GREY);                  // Spectral color picker
  rightAt(228, 10, T_SPLASH_CREDIT, 1, GREY);          // credit, top right (the footer is for the button)
  drawFooter(T_FOOT_SPLASH, GREY);
}

void drawStep(int y, int n, const char *title, const char *sub) {
  tft.fillCircle(24, y + 7, 10, YELLOW);
  tft.setTextSize(2);
  tft.setTextColor(BLACK);
  tft.setCursor(19, y);
  tft.print(n);
  int ny = drawWrapped(44, y, 184, title, 2, WHITE, 2);
  drawWrapped(44, ny + 1, 184, sub, 1, GREY, 2);
}

// title/sub go in the status box; footer is the button action
void drawCalibrate(const char *title, const char *sub, uint16_t color, const char *footer) {
  calFooter = footer;
  tft.fillScreen(BLACK);
  drawHeader(T_CAL_TITLE, YELLOW);
  drawStep(42, 1, T_CAL_STEP1, T_CAL_STEP1_SUB);
  drawStep(104, 2, T_CAL_STEP2, T_CAL_STEP2_SUB);
  tft.drawRoundRect(12, 166, 216, 66, 8, color);
  textAt(24, 178, title, 2, color);
  drawWrapped(24, 200, 192, sub, 1, LIGHT, 2);
  drawWrapped(12, 244, 216, T_CAL_NOTE, 1, GREY, 4);
  drawFooter(footer);
}

void drawBigBattery(int pct, uint16_t fill, uint16_t outline) {
  tft.drawRoundRect(56, 52, 120, 56, 6, outline);
  tft.drawRoundRect(57, 53, 118, 54, 5, outline);
  tft.fillRoundRect(176, 68, 8, 24, 2, outline);
  tft.fillRect(62, 58, 108, 44, BLACK);
  int w = 108 * constrain(pct, 0, 100) / 100;
  if (w > 0) tft.fillRoundRect(62, 58, w, 44, 3, fill);
}

int chargeDrawnPct = -1;
// Everything above the footer on the charging screens: title, big battery, %, note.
// Redrawn whenever the % or the charged state changes (both while counting down and
// in the view), without touching the footer, so the countdown keeps running cleanly.
bool chargeDrawnFull = false;
bool drawChargingBody(bool force = false) {
  int pct = batteryPercent(vbat);
  bool full = vbat >= V_FULL;
  if (!force && pct == chargeDrawnPct && full == chargeDrawnFull) return false;
  chargeDrawnPct = pct;
  chargeDrawnFull = full;
  drawHeader(full ? T_CHG_FULL_TITLE : T_CHG_TITLE, full ? GREEN : WHITE);
  drawBigBattery(pct, lerpRedGreen(pct), LIGHT);
  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  tft.fillRect(0, 118, tft.width(), 30, BLACK);
  centered(124, buf, 3, WHITE);
  tft.fillRect(0, 160, tft.width(), 130, BLACK);
  int y = drawWrapped(12, 166, 216, full ? T_CHG_FULL_NOTE : T_CHG_NOTE, 1, LIGHT, 4) + 8;
  drawWrapped(12, y, 216, T_CHG_UNPLUG, 1, GREY, 2);
  return true;
}

void drawCharging(bool peek) {
  tft.fillScreen(BLACK);
  drawChargingBody(true);
  if (peek) drawFooter(T_FOOT_PEEK);
  else drawCountdownFooter(T_FOOT_OFF_FMT, chargeScreenUntil, true);
}

// Same pattern as charging: a countdown, then the display goes off; holding the button
// shows it ("Release to turn off the display").
void drawLow(bool view = false) {
  tft.fillScreen(BLACK);
  drawHeader(T_LOW_TITLE, RED);
  drawBigBattery(4, RED, RED);
  centered(124, T_LOW_SUB, 2, WHITE);
  int y = drawWrapped(12, 166, 216, T_LOW_NOTE1, 1, LIGHT, 3) + 8;
  drawWrapped(12, y, 216, T_LOW_NOTE2, 1, GREY, 3);
  if (view) drawFooter(T_FOOT_PEEK);
  else drawCountdownFooter(T_FOOT_OFF_FMT, lowUntil, true);
}

// ---------------- state entry ----------------
void setState(State s) {
  state = s;
  lowSince = 0;
  Serial.printf("[%lu] state -> %s  (%.2f V, usb %d)\n", (unsigned long)millis(), STATE_NAMES[s], vbat, usbPresent);
}

void applyShowBrightness() {
  backlight(idle ? BL_IDLE : BL_FULL);
  jewelShowColor(shown, idle ? JEWEL_DIMMED : JEWEL_ON);
}

void enterShow() {
  setState(S_SHOW);
  idle = false;
  ignoreUntilRelease = buttonDown;   // a button still held from a previous state doesn't start a reading
  lastActivity = millis();
  screenOn();
  drawColorScreen(false);
  if (!sensorOK) drawFooter(T_FOOT_NO_SENSOR, RED);
  applyShowBrightness();
}

void enterCal() {
  setState(S_CAL);
  calWaitRelease = buttonDown && sensorOK;
  idle = false;
  ignoreUntilRelease = sensorOK ? false : buttonDown;
  lastActivity = millis();
  jewelOff();
  screenOn();
  backlight(BL_FULL);
  if (!sensorOK) drawCalibrate(T_CHIP_NOSENSOR_T, T_CHIP_NOSENSOR_S, RED, T_FOOT_CAL_NONE);
  else if (calWaitRelease) drawCalibrate(T_CHIP_HELD_T, T_CHIP_HELD_S, YELLOW, T_FOOT_CAL_RELEASE);
  else drawCalibrate(T_CHIP_READY_T, T_CHIP_READY_S, LIGHT, T_FOOT_CAL_PRESS);
}

void enterCharging() {
  setState(S_CHARGING);
  idle = false;
  jewelOff();
  if (sensorOK) sensor.enableLED(false);
  screenOn();
  chargeScreenUntil = millis() + CHARGE_MESSAGE_MS;   // set first: the footer counts down from it
  drawCharging(false);
  backlight(BL_DIM);
  lastChargeRedraw = millis();
}

void leaveCharging() {
  screenOn();
  if (sensorOK) sensor.powerOn(true);    // it may have been powered down in low-battery sleep
  if (!haveCal) {
    enterCal();
    if (buttonDown) {                    // held over from the charging view: not a calibration press
      calWaitRelease = false;
      ignoreUntilRelease = true;
      if (sensorOK) drawCalibrate(T_CHIP_READY_T, T_CHIP_READY_S, LIGHT, T_FOOT_CAL_PRESS);
    }
  } else enterShow();
}

void enterLow() {
  setState(S_LOW);
  jewelOff();
  if (sensorOK) sensor.enableLED(false);
  screenOn();
  lowUntil = millis() + LOW_MESSAGE_MS;               // set first: the footer counts down from it
  drawLow();
  backlight(BL_DIM);
}

void goLowSleep() {
  setState(S_LOWSLEEP);
  screenOff();
  if (sensorOK) sensor.powerOn(false);
  sleepStartV = readVbatRaw();
  sleepTicks = 0;
  Serial.flush();
}

// One light-sleep nap: wakes on the button (any length of press) or after 2 s.
void lightNap() {
  esp_sleep_enable_timer_wakeup(2000000);
  gpio_wakeup_enable((gpio_num_t)PIN_BTN, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_light_sleep_start();
  gpio_wakeup_disable((gpio_num_t)PIN_BTN);
  delayMicroseconds(300);   // let the pull-up settle after waking
}

// ---------------- nap: forgotten power switch ----------------
// After NAP_MS without input the display and Jewel go off and the XIAO light-sleeps,
// so a power switch left ON lasts days instead of hours. A press wakes it (and does nothing else).
void enterNap(State from) {
  napFrom = from;
  setState(S_NAP);
  jewelOff();
  screenOff();
  if (sensorOK) sensor.powerOn(false);
  sleepTicks = 0;
  Serial.flush();
}

void leaveNap() {
  if (sensorOK) sensor.powerOn(true);
  if (napFrom == S_CAL) enterCal();
  else enterShow();
  // The wake press is used up: wait for the release, so it can't start a measurement.
  while (digitalRead(PIN_BTN) == LOW) delay(10);
  delay(80);
  if (napFrom == S_CAL && sensorOK && calWaitRelease)   // enterCal saw the held wake press
    drawCalibrate(T_CHIP_READY_T, T_CHIP_READY_S, LIGHT, T_FOOT_CAL_PRESS);
  calWaitRelease = false;
  ignoreUntilRelease = false;
  prevDown = buttonDown;
  lastActivity = millis();
}

// ---------------- calibration ----------------
CalResult runCalibration() {
  uint8_t g = haveCal ? cal.gain : (uint8_t)AS7343_GAIN_16X;
  float counts[NB];
  uint16_t mx = 0;
  // Pick a gain that puts white at 25-85% of full scale.
  uint8_t measured = g;
  for (int tries = 0; tries < 8; tries++) {
    if (!sensor.setGain((as7343_gain_t)g)) return CAL_FAIL;
    if (!readBands(counts, mx)) return CAL_FAIL;
    measured = g;
    if (mx >= FULL_SCALE * 0.85f && g > 0) { g--; continue; }
    if (mx < FULL_SCALE * 0.25f && g < (uint8_t)AS7343_GAIN_2048X) { g++; continue; }
    break;
  }
  g = measured;   // the sensor is still at this gain, and the counts belong to it
  if (mx >= FULL_SCALE * 0.85f && g == 0) return CAL_BRIGHT;   // saturated even at the lowest gain
  float minVis = counts[0];
  for (int i = 1; i < NVIS; i++) minVis = fminf(minVis, counts[i]);
  if (minVis < 200) return CAL_DARK;   // not looking at a lit white surface
  cal.magic = MAGIC;
  cal.gain = g;
  for (int i = 0; i < NB; i++) cal.white[i] = fmaxf(counts[i], 1.0f);
  prefs.putBytes("cal", &cal, sizeof(cal));
  haveCal = true;
  float refl[NB];
  for (int i = 0; i < NB; i++) refl[i] = 1.0f;   // the white card becomes the saved color
  saveColor(refl);
  computeColor(refl, shown);
  Serial.printf("calibrated at gain %u, white max %u counts\n", g, mx);
  return CAL_OK;
}

// ---------------- setup ----------------
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);   // never wait on the serial port when nothing is listening
#endif
  pinMode(PIN_BTN, INPUT_PULLUP);
  gpio_sleep_sel_dis((gpio_num_t)PIN_BTN);   // keep the pull-up during light sleep (button wake)
  buttonTicker.attach_ms(5, pollButton);
  ledcAttach(PIN_BL, 5000, 8);
  backlight(0);
  for (int i = 0; i < NVIS; i++) BAND_NM[i] = BANDS[i].nm;

  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);   // no MISO, so SPI never takes a pin
  tft.init(240, 320);
  tft.setSPISpeed(20000000);
  tft.setRotation(SCREEN_ROTATION);
  jewel.begin();
  jewelOff();
  drawSplash();
  backlight(BL_FULL);

  bool heldAtBoot = digitalRead(PIN_BTN) == LOW;

  prefs.begin("wand", false);   // storage name from early builds; changing it would drop saved calibrations
  haveCal = prefs.getBytes("cal", &cal, sizeof(cal)) == sizeof(cal) && cal.magic == MAGIC &&
            cal.gain <= (uint8_t)AS7343_GAIN_2048X;   // a corrupt record means "not calibrated"
  bool haveColor = prefs.getBytes("color", &saved, sizeof(saved)) == sizeof(saved) && saved.magic == MAGIC;
  if (!haveColor)
    for (int i = 0; i < NB; i++) saved.refl[i] = 1.0f;

  sensorOK = startSensor(haveCal ? cal.gain : (uint8_t)AS7343_GAIN_16X);
  vbat = readVbatRaw();

  // Startup screen for 2 s: long enough to read and to press for calibration,
  // and it gives a computer's USB link time to show up.
  uint32_t t0 = millis();
  while (millis() - t0 < 2000) { updateUsb(); delay(20); }
  heldAtBoot |= buttonDown;   // pressing during the startup screen ("Hold now to calibrate") counts too
  computeColor(saved.refl, shown);
  prevDown = buttonDown;
  Serial.printf("boot: cal %d, color %d, sensor %d, %.2f V, usb %d, held %d\n", haveCal, haveColor, sensorOK, vbat,
                usbPresent, heldAtBoot);

  if (usbPresent) enterCharging();
  else if (vbat < V_EMPTY) enterLow();
  else if (!haveCal || heldAtBoot) enterCal();
  else enterShow();
}

// ---------------- loop ----------------
void loop() {
  uint32_t now = millis();
  bool asleep = state == S_LOWSLEEP || state == S_NAP;
  if (!asleep && now - lastBattery > 500) { lastBattery = now; updateBattery(); }
  if (!asleep) updateUsb();

  bool down = buttonDown;
  bool pressed = down && !prevDown, released = !down && prevDown;
  prevDown = down;
  if (pressed) lastActivity = now;

  // ---- transitions that apply from any state ----
  bool charging = state == S_CHARGING || state == S_PEEK;
  bool low = state == S_LOW || state == S_LOWSLEEP || state == S_LOWVIEW;
  if (usbPresent && !charging && !asleep) {   // includes the "charge me" message
    if (state == S_LIVE) saveColor(shown.refl);
    enterCharging();
    return;
  }
  if (!usbPresent && charging) { leaveCharging(); return; }
  if (!usbPresent && !low && state != S_NAP) {
    if (vbat < V_EMPTY) {
      if (!lowSince) lowSince = now;
      if (now - lowSince > LOW_CONFIRM_MS) {
        if (state == S_LIVE) saveColor(shown.refl);
        enterLow();
        return;
      }
    } else lowSince = 0;
  }

  // Sensor missing: retry every 2 s while it could be needed.
  if (!sensorOK && (state == S_CAL || state == S_SHOW) && now - lastSensorRetry > 2000) {
    lastSensorRetry = now;
    sensorOK = startSensor(haveCal ? cal.gain : (uint8_t)AS7343_GAIN_16X);
    if (sensorOK) {
      Serial.println("sensor back");
      if (state == S_CAL) {
        calWaitRelease = false;              // only a fresh press and release measures
        ignoreUntilRelease = buttonDown;
        drawCalibrate(T_CHIP_BACK_T, T_CHIP_BACK_S, GREEN, T_FOOT_CAL_PRESS);
      }
      else drawFooter(T_FOOT_SAVED);
      if (idle) drawFooter(T_FOOT_WAKE);   // still dimmed: the next press only wakes it
    }
  }

  // Battery in the header: re-checked every 3 s on every screen that shows it (idle included),
  // redrawn only when the % or the warning color changes, so nothing flickers.
  bool hasHeader = screenAwake && (state == S_SHOW || state == S_LIVE || state == S_CAL ||
                                   state == S_CHARGING || state == S_PEEK || state == S_LOW || state == S_LOWVIEW);
  if (hasHeader && now - lastBarRedraw > 3000) {
    lastBarRedraw = now;
    if (batteryPercent(vbat) != shownPct || (vbat < V_WARN) != shownWarn) refreshHeader();
  }

  switch (state) {
    case S_CAL:
      if (idle) {                                    // first press only wakes the screen
        if (pressed) { idle = false; ignoreUntilRelease = true; backlight(BL_FULL); drawFooter(calFooter); }
        else if (now - lastActivity > NAP_MS) enterNap(S_CAL);
        break;
      }
      if (ignoreUntilRelease) { if (!down) ignoreUntilRelease = false; break; }
      if (!calWaitRelease && now - lastActivity > IDLE_MS) {
        idle = true;
        backlight(BL_IDLE);
        const char *keep = calFooter;
        drawFooter(T_FOOT_WAKE);
        calFooter = keep;
        break;
      }
      if (!sensorOK) break;
      if (calWaitRelease) {
        if (!down) {
          drawCalibrate(T_CHIP_MEAS_T, T_CHIP_MEAS_S, YELLOW, T_FOOT_CAL_WAIT);
          CalResult r = runCalibration();
          calWaitRelease = false;
          if (r == CAL_OK) {
            drawCalibrate(T_CHIP_DONE_T, T_CHIP_DONE_S, GREEN, T_FOOT_CAL_DONE);
            delay(1200);
            enterShow();
          } else if (r == CAL_DARK || r == CAL_BRIGHT) {
            if (haveCal) sensor.setGain((as7343_gain_t)cal.gain);   // the search changed it; keep the old reference valid
            if (r == CAL_DARK) drawCalibrate(T_CHIP_DARK_T, T_CHIP_DARK_S, RED, T_FOOT_CAL_PRESS);
            else drawCalibrate(T_CHIP_BRIGHT_T, T_CHIP_BRIGHT_S, RED, T_FOOT_CAL_PRESS);
          } else {
            sensorOK = false;
            drawCalibrate(T_CHIP_LOST_T, T_CHIP_LOST_S, RED, T_FOOT_CAL_NONE);
          }
        }
      } else if (down) {
        calWaitRelease = true;
        drawCalibrate(T_CHIP_PRESSED_T, T_CHIP_PRESSED_S, YELLOW, T_FOOT_CAL_RELEASE);
      }
      break;

    case S_SHOW:
      if (released) ignoreUntilRelease = false;
      if (idle) {
        if (pressed) {                     // a press only wakes it up
          idle = false;
          ignoreUntilRelease = true;
          applyShowBrightness();
          drawFooter(sensorOK ? T_FOOT_SAVED : T_FOOT_NO_SENSOR, sensorOK ? LIGHT : RED);
        } else if (now - lastActivity > NAP_MS) {
          enterNap(S_SHOW);
        }
        break;
      }
      if (pressed && !ignoreUntilRelease) {
        if (!sensorOK) { drawFooter(T_FOOT_NO_SENSOR, RED); break; }
        setState(S_LIVE);
        liveGot = false;
        drawHeader(T_LIVE, RED);
        drawFooter(T_FOOT_LIVE);
        break;
      }
      if (now - lastActivity > IDLE_MS) {
        idle = true;
        applyShowBrightness();
        drawFooter(T_FOOT_WAKE);
      }
      break;

    case S_LIVE: {
      if (!down && liveGot) {   // a tap shorter than one reading still gets its reading first
        saveColor(shown.refl);
        setState(S_SHOW);
        lastActivity = now;
        drawHeader(T_SAVED, GREEN);
        drawSpectrum(shown.refl, nullptr, false);   // clear any live warning
        drawFooter(T_FOOT_SAVED);
        break;
      }
      float counts[NB], refl[NB];
      uint16_t mx;
      if (!readBands(counts, mx)) {
        sensorOK = false;
        if (liveGot) saveColor(shown.refl);   // keep the stored color in step with the screen
        setState(S_SHOW);
        drawHeader(T_SAVED, GREEN);
        drawSpectrum(shown.refl, nullptr, false);
        drawFooter(T_FOOT_SENSOR_LOST, RED);
        break;
      }
      countsToRefl(counts, refl);
      computeColor(refl, shown);
      liveGot = true;
      {
        float peak = 0;
        for (int i = 0; i < NVIS; i++) peak = fmaxf(peak, refl[i]);
        const char *warn = mx >= FULL_SCALE ? T_WARN_BRIGHT          // something brighter than the LED
                         : peak < 0.015f   ? T_WARN_NO_SURFACE      // nothing reflecting the LED
                         : nullptr;
        drawColorBody(shown, warn, false);
      }
      jewelShowColor(shown, JEWEL_ON);
      Serial.printf("%02X%02X%02X  %s  dE %.1f\n", shown.r, shown.g, shown.b, COLOR_NAMES + COLOR_NAME_OFS[shown.name],
                    shown.dE);
      break;
    }

    case S_CHARGING:
      if (chargeScreenUntil && screenAwake) {
        drawChargingBody();                            // % and title stay live during the countdown
        drawCountdownFooter(T_FOOT_OFF_FMT, chargeScreenUntil);
      }
      if (chargeScreenUntil && (int32_t)(now - chargeScreenUntil) > 0) {
        chargeScreenUntil = 0;
        screenOff();
      }
      if (down) {
        setState(S_PEEK);
        screenOn();
        drawCharging(true);
        backlight(BL_DIM);
        {
          int pct = batteryPercent(vbat);   // Jewel: red at empty -> green at full
          jewelShowRaw(255 * (100 - pct) / 100, 255 * pct / 100, 0, JEWEL_DIMMED);
        }
        lastChargeRedraw = now;
      }
      break;

    case S_PEEK:
      if (!down) {
        setState(S_CHARGING);
        jewelOff();
        screenOff();
      } else if (drawChargingBody()) {                 // % or charged state changed
        int pct = chargeDrawnPct;
        jewelShowRaw(255 * (100 - pct) / 100, 255 * pct / 100, 0, JEWEL_DIMMED);
      }
      break;

    case S_LOW:
      if (down) {                                      // hold to keep it on, as on the charging screen
        setState(S_LOWVIEW);
        drawFooter(T_FOOT_PEEK);
        break;
      }
      drawCountdownFooter(T_FOOT_OFF_FMT, lowUntil);
      if ((int32_t)(now - lowUntil) > 0) goLowSleep();
      break;

    case S_LOWVIEW:
      if (!down) goLowSleep();                         // release: display off
      break;

    case S_NAP:
      // Light sleep in 250 ms naps: wake up to check the button and, every 2 s, the battery.
      // A wall charger can stay connected meanwhile (charging is hardware); computer USB is
      // noticed after the next press.
      lightNap();
      if (digitalRead(PIN_BTN) == LOW) { leaveNap(); break; }
      vbat = readVbatRaw();
      if (vbat < V_EMPTY) { if (sensorOK) sensor.powerOn(true); enterLow(); }
      break;

    case S_LOWSLEEP:
      // Light sleep; wakes on the button or every 2 s to check the battery. A resting LiPo
      // creeps back up by itself after the load is removed, so the "rising = charging" baseline
      // is taken only after 60 s asleep.
      lightNap();
      if (digitalRead(PIN_BTN) == LOW) {
        delay(40);                                     // let the 5 ms button sampler register the press
        prevDown = buttonDown;
        if (buttonDown) {                              // held: show the screen until release
          screenOn();
          drawLow(true);
          backlight(BL_DIM);
          setState(S_LOWVIEW);
        } else {
          enterLow();                                  // a very short tap: show it with the countdown
        }
        break;
      }
      {
        float v = readVbatRaw();
        sleepTicks++;
        if (sleepTicks == 30) sleepStartV = v;                           // 60 s in
        if (v > V_RECOVER || (sleepTicks > 30 && v > sleepStartV + 0.10f)) ESP.restart();   // being charged
      }
      break;
  }
  if (state != S_LIVE) delay(5);   // static screens: no need to spin at full speed
}
