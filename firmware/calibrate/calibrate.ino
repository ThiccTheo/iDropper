// iDropper calibration. Measures the 24 patches of a ColorChecker Classic, works out this
// unit's correction, and prints it as a finished calibration.h for the main firmware.
//
// 1. Upload this sketch, and keep the computer connected from start to finish: it powers the
//    session and receives the result, so there is no battery handling here.
// 2. Measure each patch the screen asks for.
// 3. Open the Serial Monitor (115200), press the button to print, and save the output as
//    firmware/idropper/calibration.h. Then upload firmware/idropper.
//
// Needs the full-size card: the tip is 20.2 mm across and has to sit inside one patch.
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
const int PIN_SDA   = D9;   // sensor
const int PIN_SCL   = D10;  // sensor

// ---------------- settings ----------------
// The LED current, timing and band order must match firmware/idropper.
const uint16_t SENSOR_LED_MA = 12;
const uint16_t FULL_SCALE    = 18000;                   // AS7343 counts at the library's default timing
const int      READINGS      = 6;                       // averaged per patch, about 2 s
const float    BAD_PATCH     = 15;                      // a worst patch over this dE was probably mismeasured
const uint32_t HOLD_MS       = 1000;                    // a press this long is a hold
const uint32_t IDLE_MS       = 2UL * 60 * 1000;         // no input -> dim
const uint8_t  BL_FULL = 255, BL_IDLE = 30;             // backlight PWM, of 255
const size_t   PRINT_SIZE    = 4096;                    // room for one printout, about 3.7 KB
const uint8_t  SCREEN_ROTATION = 2;                     // portrait, right side up in the case

const as7343_channel_t CHANNELS[cm::BANDS_ALL] = {
  AS7343_CHANNEL_F1, AS7343_CHANNEL_F2, AS7343_CHANNEL_FZ, AS7343_CHANNEL_F3, AS7343_CHANNEL_F4, AS7343_CHANNEL_F5,
  AS7343_CHANNEL_FY, AS7343_CHANNEL_FXL, AS7343_CHANNEL_F6, AS7343_CHANNEL_F7, AS7343_CHANNEL_F8, AS7343_CHANNEL_NIR,
};
const float BAND_NM[cm::BANDS_VISIBLE] = {405, 425, 450, 475, 515, 550, 555, 600, 640, 690, 745};

// White goes first, because it sets the sensor gain for all the others.
const int WHITE_PATCH = 18;
const uint32_t GREYS = 0x3FUL << fit::FIRST_GREY;   // the six greys, as bits of Session.done
const int ORDER[fit::PATCHES] = {18, 19, 20, 21, 22, 23, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};

const uint16_t BLACK = ST77XX_BLACK, WHITE = ST77XX_WHITE, RED = ST77XX_RED, GREEN = ST77XX_GREEN,
               YELLOW = ST77XX_YELLOW, GREY = 0x8410, LIGHT = 0xC618, LINE = 0x39E7, FOOT_BG = 0x10A2;

// ---------------- hardware ----------------
Adafruit_ST7789 tft(PIN_CS, PIN_DC, PIN_RST);
Adafruit_AS7343 sensor;
Adafruit_NeoPixel jewel(7, PIN_JEWEL, NEO_GRB + NEO_KHZ800);
Preferences prefs;

// ---------------- saved data (flash) ----------------
// Written after every patch, so a reset or a loose cable doesn't lose the session.
const uint32_t MAGIC = 0x43433234;   // "CC24"
const uint32_t ALL_DONE = (1UL << fit::PATCHES) - 1;
struct Session { uint32_t magic, done; uint8_t gain; float counts[fit::PATCHES][cm::BANDS_ALL]; };
Session session;                     // done has one bit per patch

// ---------------- state ----------------
enum State { S_READY, S_PRESSED, S_MEASURING, S_NO_SENSOR, S_RESULT, S_RESULT_PRESSED, S_IDLE };
State state = S_READY;
State wakeTo = S_READY;   // the state to return to from S_IDLE

enum Outcome { MEASURED, LOST, TOO_BRIGHT, OVER_WHITE, NOT_WHITE, MOVED };   // of measuring one patch

int current = 0;          // the patch being asked for, or -1 on the result screen
int last = -1;            // the patch just measured, shown under the status box, or -1
bool redoing = false;     // current is a patch of a finished set, being measured again
bool fitOK = false;
cm::Calibration result;
fit::Score score;

