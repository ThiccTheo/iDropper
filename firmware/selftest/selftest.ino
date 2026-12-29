// iDropper self-test. One upload checks the screen, backlight, sensor,
// Jewel, button and battery sense, and shows the results on the screen and on Serial.
//
// Wiring: docs/wiring.png. Board: XIAO_ESP32S3, Tools > USB CDC On Boot: Enabled.
// Libraries: Adafruit ST7789 (pulls in Adafruit GFX), Adafruit AS7343, Adafruit NeoPixel.
//
// Safe on USB with the power switch OFF, even with no battery: the Jewel stays at low
// brightness, which the XIAO's charger can supply on its own. The battery row then shows
// the charger's output, not the battery.
//
// What you should see:
//   1. Screen fills red, green, blue, white.       (screen + SPI wires)
//   2. Backlight goes dark 3 times.                 (BL on D1)
//   3. Jewel shows red, green, blue, white.         (Jewel data, power, R1)
//   4. Dashboard: SENSOR OK, live BLUE/GREEN/RED counts, a color swatch at the
//      bottom, BUTTON count, BATTERY volts. Hold the button: the Jewel lights dim
//      white and the count goes up. Hold white paper against the tip: the
//      color counts rise. Take it away: they fall.

#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Adafruit_AS7343.h>
#include <Adafruit_NeoPixel.h>
#include <Ticker.h>

// ---- pins (docs/wiring.png) ----
const int PIN_JEWEL = D0;   // via R1 330R
const int PIN_BL    = D1;
const int PIN_CS    = D2;
const int PIN_DC    = D3;
const int PIN_RST   = D4;
const int PIN_MOSI  = D5;   // screen "SDA"
const int PIN_SCK   = D6;   // screen "SCL"
const int PIN_BTN   = D7;   // to GND, internal pull-up
const int PIN_VBAT  = D8;   // 100k/100k divider
const int PIN_SDA   = D9;   // sensor
const int PIN_SCL   = D10;  // sensor

// ---- settings ----
const uint8_t SCREEN_ROTATION  = 2;   // portrait, right side up in the case
const uint8_t JEWEL_BRIGHTNESS = 20;  // of 255. Keep low on USB with the power switch off.
const uint16_t SENSOR_LED_MA   = 12;
const as7343_gain_t SENSOR_GAIN = AS7343_GAIN_16X;
const uint16_t FULL_SCALE      = 18000;
const float    V_SCREEN        = 3.30f;   // screen supply needed before its setup

Adafruit_ST7789 tft(PIN_CS, PIN_DC, PIN_RST);
Adafruit_AS7343 sensor;
Adafruit_NeoPixel jewel(7, PIN_JEWEL, NEO_GRB + NEO_KHZ800);
bool sensorOK = false;

// Button: sampled every 5 ms by a timer, so a press during a sensor read isn't
// missed. A press counts once the pin has been LOW for 30 ms straight, and it
// must read HIGH for 50 ms before the next press can count. Contact bounce and
// short glitches picked up by the wire never last that long.
Ticker buttonTicker;
volatile uint32_t presses = 0;
volatile bool buttonDown = false;
void pollButton() {
  static uint8_t lowFor = 0, highFor = 0;
  if (digitalRead(PIN_BTN) == LOW) {
    highFor = 0;
    if (lowFor < 255) lowFor++;
    if (!buttonDown && lowFor >= 6) { buttonDown = true; presses++; }      // 6 x 5 ms
  } else {
    lowFor = 0;
    if (highFor < 255) highFor++;
    if (buttonDown && highFor >= 10) buttonDown = false;                   // 10 x 5 ms
  }
}

// ---- screen helpers ----
const int ROW_Y0 = 40, ROW_H = 28;
enum { R_SCREEN, R_LIGHT, R_JEWEL, R_SENSOR, R_BLUE, R_GREEN, R_RED, R_BUTTON, R_BATT };

