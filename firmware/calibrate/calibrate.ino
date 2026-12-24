// iDropper calibration. Measures the 24 patches of a ColorChecker Classic, works out this
// unit's correction, and prints it as a finished calibration.h for the main firmware.
//
// 1. Upload this sketch and leave USB connected.
// 2. Measure each patch the screen asks for. Start over: hold the button at startup.
// 3. Open the Serial Monitor (115200), press the button to print, and copy the output into
//    firmware/idropper/calibration.h. Then upload firmware/idropper.
//
// Needs the full-size card: the tip is 20.2 mm across and has to sit inside one patch.
// The math is in fit.h. Wiring: docs/wiring.png.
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

// ---------------- pins (docs/wiring.png) ----------------
const int PIN_JEWEL = D0;   // via R1 330R
const int PIN_BL    = D1;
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
const uint16_t SENSOR_LED_MA   = 12;
const uint16_t FULL_SCALE      = 18000;   // AS7343 counts at the library's default timing
const uint8_t  SCREEN_ROTATION = 2;       // portrait, right side up in the case
const int      READINGS        = 6;       // averaged per patch, about 2 s
const uint32_t HOLD_MS         = 1000;    // a press this long goes back instead of measuring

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

Adafruit_ST7789 tft(PIN_CS, PIN_DC, PIN_RST);
Adafruit_AS7343 sensor;
Adafruit_NeoPixel jewel(7, PIN_JEWEL, NEO_GRB + NEO_KHZ800);
Preferences prefs;

// Saved after every patch, so a reset or a loose cable doesn't lose the session.
const uint32_t MAGIC = 0x43433234;   // "CC24"
struct Session { uint32_t magic, done; uint8_t gain; float counts[fit::PATCHES][cm::BANDS_ALL]; };
Session session;
cm::Calibration result;
fit::Score score;

enum Outcome { MEASURED, LOST, TOO_BRIGHT, NOT_WHITE, MOVED };   // of measuring one patch

bool sensorOK = false;
int current = 0;      // patch being asked for, or -1 on the results screen
bool fitOK = false;

// ---------------- button: sampled every 5 ms, 30 ms to press, 50 ms to release ----------------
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
  for (int i = 0; i < cm::BANDS_ALL; i++) {
    uint16_t l = lit[CHANNELS[i]];
    if (l > maxLit) maxLit = l;
    out[i] = (float)l - (float)dark[CHANNELS[i]];
  }
  return true;
}

float visibleTotal(const float *counts) {
  float t = 0;
  for (int i = 0; i < cm::BANDS_VISIBLE; i++) t += counts[i];
  return t;
}