struct Chip { const char *title; char sub[80]; uint16_t color; const char *footer; };
Chip chip;                // the status box and footer

bool sensorOK = false, ignoreUntilRelease = false, prevDown = false;
uint32_t lastActivity = 0, pressedAt = 0, lastSensorRetry = 0;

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

// Picks the gain that puts the white patch at 25-85% of full scale.
Outcome findGain() {
  float counts[cm::BANDS_ALL];
  uint16_t mx = 0, room = 0;
  uint8_t g = session.gain;
  for (int tries = 0; tries < 13; tries++) {
    if (!sensor.setGain((as7343_gain_t)g) || !readBands(counts, mx, room)) return LOST;
    session.gain = g;
    if (mx >= FULL_SCALE * 0.85f) {
      if (g == 0) return TOO_BRIGHT;
      g--;
    } else if (mx < FULL_SCALE * 0.25f && g < (uint8_t)AS7343_GAIN_2048X) {
      g++;
    } else break;
  }
  return MEASURED;
}

Outcome measurePatch(int patch) {
  bool first = (session.done & ~(1UL << WHITE_PATCH)) == 0;
  if (patch == WHITE_PATCH && first) {        // later re-measurements keep the gain the others were taken at
    Outcome o = findGain();
    if (o != MEASURED) return o;
  }
  float sum[cm::BANDS_ALL] = {}, lo = INFINITY, hi = -INFINITY;
  for (int n = 0; n < READINGS; n++) {
    float counts[cm::BANDS_ALL];
    uint16_t mx = 0, room = 0;
    if (!readBands(counts, mx, room)) return LOST;
    // Too much light: from the room, or from a patch that reflects more than "White" did.
    if (mx >= FULL_SCALE) return patch == WHITE_PATCH || room > FULL_SCALE / 4 ? TOO_BRIGHT : OVER_WHITE;
    for (int i = 0; i < cm::BANDS_ALL; i++) sum[i] += counts[i] / READINGS;
    float t = visibleTotal(counts);
    lo = fminf(lo, t);
    hi = fmaxf(hi, t);
  }
  if (patch == WHITE_PATCH)
    for (int i = 0; i < cm::BANDS_VISIBLE; i++) if (sum[i] < 200) return NOT_WHITE;
  float total = visibleTotal(sum);
  float white = patch == WHITE_PATCH ? total : visibleTotal(session.counts[WHITE_PATCH]);
  if (hi - lo > fmaxf(0.03f * total, 0.005f * white)) return MOVED;
  memcpy(session.counts[patch], sum, sizeof(sum));
  session.done |= 1UL << patch;
  saveSession();
  return MEASURED;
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

// A first look at a reading, before there is a matrix: good enough to spot a wrong patch. Uses
// the white patch alone until all six greys are in, then the greys, which remove stray light too.
uint16_t roughColor(int patch, double *lab) {
  cm::Calibration c = {};
  if ((session.done & GREYS) != GREYS || !fit::fitGreys(session.counts, -1, c))
    for (int i = 0; i < cm::BANDS_ALL; i++) {
      c.scale[i] = fit::GREY[0][i] / session.counts[WHITE_PATCH][i];
      c.offset[i] = 0;
    }
  float refl[cm::BANDS_ALL], X, Y, Z;
  cm::toReflectance(c, session.counts[patch], refl);
  cm::reflToXYZ(BAND_NM, refl, cm::BANDS_VISIBLE, X, Y, Z);
  double xyz[3] = {X, Y, Z};
  fit::toLab(xyz, lab);
  uint8_t r, g, b;
  cm::xyzToSrgb(X, Y, Z, r, g, b);
  return tft.color565(r, g, b);
}

// True when the reading doesn't fit the patch. Each grey must be clearly darker than the one before
// it, and no other patch of the card may fit at least twice as well. While the greys are still being
// measured, stray light makes dark ones look lighter, so there only their color is compared: a grey
// should have almost none.
bool looksWrong(int patch, const double *lab) {
  if (patch > WHITE_PATCH && visibleTotal(session.counts[patch]) > 0.9f * visibleTotal(session.counts[patch - 1]))
    return true;
  bool greysDone = (session.done & GREYS) == GREYS;
  double own = 0, best = INFINITY;
  for (int p = 0; p < fit::PATCHES; p++) {
    double t[3];
    trueLab(p, t);
    double d = sqrt((greysDone ? sq(t[0] - lab[0]) : 0) + sq(t[1] - lab[1]) + sq(t[2] - lab[2]));
    if (p == patch) own = d;
    else if (d < best) best = d;
  }
  return own > 15 && (!greysDone || best < 0.5 * own);
}

void backlight(uint8_t v) { ledcWrite(PIN_BL, v); }

// ---------------- drawing ----------------
// The main firmware's layout: header (screen name, progress), body, and a footer that always says
// what the button does. The body is the card, the patch, the status box, then the last reading.
//
// Nothing that changes in place is erased first, or it would flicker. Text is drawn with its
// background, straight over the old text, in a slot of fixed width.

bool footerDrawn = false;
void clearScreen() {
  tft.fillScreen(BLACK);
  footerDrawn = false;
}

// Word-wraps text into width w at text size 'size', at most maxLines lines. Returns the next free y.
// over = true draws it over what was there: every line is filled out to width w, unused ones too.
int drawWrapped(int x, int y, int w, const char *text, uint8_t size, uint16_t color, int maxLines, bool over = false) {
  int perLine = w / (6 * size), lineH = 8 * size + 3, lines = 0;
  tft.setTextSize(size);
  if (over) tft.setTextColor(color, BLACK);
  else tft.setTextColor(color);
  String rest = text;
  while ((rest.length() || over) && lines < maxLines) {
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
    while (over && (int)line.length() < perLine) line += " ";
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

// Text over what was there, in a slot w wide: from x, or ending at xr. The rest of the slot is cleared.
void textOver(int x, int y, int w, const char *s, uint8_t size, uint16_t color, uint16_t bg = BLACK) {
  int used = strlen(s) * 6 * size;
  tft.setTextSize(size);
  tft.setTextColor(color, bg);
  tft.setCursor(x, y);
  tft.print(s);
  if (used < w) tft.fillRect(x + used, y, w - used, 8 * size, bg);
}
void rightOver(int xr, int y, int w, const char *s, uint8_t size, uint16_t color) {
  int used = strlen(s) * 6 * size;
  if (used < w) tft.fillRect(xr - w, y, w - used, 8 * size, BLACK);
  textOver(xr - used, y, used, s, size, color);
}

void drawHeader(const char *label, uint16_t color) {
  textOver(12, 7, 156, label, 2, color);
  tft.drawFastHLine(12, 28, 216, LINE);
}

void drawFooter(const char *text, uint16_t color = LIGHT) {
  if (!footerDrawn) tft.fillRect(0, 292, tft.width(), 28, FOOT_BG);
  footerDrawn = true;
  tft.drawCircle(20, 305, 6, color);   // the button
  tft.fillCircle(20, 305, 2, color);
  textOver(34, 302, 204, text, 1, color, FOOT_BG);
}

void drawSplash(bool progress) {
  clearScreen();
  centered(125, T_SPLASH_1, 4, WHITE);
  for (int i = 0; i < cm::BANDS_VISIBLE; i++) {        // a strip of the 11 visible bands
    uint8_t r, g, b;
    cm::wavelengthRGB(BAND_NM[i], r, g, b);
    tft.fillRect(44 + i * 14, 171, 12, 4, tft.color565(r, g, b));
  }
  centered(187, T_SPLASH_2, 1, GREY);
  if (progress) drawFooter(T_FOOT_SPLASH, GREY);
}

// What the screen shows now, so moving on redraws only what changed.
struct Drawn { bool asking; int framed, last; uint32_t done; } drawn;

// The card as it lies in front of you: filled = measured, outlined = to do, white frame = this one.
void drawPatch(int p, bool framed) {
  int x = 12 + (p % 6) * 36, y = 34 + (p / 6) * 23;
  uint16_t c = trueColor(p), frame = framed ? WHITE : BLACK;
  tft.drawRect(x, y, 36, 23, frame);
  tft.drawRect(x + 1, y + 1, 34, 21, frame);
  tft.drawRect(x + 4, y + 4, 28, 15, c);
  tft.fillRect(x + 5, y + 5, 26, 13, session.done & (1UL << p) ? c : BLACK);
}

void setChip(const char *title, const char *sub, uint16_t color, const char *footer) {
  chip.title = title;
  snprintf(chip.sub, sizeof(chip.sub), "%s", sub);
  chip.color = color;
  chip.footer = footer;
}

void drawChip() {
  tft.drawRoundRect(12, 166, 216, 66, 8, chip.color);
  textOver(24, 178, 192, chip.title, 2, chip.color);
  drawWrapped(24, 200, 192, chip.sub, 1, LIGHT, 2, true);
  drawFooter(chip.footer);
}

// Draws the screen for the current patch, or the result. Between two patches only the differences are
// drawn. fresh = true starts from an empty screen.
void drawScreen(bool fresh = false) {
  char buf[40];
  bool asking = current >= 0, all = fresh || !asking || !drawn.asking;
  bool bad = fitOK && score.worst > BAD_PATCH;
  int framed = asking ? current : fitOK ? score.worstPatch : -1;
  if (all) {
    clearScreen();
    if (asking) drawHeader(T_CAL_TITLE, YELLOW);
    else drawHeader(!fitOK ? T_RES_NONE_TITLE : bad ? T_RES_BAD_TITLE : T_RES_TITLE, !fitOK ? RED : bad ? YELLOW : GREEN);
  }
  if (all || session.done != drawn.done) {
    snprintf(buf, sizeof(buf), T_COUNT_FMT, __builtin_popcount(session.done), fit::PATCHES);
    rightOver(228, 10, 30, buf, 1, LIGHT);
  }
  for (int p = 0; p < fit::PATCHES; p++)
    if (all || ((session.done ^ drawn.done) & (1UL << p)) || (p == framed) != (p == drawn.framed)) drawPatch(p, p == framed);

  if (asking && (all || framed != drawn.framed)) {
    textOver(12, 132, 216, fit::CARD[current].name, 2, WHITE);
    snprintf(buf, sizeof(buf), T_CAL_POSITION_FMT, current / 6 + 1, current % 6 + 1);
    textOver(12, 151, 216, buf, 1, GREY);
  }
  if (asking && (all || last != drawn.last)) {
    if (last >= 0) {                                   // what the card says, and what was read
      double lab[3];
      if (!all && drawn.last < 0) tft.fillRect(12, 238, 216, 50, BLACK);   // the note was here
      tft.fillRect(12, 240, 106, 32, trueColor(last));
      tft.fillRect(122, 240, 106, 32, roughColor(last, lab));
      textAt(12, 277, T_CAL_CARD, 1, GREY);
      textAt(122, 277, T_CAL_READING, 1, GREY);
    } else {
      if (!all) tft.fillRect(12, 238, 216, 50, BLACK);
      drawWrapped(12, 244, 216, T_CAL_NOTE, 1, GREY, 4);
    }
  }
  if (!asking) {
    snprintf(buf, sizeof(buf), T_RES_ERROR_FMT, score.mean);
    textAt(12, 132, fitOK ? buf : T_RES_NONE, 2, WHITE);
    textAt(12, 151, fitOK ? T_RES_ERROR_NOTE : T_RES_NONE_NOTE, 1, GREY);
    drawWrapped(12, 244, 216, !fitOK ? T_RES_NONE_HELP : bad ? T_RES_BAD_NOTE : T_RES_NOTE, 1, GREY, 4);
  }
  drawn = {asking, framed, last, session.done};
  drawChip();
}

// ---------------- result ----------------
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
                fit::CARD[score.worstPatch].name);
  Serial.println("#pragma once\n#include \"color_math.h\"\n\nconst cm::Calibration CAL = {");
  Serial.printf("  %u,  // sensor gain (as7343_gain_t)\n", session.gain);
  printRow("  {", result.scale, cm::BANDS_ALL, "%.6ef", "},\n");
  printRow("  {", result.offset, cm::BANDS_ALL, "%.6ff", "},\n");
  for (int i = 0; i < 3; i++) printRow(i ? "   {" : "  {{", result.matrix[i], 3, "%.6ff", i < 2 ? "},\n" : "}},\n");
  Serial.println("};\n\n// Raw readings (counts, LED on minus LED off), 405 nm to near-infrared, and each patch's error:");
  for (int p = 0; p < fit::PATCHES; p++) {
    Serial.printf("// %-13s ", fit::CARD[p].name);
    printRow("", session.counts[p], cm::BANDS_ALL, "%.1f", "");
    Serial.printf("  dE %.1f\n", score.each[p]);
  }
  Serial.println("---------------- to the line above ----------------");
}

// ---------------- state entry ----------------
// Holding the button goes back one patch, or back to the result when redoing a patch of a finished set.
bool canGoBack() { return redoing || current != ORDER[0]; }

void showState(State s) {
  state = s;
  drawScreen();
  backlight(BL_FULL);
}

void enterNoSensor() {
  setChip(T_CHIP_NOSENSOR_T, T_CHIP_NOSENSOR_S, RED, T_FOOT_CAL_NONE);
  lastSensorRetry = millis();
  showState(S_NO_SENSOR);
}

void enterReady(const char *title, const char *sub, uint16_t color) {
  if (!sensorOK) { enterNoSensor(); return; }
  setChip(title, sub, color, canGoBack() ? T_FOOT_CAL_BACK : T_FOOT_CAL_PRESS);
  showState(S_READY);
}

void setResultChip() {
  char sub[80];
  if (!fitOK) { setChip(T_CHIP_NONE_T, T_CHIP_NONE_S, RED, T_FOOT_RES_NONE); return; }
  bool bad = score.worst > BAD_PATCH;
  snprintf(sub, sizeof(sub), bad ? T_CHIP_BAD_S_FMT : T_CHIP_GOOD_S_FMT, fit::CARD[score.worstPatch].name, score.worst);
  setChip(bad ? T_CHIP_BAD_T : T_CHIP_GOOD_T, sub, bad ? RED : GREEN, T_FOOT_RES);
}

void enterResult() {
  fitOK = fit::fitAll(session.counts, BAND_NM, -1, result) && fit::score(session.counts, BAND_NM, score);
  last = -1;
  redoing = false;
  if (fitOK) {                             // the main firmware's saved color used the previous calibration: drop it
    Preferences saved;
    if (saved.begin("idropper", false)) { saved.clear(); saved.end(); }
  }
  setResultChip();
  showState(S_RESULT);
}

// Moves to the first patch still to do, or to the result when all 24 are in.
void findNext() {
  current = -1;
  for (int p : ORDER)
    if (!(session.done & (1UL << p))) { current = p; return; }
}
void enterNext(const char *title, const char *sub, uint16_t color) {
  findNext();
  if (current < 0) enterResult();
  else enterReady(title, sub, color);
}

// The screen the session is at, after startup and after starting over.
void resumeSession() {
  last = -1;
  enterNext(T_CHIP_READY_T, T_CHIP_READY_S, LIGHT);
}

void startOver() {
  memset(&session, 0, sizeof(session));
  session.magic = MAGIC;
  session.gain = AS7343_GAIN_16X;
  prefs.remove("session");
  redoing = false;
}

// Asks for a patch again. While redoing one of a finished set, flash keeps the finished set until the
// new reading replaces it, so a reset or a lost sensor can't undo it.
void askAgain(int patch) {
  session.done &= ~(1UL << patch);
  if (!redoing) saveSession();
  last = -1;
  enterNext(T_CHIP_AGAIN_T, T_CHIP_AGAIN_S, LIGHT);
}

void cancelRedo() {
  session.done = ALL_DONE;
  findNext();
  enterResult();
}

void goBack() {
  if (redoing) { cancelRedo(); return; }
  int prev = ORDER[0];
  for (int p : ORDER) {
    if (p == current) break;
    prev = p;
  }
  askAgain(prev);
}

void cantRedo() {
  setChip(T_CHIP_NOSENSOR_T, T_CHIP_REDO_S, RED, T_FOOT_RES);
  drawChip();
}

void measure() {
  setChip(T_CHIP_MEAS_T, T_CHIP_MEAS_S, YELLOW, T_FOOT_CAL_WAIT);
  state = S_MEASURING;
  drawChip();
  delay(300);                              // let the hand settle after the press
  Outcome o = measurePatch(current);
  if (o == MEASURED) {
    Serial.printf("%2d/24  %s\n", __builtin_popcount(session.done), fit::CARD[current].name);
    last = current;
    redoing = false;
    findNext();
    double lab[3];
    char sub[80];
    roughColor(last, lab);
    bool wrong = looksWrong(last, lab);
    if (wrong) snprintf(sub, sizeof(sub), T_CHIP_WRONG_S_FMT, fit::CARD[last].name);
    else snprintf(sub, sizeof(sub), T_CHIP_DONE_S_FMT, fit::CARD[last].name, current < 0 ? "" : fit::CARD[current].name);
    enterNext(wrong ? T_CHIP_WRONG_T : T_CHIP_DONE_T, sub, wrong ? YELLOW : GREEN);
  }
  else if (o == LOST) {
    sensorOK = false;
    if (redoing) { cancelRedo(); cantRedo(); }
    else enterNoSensor();
  }
  else if (o == MOVED) enterReady(T_CHIP_MOVED_T, T_CHIP_MOVED_S, RED);
  else if (o == NOT_WHITE) enterReady(T_CHIP_DARK_T, T_CHIP_DARK_S, RED);
  else if (o == OVER_WHITE) enterReady(T_CHIP_OVER_T, redoing ? T_CHIP_OVER_REDO_S : T_CHIP_OVER_S, RED);
  else enterReady(T_CHIP_BRIGHT_T, T_CHIP_BRIGHT_S, RED);
  lastActivity = millis();
  prevDown = ignoreUntilRelease = buttonDown;   // a press made while measuring doesn't count
}

void enterIdle() {
  wakeTo = state;
  state = S_IDLE;
  backlight(BL_IDLE);
  drawFooter(T_FOOT_WAKE);
}

void wake() {
  state = wakeTo;
  backlight(BL_FULL);
  drawFooter(chip.footer);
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

  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);   // no MISO, so SPI never takes a pin
  tft.init(240, 320);
  tft.setSPISpeed(20000000);
  tft.setRotation(SCREEN_ROTATION);
  jewel.begin();                          // off throughout: its light would reach the card
  jewel.clear();
  jewel.show();
  drawSplash(progress);
  backlight(BL_FULL);

  sensorOK = startSensor();
  delay(2000);                            // long enough to read, and to press for starting over
  if (progress && buttonDown) startOver();   // still held at the end, so a stray tap can't discard anything
  prevDown = ignoreUntilRelease = buttonDown;
  lastActivity = millis();
  drawn.asking = false;                    // the startup screen is showing: draw everything
  resumeSession();
}