void row(int i, const char *label, const String &value, uint16_t color) {
  int y = ROW_Y0 + i * ROW_H;
  tft.fillRect(0, y, tft.width(), ROW_H, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(6, y + 6);
  tft.print(label);
  tft.setTextColor(color);
  tft.setCursor(112, y + 6);
  tft.print(value);
}

void banner(const char *msg) {
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(10, 140);
  tft.print(msg);
}

// ---- sensor ----
// If the XIAO resets in the middle of an I2C read (an upload does this), the
// sensor can be left holding SDA low. Clocking SCL until it lets go, then
// sending a STOP, frees the bus without a power cycle.
void i2cBusRecover() {
  pinMode(PIN_SDA, INPUT_PULLUP);
  pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_SCL, HIGH);
  for (int i = 0; i < 9 && digitalRead(PIN_SDA) == LOW; i++) {
    digitalWrite(PIN_SCL, LOW);  delayMicroseconds(10);
    digitalWrite(PIN_SCL, HIGH); delayMicroseconds(10);
  }
  pinMode(PIN_SDA, OUTPUT_OPEN_DRAIN);          // STOP: SDA low -> high while SCL is high
  digitalWrite(PIN_SDA, LOW);  delayMicroseconds(10);
  digitalWrite(PIN_SDA, HIGH); delayMicroseconds(10);
}

bool startSensor() {
  Wire.end();
  i2cBusRecover();
  Wire.begin(PIN_SDA, PIN_SCL);
  return sensor.begin() && sensor.setGain(SENSOR_GAIN) && sensor.setLEDCurrent(SENSOR_LED_MA);
}

bool readSpectrum(bool led, uint16_t *out) {
  if (!sensor.enableLED(led)) return false;
  delay(10);
  return sensor.readAllChannels(out);
}

float batteryVolts() {
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_VBAT);
  return mv / 16.0f * 2.0f / 1000.0f;   // x2 undoes the divider
}

// With the power switch OFF, a USB cable feeds the screen and Jewel only a few mA until their supply is up. Replugged
// quickly, the screen can take all of that and hold the supply near 2 V, where its setup fails and it stays blank.
// Held in reset, it lets the supply rise (about 0.2 s). A charged battery is above this already, so there's no wait.
// After 1.5 s the setup goes ahead anyway: a drained battery or a wiring fault can stay below this.
void waitForSupply() {
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW);
  for (uint32_t t0 = millis(); batteryVolts() < V_SCREEN && millis() - t0 < 1500; ) delay(10);
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);   // never wait for a Serial Monitor that was closed
  delay(1500);
  Serial.println("\n=== iDropper self-test ===");

  pinMode(PIN_BTN, INPUT_PULLUP);
  buttonTicker.attach_ms(5, pollButton);
  pinMode(PIN_BL, OUTPUT);
  digitalWrite(PIN_BL, LOW);
  jewel.begin();
  jewel.clear();
  jewel.show();
  waitForSupply();
  float supply = batteryVolts();
  Serial.printf("supply: %.2f V%s\n", supply, supply < V_SCREEN ? " (too low for the screen: check VBAT, GND and the divider on D8)" : "");

  // 1. Screen: four full-screen colors.
  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);   // no MISO, so SPI never takes a pin
  tft.init(240, 320);
  tft.setSPISpeed(20000000);
  tft.setRotation(SCREEN_ROTATION);
  digitalWrite(PIN_BL, HIGH);
  const uint16_t fills[] = {ST77XX_RED, ST77XX_GREEN, ST77XX_BLUE, ST77XX_WHITE};
  for (uint16_t c : fills) { tft.fillScreen(c); delay(400); }
  Serial.println("screen: you should have seen red, green, blue, white");

  // 2. Backlight: dark 3 times.
  banner("Backlight test");
  delay(600);
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_BL, LOW);  delay(500);
    digitalWrite(PIN_BL, HIGH); delay(500);
  }
  Serial.println("backlight: it should have gone dark 3 times");

  // 3. Jewel: red, green, blue, white, off.
  banner("Jewel test");
  jewel.setBrightness(JEWEL_BRIGHTNESS);
  const uint32_t cols[] = {jewel.Color(255, 0, 0), jewel.Color(0, 255, 0), jewel.Color(0, 0, 255), jewel.Color(255, 255, 255)};
  for (uint32_t c : cols) { jewel.fill(c); jewel.show(); delay(600); }
  jewel.clear(); jewel.show();
  Serial.println("jewel: you should have seen red, green, blue, white");

  // 4. Sensor.
  sensorOK = startSensor();
  Serial.println(sensorOK ? "sensor: found" : "sensor: NOT FOUND (check 3V3, GND, SDA=D9, SCL=D10)");

  // Dashboard.
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, tft.width(), 32, ST77XX_BLUE);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(8, 9);
  tft.print("IDROPPER TEST");
  row(R_SCREEN, "SCREEN", "OK", ST77XX_GREEN);
  row(R_LIGHT, "LIGHT", "blinked?", ST77XX_YELLOW);
  row(R_JEWEL, "JEWEL", "RGBW?", ST77XX_YELLOW);
  row(R_SENSOR, "SENSOR", sensorOK ? "OK" : "NOT FOUND", sensorOK ? ST77XX_GREEN : ST77XX_RED);
}