// Picks the gain that puts the white patch at 25-85% of full scale.
Outcome findGain() {
  float counts[cm::BANDS_ALL];
  uint16_t mx = 0;
  uint8_t g = session.gain;
  for (int tries = 0; tries < 13; tries++) {
    if (!sensor.setGain((as7343_gain_t)g) || !readBands(counts, mx)) return LOST;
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
    uint16_t mx = 0;
    if (!readBands(counts, mx)) return LOST;
    if (mx >= FULL_SCALE) return TOO_BRIGHT;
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
  prefs.putBytes("session", &session, sizeof(session));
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

// ---------------- screen ----------------
void textAt(int x, int y, const char *s, uint8_t size, uint16_t color) {
  tft.setTextSize(size);
  tft.setTextColor(color);
  tft.setCursor(x, y);
  tft.print(s);
}

void drawHeader(const char *label, uint16_t color) {
  tft.fillRect(0, 0, tft.width(), 29, BLACK);
  textAt(12, 7, label, 2, color);
  char buf[8];
  snprintf(buf, sizeof(buf), "%d/%d", __builtin_popcount(session.done), fit::PATCHES);
  textAt(228 - 6 * strlen(buf), 10, buf, 1, LIGHT);
  tft.drawFastHLine(12, 28, 216, LINE);
}

void drawFooter(const char *text, uint16_t color = LIGHT) {
  tft.fillRect(0, 292, tft.width(), 28, FOOT_BG);
  tft.drawCircle(20, 305, 6, color);   // the button
  tft.fillCircle(20, 305, 2, color);
  textAt(34, 302, text, 1, color);
}

// The card as it lies in front of you: filled = measured, outlined = to do, white frame = next.
void drawCard(int next) {
  for (int p = 0; p < fit::PATCHES; p++) {
    int x = 12 + (p % 6) * 36, y = 36 + (p / 6) * 24;
    uint16_t c = trueColor(p);
    tft.fillRect(x, y, 36, 24, BLACK);
    if (session.done & (1UL << p)) tft.fillRect(x + 4, y + 4, 28, 16, c);
    else tft.drawRect(x + 4, y + 4, 28, 16, c);
    if (p == next) { tft.drawRect(x, y, 36, 24, WHITE); tft.drawRect(x + 1, y + 1, 34, 22, WHITE); }
  }
}

void drawStatus(const char *title, const char *detail, uint16_t color) {
  tft.fillRect(0, 186, tft.width(), 104, BLACK);
  textAt(12, 190, title, 2, color);
  textAt(12, 212, detail, 1, LIGHT);
}

void drawPatchScreen(int last = -1) {
  tft.fillScreen(BLACK);
  drawHeader("CALIBRATE", YELLOW);
  drawCard(current);
  textAt(12, 142, fit::CARD[current].name, 2, WHITE);
  char buf[40];
  snprintf(buf, sizeof(buf), "Row %d, patch %d from the left", current / 6 + 1, current % 6 + 1);
  textAt(12, 164, buf, 1, GREY);
  if (last < 0) {
    drawStatus("Ready", "Dark skin goes at the top left.", LIGHT);
    textAt(12, 226, "Set the tip flat inside the patch,", 1, LIGHT);
    textAt(12, 238, "then press and keep it still.", 1, LIGHT);
  } else {
    double lab[3];
    uint16_t read = roughColor(last, lab);
    bool wrong = looksWrong(last, lab);
    snprintf(buf, sizeof(buf), "Last: %s", fit::CARD[last].name);
    if (wrong) drawStatus("Wrong patch?", buf, YELLOW);
    else drawStatus("Measured", buf, GREEN);
    tft.fillRect(12, 228, 106, 34, trueColor(last));
    tft.fillRect(122, 228, 106, 34, read);
    textAt(12, 268, "Card", 1, GREY);
    textAt(122, 268, "Reading, so far", 1, GREY);
  }
  drawFooter(last < 0 ? "Press to measure" : "Press: measure.  Hold: go back");
}

void drawResults() {
  tft.fillScreen(BLACK);
  drawHeader(fitOK ? "CALIBRATED" : "NO RESULT", fitOK ? GREEN : RED);
  drawCard(fitOK ? score.worstPatch : -1);
  char buf[40];
  if (!fitOK) {
    drawStatus("Check the greys", "The bottom row doesn't step from", RED);
    textAt(12, 224, "white to black. Restart with the", 1, LIGHT);
    textAt(12, 236, "button held to start over.", 1, LIGHT);
    drawFooter("Restart, button held: start over", RED);
    return;
  }
  bool bad = score.worst > 15;
  snprintf(buf, sizeof(buf), "Error: dE %.1f", score.mean);
  textAt(12, 142, buf, 2, WHITE);
  textAt(12, 164, "Average, each patch predicted from", 1, GREY);
  textAt(12, 174, "the other 23", 1, GREY);
  snprintf(buf, sizeof(buf), "Worst: %s, dE %.1f", fit::CARD[score.worstPatch].name, score.worst);
  drawStatus(bad ? "Redo one" : "Copy it over", buf, bad ? RED : LIGHT);
  textAt(12, 228, "Open the Serial Monitor, press to", 1, LIGHT);
  textAt(12, 238, "print, and copy the output into", 1, LIGHT);
  textAt(12, 248, "firmware/idropper/calibration.h", 1, LIGHT);
  textAt(12, 264, "To start over, restart with the", 1, GREY);
  textAt(12, 274, "button held.", 1, GREY);
  drawFooter("Press: print.  Hold: redo worst");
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

// ---------------- flow ----------------
// Moves to the next patch still to do, or to the results when all 24 are in.
void next(int last = -1) {
  current = -1;
  for (int p : ORDER)
    if (!(session.done & (1UL << p))) { current = p; break; }
  if (current >= 0) { drawPatchScreen(last); return; }
  fitOK = fit::fitAll(session.counts, BAND_NM, -1, result) && fit::score(session.counts, BAND_NM, score);
  drawResults();
  if (!fitOK) return;
  // The main firmware's saved color was measured with the previous calibration, so drop it.
  Preferences saved;
  if (saved.begin("idropper", false)) { saved.clear(); saved.end(); }
  printCalibration();
}

void redo(int patch) {
  session.done &= ~(1UL << patch);
  prefs.putBytes("session", &session, sizeof(session));
  next();
}

void goBack() {
  if (current < 0) { if (fitOK) redo(score.worstPatch); return; }
  int prev = -1;
  for (int p : ORDER) {
    if (p == current) break;
    prev = p;
  }
  if (prev >= 0) redo(prev);
}

void shortPress() {
  if (current < 0) { if (fitOK) printCalibration(); return; }
  drawStatus("Measuring", "Keep it still.", YELLOW);
  drawFooter("Hold still");
  delay(300);   // let the hand settle after the press
  int patch = current;
  Outcome o = measurePatch(patch);
  if (o == MEASURED) {
    Serial.printf("%2d/24  %s\n", __builtin_popcount(session.done), fit::CARD[patch].name);
    next(patch);
    return;
  }
  if (o == LOST) { sensorOK = false; drawStatus("Sensor not found", "Check its wiring. Retrying.", RED); }
  if (o == MOVED) drawStatus("It moved", "Hold it still and press again.", RED);
  if (o == TOO_BRIGHT) drawStatus("Too much light", "Shade the tip and press again.", RED);
  if (o == NOT_WHITE) drawStatus("No white found", "Set the tip flat on the white patch.", RED);
  drawFooter(o == LOST ? "Waiting for the sensor" : "Press to measure again");
}

void setup() {
  // Room for the whole printout and no waiting, so closing the Serial Monitor can't stall the sketch.
  Serial.setTxBufferSize(8192);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  pinMode(PIN_BTN, INPUT_PULLUP);
  buttonTicker.attach_ms(5, pollButton);
  pinMode(PIN_BL, OUTPUT);
  digitalWrite(PIN_BL, HIGH);
  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);   // no MISO, so SPI never takes a pin
  tft.init(240, 320);
  tft.setSPISpeed(20000000);
  tft.setRotation(SCREEN_ROTATION);
  tft.fillScreen(BLACK);
  jewel.begin();                          // off throughout: its light would reach the card
  jewel.clear();
  jewel.show();

  delay(200);
  prefs.begin("calibrate", false);
  bool resumed = prefs.getBytes("session", &session, sizeof(session)) == sizeof(session) && session.magic == MAGIC &&
                 session.gain <= (uint8_t)AS7343_GAIN_2048X && session.done < (1UL << fit::PATCHES);
  if (!resumed || buttonDown) {
    memset(&session, 0, sizeof(session));
    session.magic = MAGIC;
    session.gain = AS7343_GAIN_16X;
    prefs.remove("session");
  }
  sensorOK = startSensor();
  next();
  if (!sensorOK) drawStatus("Sensor not found", "Check its wiring. Retrying.", RED);
  while (buttonDown) delay(10);           // a button held at startup isn't a measurement
}

void loop() {
  static uint32_t pressedAt = 0, lastRetry = 0;
  static bool wasDown = false, used = false;
  uint32_t now = millis();
  bool down = buttonDown;

  if (!sensorOK && now - lastRetry > 2000) {
    lastRetry = now;
    sensorOK = startSensor();
    if (sensorOK) next();
  }
  if (down && !wasDown) { pressedAt = now; used = false; }
  if (down && !used && now - pressedAt > HOLD_MS) { used = true; if (sensorOK) goBack(); }
  if (!down && wasDown && !used && (sensorOK || current < 0)) shortPress();   // on release, so the press can't tilt the tip
  wasDown = down;
  delay(5);
}