// ---------------- loop ----------------
void loop() {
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
    if (sensorOK && state == S_NO_SENSOR) { enterReady(T_CHIP_FOUND_T, T_CHIP_FOUND_S, GREEN); return; }
    if (sensorOK) {                        // stays dimmed: the next press only wakes it
      wakeTo = S_READY;
      setChip(T_CHIP_FOUND_T, T_CHIP_FOUND_S, GREEN, canGoBack() ? T_FOOT_CAL_BACK : T_FOOT_CAL_PRESS);
      drawChip();
      drawFooter(T_FOOT_WAKE);
    }
  }

  bool held = down && now - pressedAt > HOLD_MS;
  switch (state) {
    case S_READY:
      if (pressed) {
        setChip(T_CHIP_PRESSED_T, T_CHIP_PRESSED_S, YELLOW, canGoBack() ? T_FOOT_CAL_RELBACK : T_FOOT_CAL_RELEASE);
        drawChip();
        state = S_PRESSED;
      } else if (now - lastActivity > IDLE_MS) enterIdle();
      break;

    case S_PRESSED:
      if (released) measure();             // on release, so the press can't tilt the tip
      else if (held && canGoBack()) { ignoreUntilRelease = true; goBack(); }
      break;

    case S_MEASURING:                      // measure() leaves it before returning
      break;

    case S_NO_SENSOR:
      if (now - lastActivity > IDLE_MS) enterIdle();
      break;

    case S_RESULT:
      if (pressed) {
        if (fitOK) setChip(T_CHIP_PRINT_T, T_CHIP_PRINT_S, YELLOW, T_FOOT_RES_RELEASE);
        else setChip(T_CHIP_KEEP_T, T_CHIP_KEEP_S, YELLOW, T_FOOT_RES_NONE);
        drawChip();
        state = S_RESULT_PRESSED;
      } else if (now - lastActivity > IDLE_MS) enterIdle();
      break;

    case S_RESULT_PRESSED:
      if (released) {
        if (fitOK) {
          if (Serial.availableForWrite() >= PRINT_SIZE) {
            printCalibration();
            setChip(T_CHIP_PRINTED_T, T_CHIP_PRINTED_S, GREEN, T_FOOT_RES);
          } else setChip(T_CHIP_UNREAD_T, T_CHIP_UNREAD_S, YELLOW, T_FOOT_RES);   // it would be cut short
        } else setResultChip();
        drawChip();
        state = S_RESULT;
      } else if (held) {
        ignoreUntilRelease = true;
        if (!fitOK) { startOver(); resumeSession(); }
        else if ((sensorOK = startSensor())) { redoing = true; askAgain(score.worstPatch); }
        else {                             // nothing to redo it with: keep the finished set
          state = S_RESULT;
          cantRedo();
        }
      }
      break;

    case S_IDLE:
      if (pressed) wake();
      break;
  }
  delay(5);
}
