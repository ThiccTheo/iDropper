// iDropper: main firmware.
//
// States, transitions and the compromises behind them: docs/states.md. Wiring: docs/wiring.png.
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
#if __has_include("calibration.h")
#include "calibration.h"
#else
#error "No calibration.h: run firmware/calibrate to make one for this unit (docs/build.md)."
#endif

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
const uint8_t  BL_FULL = 255, BL_DIM = 45;                    // backlight PWM, of 255
const uint8_t  JEWEL_ON = 60, JEWEL_DIMMED = 12;              // NeoPixel brightness, of 255
const float    V_EMPTY = 3.50f;     // 0%. Below this the Jewel is out of spec: DRAINED
const float    V_FULL  = 4.15f;     // charging screen: "charged" (or the power switch is OFF; see docs/states.md)
const float    V_NOT_FULL = 4.10f;  // ... until it drops below this: the brighter CHARGED screen pulls the voltage down a little
const float    V_SCREEN = 3.30f;    // screen supply needed before its setup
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
const int NB = cm::BANDS_ALL, NVIS = cm::BANDS_VISIBLE;
float BAND_NM[NVIS];

// Screen colors
const uint16_t BLACK = ST77XX_BLACK, WHITE = ST77XX_WHITE, RED = ST77XX_RED, GREEN = ST77XX_GREEN,
               YELLOW = ST77XX_YELLOW, GRAY = 0x8410, LIGHT = 0xC618, LINE = 0x39E7, FOOT_BG = 0x10A2;

// ---------------- hardware ----------------
Adafruit_ST7789 tft(PIN_CS, PIN_DC, PIN_RST);
Adafruit_AS7343 sensor;
Adafruit_NeoPixel jewel(7, PIN_JEWEL, NEO_GRB + NEO_KHZ800);
Preferences prefs;

// ---------------- saved data (flash) ----------------
// Only the last color is kept, as reflectance. The name and numbers are worked out again at startup.
const uint32_t MAGIC = 0x49445231;   // "IDR1"
struct Saved { uint32_t magic; float refl[NB]; };
Saved saved;

// ---------------- state ----------------
enum State { S_SHOW, S_LIVE, S_CHARGING, S_PEEK, S_LOW, S_LOWSLEEP, S_NAP, S_LOWVIEW };
State state = S_SHOW;
const char *STATE_NAMES[] = {"SHOW", "LIVE", "CHARGING", "PEEK", "LOW_BATTERY", "LOW_SLEEP", "NAP", "LOW_VIEW"};
bool liveGot = false;     // LIVE has taken at least one reading since the press
bool liveGood = false;    // ... and at least one of them was usable, so there is something to save
const char *liveWarn = nullptr;   // why the latest reading isn't usable

struct Color { float refl[NB]; uint8_t r, g, b; float L, A, B; uint32_t name; float dE; };
Color shown;              // the last usable reading: what the screen and the Jewel show

bool sensorOK = false;
bool idle = false, ignoreUntilRelease = false, screenAwake = true;
bool prevDown = false;
uint32_t lastActivity = 0, lastBattery = 0, lastSensorRetry = 0, lastBarRedraw = 0;
uint32_t lowSince = 0, lowUntil = 0, chargeScreenUntil = 0, sleepTicks = 0;
float vbat = 0, sleepStartV = 0;
int shownPct = -1;
bool batteryFull = false;   // the charging screen says CHARGED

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
// LiPo resting-voltage curve in 19 equal steps, scaled so that V_EMPTY reads 0% and V_FULL 100%.
int batteryPercent(float v) {
  static const float V[] = {V_EMPTY, 3.61f, 3.69f, 3.71f, 3.73f, 3.75f, 3.77f, 3.79f, 3.80f, 3.82f,
                            3.84f,   3.85f, 3.87f, 3.91f, 3.95f, 3.98f, 4.02f, 4.08f, 4.11f, V_FULL};
  if (v <= V[0]) return 0;
  if (v >= V[19]) return 100;
  for (int i = 1; i <= 19; i++)
    if (v < V[i]) return min(99, (int)lroundf(100.0f / 19 * (i - 1 + (v - V[i - 1]) / (V[i] - V[i - 1]))));   // 100 is CHARGED
  return 100;
}
bool batteryDead() { return state == S_LOW || state == S_LOWVIEW || state == S_LOWSLEEP; }
// What the screens show: always 100% while it says CHARGED and 0% while it says DRAINED.
int batteryPercent() {
  return batteryFull ? 100 : batteryDead() ? 0 : batteryPercent(vbat);
}