void loop() {
  static uint32_t lastSensor = 0, lastFast = 0, lastRetry = 0, shownPresses = 0xFFFFFFFF;
  static bool wasHeld = false;

  // Button: hold = Jewel dim white.
  bool held = buttonDown;
  if (held != wasHeld) {
    jewel.fill(held ? jewel.Color(255, 255, 255) : 0);
    jewel.show();
    wasHeld = held;
  }

  if (millis() - lastFast > 250) {
    lastFast = millis();
    uint32_t p = presses;
    if (p != shownPresses || held) {
      row(R_BUTTON, "BUTTON", String(p) + (held ? " HELD" : ""), held ? ST77XX_CYAN : ST77XX_WHITE);
      shownPresses = held ? 0xFFFFFFFF : p;   // keep redrawing while held so HELD clears on release
    }
    float v = batteryVolts();
    uint16_t c = v < 3.5f ? ST77XX_RED : v < 3.65f ? ST77XX_YELLOW : ST77XX_GREEN;
    row(R_BATT, "BATTERY", String(v, 2) + " V", c);
  }

  // Not found? Keep retrying every 2 s, so a loose wire shows up the moment it connects.
  if (!sensorOK && millis() - lastRetry > 2000) {
    lastRetry = millis();
    sensorOK = startSensor();
    row(R_SENSOR, "SENSOR", sensorOK ? "OK" : "NOT FOUND", sensorOK ? ST77XX_GREEN : ST77XX_RED);
    Serial.println(sensorOK ? "sensor: found on retry" : "sensor: still not found");
  }

  if (sensorOK && millis() - lastSensor > 1000) {
    lastSensor = millis();
    uint16_t lit[18], dark[18];
    bool ok = readSpectrum(true, lit) && readSpectrum(false, dark);
    sensor.enableLED(false);
    if (!ok) {
      row(R_SENSOR, "SENSOR", "READ FAIL", ST77XX_RED);
      sensorOK = false;   // retry from scratch
      return;
    }
    // Three bands spread across the visible range (lit minus dark, so room light cancels).
    int b = (int)lit[AS7343_CHANNEL_F3] - (int)dark[AS7343_CHANNEL_F3];   // 475 nm
    int g = (int)lit[AS7343_CHANNEL_F5] - (int)dark[AS7343_CHANNEL_F5];   // 550 nm
    int r = (int)lit[AS7343_CHANNEL_F7] - (int)dark[AS7343_CHANNEL_F7];   // 690 nm
    bool sat = lit[AS7343_CHANNEL_F3] >= FULL_SCALE || lit[AS7343_CHANNEL_F5] >= FULL_SCALE ||
               lit[AS7343_CHANNEL_F7] >= FULL_SCALE;
    row(R_SENSOR, "SENSOR", sat ? "SATURATED" : "OK", sat ? ST77XX_YELLOW : ST77XX_GREEN);
    row(R_BLUE, "BLUE", String(b), ST77XX_BLUE);
    row(R_GREEN, "GREEN", String(g), ST77XX_GREEN);
    row(R_RED, "RED", String(r), ST77XX_RED);

    // Rough color swatch: scale the brightest band to full. Not calibrated.
    int m = max(max(r, g), max(b, 1));
    uint8_t R8 = constrain(r * 255 / m, 0, 255), G8 = constrain(g * 255 / m, 0, 255), B8 = constrain(b * 255 / m, 0, 255);
    if (m < 50) R8 = G8 = B8 = 0;   // too dark to say
    int y = ROW_Y0 + (R_BATT + 1) * ROW_H;
    tft.fillRect(0, y, tft.width(), tft.height() - y, tft.color565(R8, G8, B8));

    Serial.printf("blue %d  green %d  red %d  %s | button %u%s | battery %.2f V\n", b, g, r, sat ? "SAT" : "",
                  (unsigned)presses, held ? " held" : "", batteryVolts());
  }
}