// ---------------- USB (computer only; see docs/states.md) ----------------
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

bool startSensor() {
  Wire.end();
  i2cBusRecover();
  Wire.begin(PIN_SDA, PIN_SCL);
  return sensor.begin() && sensor.setGain((as7343_gain_t)CAL.gain) && sensor.setLEDCurrent(SENSOR_LED_MA) &&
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

void computeColor(const float *refl, Color &c, bool correct = true) {
  memcpy(c.refl, refl, sizeof(c.refl));
  float X, Y, Z;
  cm::reflToXYZ(BAND_NM, refl, NVIS, X, Y, Z);
  if (correct) cm::correctXYZ(CAL, X, Y, Z);
  cm::xyzToSrgb(X, Y, Z, c.r, c.g, c.b);
  cm::xyzToLab(X, Y, Z, c.L, c.A, c.B);
  c.name = nearestName(c.L, c.A, c.B, c.dE);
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

// With the power switch OFF, a USB cable feeds the screen and Jewel only a few mA until their supply is up. Replugged
// quickly, the screen can take all of that and hold the supply near 2 V, where its setup fails and it stays blank.
// Held in reset, it lets the supply rise (about 0.2 s). A charged battery is above this already, so there's no wait.
// After 1.5 s the setup goes ahead anyway: a drained battery can stay below this.
void waitForSupply() {
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW);
  for (uint32_t t0 = millis(); readVbatRaw() < V_SCREEN && millis() - t0 < 1500; ) delay(10);
}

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

// Red at 0%, yellow in the middle, green at 100%. One channel is always full, so no level is dark.
uint16_t lerpRedGreen(int pct) {
  pct = constrain(pct, 0, 100);
  return tft.color565(min(255, 510 * (100 - pct) / 100), min(255, 510 * pct / 100), 0);
}

// ---------------- drawing ----------------
// Layout system, the same on every screen:
//   header (y 0-28):    screen name on the left, battery on the right
//   body   (y 30-290):  one main element (swatch or big battery), then a headline, then gray detail
//   footer (y 292-320): a shaded bar: what the button does, what is wrong, or when the display turns off
// Color screens are left-aligned. Battery screens are centered, across and between header and footer.
// Margins are 12 px. Size-3 text for the main number, size 2 for headlines, size 1 gray for detail.
//
// Nothing that changes in place is erased first, or it would flicker. Text is drawn with its
// background, straight over the old text, in a slot of fixed width.

bool footerDrawn = false;
void clearScreen() {
  tft.fillScreen(BLACK);
  footerDrawn = false;
}

// Word-wraps text into width w at text size 'size', on exactly 'lines' lines. It's drawn over what was
// there, so every line is filled out to width w, unused ones too.
void drawWrapped(int x, int y, int w, const char *text, uint8_t size, uint16_t color, int lines) {
  int perLine = w / (6 * size), lineH = 8 * size + 3;
  tft.setTextSize(size);
  tft.setTextColor(color, BLACK);
  String rest = text;
  for (int n = 0; n < lines; n++) {
    String line;
    if ((int)rest.length() <= perLine) { line = rest; rest = ""; }
    else {
      int cut = rest.lastIndexOf(' ', perLine), hyphen = rest.lastIndexOf('-', perLine - 1) + 1;
      // Break after a hyphen only when breaking at the space leaves too much for the next line.
      if (hyphen > cut && (int)rest.length() - cut - 1 > perLine) cut = hyphen;
      if (cut <= 0) cut = perLine;
      line = rest.substring(0, cut);
      rest = rest.substring(cut);
      rest.trim();
    }
    if (n == lines - 1 && rest.length()) {                  // out of room: end with "..."
      if ((int)line.length() > perLine - 3) line = line.substring(0, perLine - 3);
      line += "...";
    }
    while ((int)line.length() < perLine) line += " ";
    tft.setCursor(x, y + n * lineH);
    tft.print(line);
  }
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

// Red at 0%, green at 100%, gray in between.
uint16_t batteryOutline(int pct) { return pct == 0 ? RED : pct == 100 ? GREEN : LIGHT; }

void drawBattery(int x, int y, int w, int h, int pct, uint16_t fill, uint16_t outline) {
  tft.drawRect(x, y, w, h, outline);
  tft.fillRect(x + w, y + h / 4, 2, h / 2, outline);
  int level = (w - 4) * constrain(pct, 0, 100) / 100;
  tft.fillRect(x + 2, y + 2, level, h - 4, fill);
  tft.fillRect(x + 2 + level, y + 2, w - 4 - level, h - 4, BLACK);
}

void drawHeaderBattery() {
  int pct = batteryPercent();
  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  rightOver(196, 10, 24, buf, 1, LIGHT);
  drawBattery(202, 8, 24, 12, pct, lerpRedGreen(pct), batteryOutline(pct));
  shownPct = pct;
}
void drawHeader(const char *label, uint16_t color) {
  textOver(12, 7, 156, label, 2, color);
  drawHeaderBattery();
  tft.drawFastHLine(12, 28, 216, LINE);
}

void drawFooter(const char *text) {
  if (!footerDrawn) tft.fillRect(0, 292, tft.width(), 28, FOOT_BG);
  footerDrawn = true;
  tft.drawCircle(18, 305, 6, LIGHT);   // the button
  tft.fillCircle(18, 305, 2, LIGHT);
  textOver(32, 302, 204, text, 1, LIGHT, FOOT_BG);
}

// Countdown footers ("Display off in N s") are redrawn each time the whole second changes.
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

// One bar per band, scaled to the tallest, labeled with the band's center wavelength in nm on two
// alternating rows. full = false redraws only the bars.
void drawSpectrum(const float *refl, bool full = true) {
  const int top = 226, bottom = 268, slot = 18, x0 = 12;
  if (full) {
    tft.fillRect(0, 222, tft.width(), 70, BLACK);
    tft.drawFastHLine(12, bottom + 1, 216, LINE);
    for (int i = 0; i < NB; i++) textAt(x0 + i * slot, i % 2 ? 282 : 272, BANDS[i].label, 1, GRAY);
  }
  float mx = 0.01f;
  for (int i = 0; i < NB; i++) mx = fmaxf(mx, refl[i]);
  for (int i = 0; i < NB; i++) {
    int h = (int)((bottom - top) * fmaxf(0, refl[i]) / mx);
    uint8_t r = 110, g = 110, b = 110;
    if (i < NVIS) cm::wavelengthRGB(BANDS[i].nm, r, g, b);
    int x = x0 + i * slot + 2;
    if (bottom - h > top) tft.fillRect(x, top, 14, bottom - h - top, BLACK);   // above the bar
    if (h > 0) tft.fillRect(x, bottom - h, 14, h, tft.color565(r, g, b));
  }
}

// The name has room for two lines (y 152-187). One line sits in the middle of it. The strips cleared
// here are only the ones the new text doesn't cover.
void drawName(const char *name) {
  if (strlen(name) > 18) {
    tft.fillRect(12, 168, 216, 3, BLACK);
    drawWrapped(12, 152, 216, name, 2, WHITE, 2);
  } else {
    tft.fillRect(12, 152, 216, 9, BLACK);
    drawWrapped(12, 161, 216, name, 2, WHITE, 1);
    tft.fillRect(12, 177, 216, 10, BLACK);
  }
}

uint32_t bodyKey = 0xFFFFFFFF;   // color + name last drawn, so unchanged text isn't redrawn
void drawColorBody(const Color &c, bool full = true) {
  uint32_t key = ((uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b) ^ (c.name * 2654435761u);
  drawSpectrum(c.refl, full);
  if (!full && key == bodyKey) return;
  bodyKey = key;
  tft.fillRoundRect(13, 39, 214, 102, 7, tft.color565(c.r, c.g, c.b));   // inside the border
  tft.drawRoundRect(12, 38, 216, 104, 8, LINE);
  drawName(COLOR_NAMES + COLOR_NAME_OFS[c.name]);
  char buf[40];
  snprintf(buf, sizeof(buf), "#%02X%02X%02X", c.r, c.g, c.b);
  textOver(12, 192, 84, buf, 2, WHITE);
  snprintf(buf, sizeof(buf), T_MATCH_FMT, c.dE);
  rightOver(228, 199, 90, buf, 1, GRAY);
  snprintf(buf, sizeof(buf), "RGB %u %u %u", c.r, c.g, c.b);
  textOver(12, 212, 90, buf, 1, LIGHT);
  snprintf(buf, sizeof(buf), "L*a*b* %d %d %d", (int)lroundf(c.L), (int)lroundf(c.A), (int)lroundf(c.B));   // no "-0"
  rightOver(228, 212, 126, buf, 1, LIGHT);
}

// Header and footer while showing the measured color. Without a sensor nothing can be measured: FAILED.
void drawMeasuredStatus() {
  drawHeader(sensorOK ? T_MEASURED : T_FAILED, sensorOK ? GREEN : RED);
  if (idle) drawFooter(T_FOOT_WAKE);       // while dimmed, a press only wakes it
  else drawFooter(sensorOK ? T_FOOT_MEASURED : T_FOOT_NO_SENSOR);
}

void drawColorScreen() {
  clearScreen();
  drawColorBody(shown);
  drawMeasuredStatus();
}

void drawSplash() {
  clearScreen();
  centered(125, T_SPLASH_1, 4, WHITE);                 // iDropper
  for (int i = 0; i < NVIS; i++) {                     // a strip of the 11 visible bands
    uint8_t r, g, b;
    cm::wavelengthRGB(BANDS[i].nm, r, g, b);
    tft.fillRect(44 + i * 14, 171, 12, 4, tft.color565(r, g, b));
  }
  centered(187, T_SPLASH_2, 1, GRAY);                  // Designed by Theo Lee
}

void drawBigBattery(int pct, uint16_t fill, uint16_t outline) {
  tft.drawRoundRect(56, 82, 120, 56, 6, outline);
  tft.drawRoundRect(57, 83, 118, 54, 5, outline);
  tft.fillRoundRect(176, 98, 8, 24, 2, outline);
  int w = 108 * constrain(pct, 0, 100) / 100, end = max(w - 3, 0);
  tft.fillRect(62 + end, 88, 108 - end, 44, BLACK);    // from the fill's rounded end onward
  if (w > 0) tft.fillRoundRect(62, 88, w, 44, 3, fill);
}

// The three lines on every battery screen: what is happening, the power switch, what to do next.
void drawNotes(const char *what, const char *powerSwitch, const char *next) {
  centered(196, what, 1, LIGHT);
  centered(213, powerSwitch, 1, LIGHT);
  centered(230, next, 1, GRAY);
}

int chargeDrawnPct = -1;
// Everything above the footer on the charging screens: title, big battery, %, note. Redrawn whenever
// the % or the title changes, both while counting down and in the view. Charging keeps the
// screen dim and the Jewel off, so the power goes to the battery. Charged is bright, with a green Jewel.
void drawChargingBody(bool force = false) {
  bool full = vbat >= (batteryFull ? V_NOT_FULL : V_FULL);
  bool retitle = force || full != batteryFull;
  batteryFull = full;
  int pct = batteryPercent();
  if (!retitle && pct == chargeDrawnPct) return;
  chargeDrawnPct = pct;
  drawBigBattery(pct, lerpRedGreen(pct), batteryOutline(pct));
  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  int x = (tft.width() - textWidth(buf, 3)) / 2;
  tft.fillRect(84, 154, x - 84, 24, BLACK);             // the slot is as wide as "100%"
  textOver(x, 154, 156 - x, buf, 3, WHITE);
  drawHeader(full ? T_CHG_FULL_TITLE : T_CHG_TITLE, full ? GREEN : YELLOW);
  if (!retitle) return;
  tft.fillRect(0, 190, tft.width(), 100, BLACK);
  drawNotes(full ? T_CHG_FULL_NOTE : T_CHG_NOTE, full ? T_CHG_FULL_SWITCH : T_KEEP_ON, T_CHG_NEXT);
  backlight(full ? BL_FULL : BL_DIM);
  if (full) jewelShow(0, 255, 0, JEWEL_ON);
  else jewelOff();
}

void drawCharging(bool peek) {
  clearScreen();
  drawChargingBody(true);
  if (peek) drawFooter(T_FOOT_PEEK);
  else drawCountdownFooter(T_FOOT_OFF_FMT, chargeScreenUntil, true);
}

// Same pattern as charging: a countdown, then the display goes off; holding the button
// shows it ("Release button to sleep").
void drawLow(bool view = false) {
  clearScreen();
  drawHeader(T_LOW_TITLE, RED);
  drawBigBattery(0, RED, batteryOutline(0));
  centered(154, "0%", 3, WHITE);
  drawNotes(T_LOW_NOTE, T_KEEP_ON, T_LOW_NEXT);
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
  backlight(idle ? BL_DIM : BL_FULL);
  jewelShowColor(shown, idle ? JEWEL_DIMMED : JEWEL_ON);
}

void enterShow() {
  setState(S_SHOW);
  idle = false;
  ignoreUntilRelease = buttonDown;   // a button still held from a previous state doesn't start a reading
  lastActivity = millis();
  screenOn();
  drawColorScreen();
  applyShowBrightness();
}

void enterCharging() {
  setState(S_CHARGING);
  idle = false;
  ignoreUntilRelease = buttonDown;   // ... nor does it cut the message short
  jewelOff();
  if (sensorOK) sensor.enableLED(false);
  screenOn();
  batteryFull = false;
  chargeScreenUntil = millis() + CHARGE_MESSAGE_MS;   // set first: the footer counts down from it
  drawCharging(false);
}

void leaveCharging() {
  batteryFull = false;
  screenOn();
  if (sensorOK) sensor.powerOn(true);    // it may have been powered down in low-battery sleep
  enterShow();
}

void enterLow() {
  setState(S_LOW);
  ignoreUntilRelease = buttonDown;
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
void enterNap() {
  setState(S_NAP);
  jewelOff();
  screenOff();
  if (sensorOK) sensor.powerOn(false);
  sleepTicks = 0;
  Serial.flush();
}

void leaveNap() {
  if (sensorOK) sensor.powerOn(true);
  enterShow();
  // The wake press is used up, so it can't start a measurement.
  delay(40);                               // let the 5 ms button sampler register it
  prevDown = ignoreUntilRelease = buttonDown;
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

  jewel.begin();
  jewelOff();
  waitForSupply();
  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);   // no MISO, so SPI never takes a pin
  tft.init(240, 320);
  tft.setSPISpeed(20000000);
  tft.setRotation(SCREEN_ROTATION);
  drawSplash();
  backlight(BL_FULL);

  prefs.begin("idropper", false);
  bool haveColor = prefs.getBytes("color", &saved, sizeof(saved)) == sizeof(saved) && saved.magic == MAGIC;
  if (!haveColor)   // first startup: white, until the first reading
    for (int i = 0; i < NB; i++) saved.refl[i] = 1.0f;

  sensorOK = startSensor();
  vbat = readVbatRaw();

  // Startup screen for 2 s: long enough to read, and for a computer's USB link to show up.
  uint32_t t0 = millis();
  while (millis() - t0 < 2000) { updateUsb(); delay(20); }
  computeColor(saved.refl, shown, haveColor);   // the first-startup white isn't a reading: nothing to correct
  prevDown = buttonDown;
  Serial.printf("boot: color %d, sensor %d, %.2f V, usb %d\n", haveColor, sensorOK, vbat, usbPresent);

  if (usbPresent) enterCharging();
  else if (vbat < V_EMPTY) enterLow();
  else enterShow();
}

// ---------------- loop ----------------
void loop() {
  uint32_t now = millis();
  bool asleep = state == S_LOWSLEEP || state == S_NAP;
  if (!asleep && now - lastBattery > 500) { lastBattery = now; updateBattery(); }
  if (!asleep) updateUsb();

  bool down = buttonDown;
  bool pressed = down && !prevDown;
  prevDown = down;
  if (pressed) lastActivity = now;
  if (!down) ignoreUntilRelease = false;
  bool held = down && !ignoreUntilRelease;   // a hold counts only on the screen where it started

  // ---- transitions that apply from any state ----
  bool charging = state == S_CHARGING || state == S_PEEK;
  bool low = state == S_LOW || state == S_LOWSLEEP || state == S_LOWVIEW;
  if (usbPresent && !charging && !asleep) {   // includes the DRAINED screen
    if (state == S_LIVE && liveGood) saveColor(shown.refl);
    enterCharging();
    return;
  }
  if (!usbPresent && charging) { leaveCharging(); return; }
  if (!usbPresent && !low && state != S_NAP) {
    if (vbat < V_EMPTY) {
      if (!lowSince) lowSince = now;
      if (now - lowSince > LOW_CONFIRM_MS) {
        if (state == S_LIVE && liveGood) saveColor(shown.refl);
        enterLow();
        return;
      }
    } else lowSince = 0;
  }

  // Sensor missing: retry every 2 s while it could be needed.
  if (!sensorOK && state == S_SHOW && now - lastSensorRetry > 2000) {
    lastSensorRetry = now;
    sensorOK = startSensor();
    if (sensorOK) {
      Serial.println("sensor back");
      drawMeasuredStatus();
    }
  }

  // Battery in the header: re-checked every 3 s on every screen that shows it (idle included),
  // redrawn only when the % changes, so nothing flickers.
  bool hasHeader = screenAwake && (state == S_SHOW || state == S_LIVE || state == S_CHARGING ||
                                   state == S_PEEK || state == S_LOW || state == S_LOWVIEW);
  if (hasHeader && now - lastBarRedraw > 3000) {
    lastBarRedraw = now;
    if (batteryPercent() != shownPct) drawHeaderBattery();
  }

  switch (state) {
    case S_SHOW:
      if (idle) {
        if (pressed) {                     // a press only wakes it up
          idle = false;
          ignoreUntilRelease = true;
          applyShowBrightness();
          drawMeasuredStatus();
        } else if (now - lastActivity > NAP_MS) {
          enterNap();
        }
        break;
      }
      if (pressed && !ignoreUntilRelease) {
        if (!sensorOK) { drawMeasuredStatus(); break; }
        setState(S_LIVE);
        liveGot = liveGood = false;
        liveWarn = nullptr;
        drawHeader(T_MEASURING, YELLOW);
        drawFooter(T_FOOT_MEASURING);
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
        if (liveGood) saveColor(shown.refl);
        setState(S_SHOW);
        lastActivity = now;
        drawMeasuredStatus();
        break;
      }
      float counts[NB], refl[NB];
      uint16_t mx;
      if (!readBands(counts, mx)) {
        sensorOK = false;
        if (liveGood) saveColor(shown.refl);  // keep the stored color in step with the screen
        setState(S_SHOW);
        lastActivity = millis();              // so the message below gets its full 2 min
        drawMeasuredStatus();
        break;
      }
      cm::toReflectance(CAL, counts, refl);
      liveGot = true;
      float peak = 0;
      for (int i = 0; i < NVIS; i++) peak = fmaxf(peak, refl[i]);
      const char *warn = mx >= FULL_SCALE ? T_WARN_BRIGHT          // something brighter than the LED
                       : peak < 0.015f   ? T_WARN_NO_SURFACE      // nothing reflecting the LED
                       : nullptr;
      if (warn != liveWarn) {
        liveWarn = warn;
        drawHeader(warn ? T_FAILED : T_MEASURING, warn ? RED : YELLOW);
        drawFooter(warn ? warn : T_FOOT_MEASURING);
      }
      if (warn) break;                       // the last usable color stays, on the screen and to be saved
      computeColor(refl, shown);
      liveGood = true;
      drawColorBody(shown, false);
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
        jewelOff();
        screenOff();
      }
      if (held) {
        setState(S_PEEK);
        screenOn();
        drawCharging(true);
      }
      break;

    case S_PEEK:
      if (!down) {
        setState(S_CHARGING);
        jewelOff();
        screenOff();
      } else drawChargingBody();                       // % and title stay live
      break;

    case S_LOW:
      if (held) {                                      // hold to keep it on, as on the charging screen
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
      // Light sleep: wakes on the button, or every 2 s to check the battery.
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
      if (ignoreUntilRelease) {                        // still held since before the message, so it would wake
        if (now - lastBattery < 2000) break;           // the XIAO at once: stay awake, but keep checking
        lastBattery = now;
      } else lightNap();
      if (!ignoreUntilRelease && digitalRead(PIN_BTN) == LOW) {
        delay(40);                                     // let the 5 ms button sampler register the press
        prevDown = buttonDown;
        if (buttonDown) {                              // held: show the screen until release
          screenOn();
          drawLow(true);
          backlight(BL_DIM);
          setState(S_LOWVIEW);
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
