/*
 ██╗  ██╗███████╗ █████╗ ██████╗ ████████╗    ███╗   ███╗ ██████╗ ███╗   ██╗██╗████████╗ ██████╗ ██████╗
 ██║  ██║██╔════╝██╔══██╗██╔══██╗╚══██╔══╝    ████╗ ████║██╔═══██╗████╗  ██║██║╚══██╔══╝██╔═══██╗██╔══██╗
 ███████║█████╗  ███████║██████╔╝   ██║       ██╔████╔██║██║   ██║██╔██╗ ██║██║   ██║   ██║   ██║██████╔╝
 ██╔══██║██╔══╝  ██╔══██║██╔══██╗   ██║       ██║╚██╔╝██║██║   ██║██║╚██╗██║██║   ██║   ██║   ██║██╔══██╗
 ██║  ██║███████╗██║  ██║██║  ██║   ██║       ██║ ╚═╝ ██║╚██████╔╝██║ ╚████║██║   ██║   ╚██████╔╝██║  ██║
 ╚═╝  ╚═╝╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝       ╚═╝     ╚═╝ ╚═════╝ ╚═╝  ╚═══╝╚═╝   ╚═╝    ╚═════╝ ╚═╝  ╚═╝
 
  Valentine Edition 💖 — ESP8266 + DHT11 + MAX30102 + I2C LCD + Buzzer
  Web Server Health Dashboard
  
  WIRING:
  ─────────────────────────────────────────────
  DHT11:
    VCC  → 3.3V
    GND  → GND
    DATA → D4 (GPIO2)
  
  MAX30102 (I2C):
    VCC  → 3.3V
    GND  → GND
    SDA  → D2 (GPIO4)
    SCL  → D1 (GPIO5)
  
  I2C 16x2 LCD (PCF8574 backpack):
    VCC  → 5V (or 3.3V)
    GND  → GND
    SDA  → D2 (GPIO4)
    SCL  → D1 (GPIO5)
    I2C Address: 0x27 (change if needed: 0x3F)
  
  Buzzer:
    + (signal) → D5 (GPIO14)
    - (GND)    → GND
  
  LIBRARIES REQUIRED (Install via Library Manager):
  ─────────────────────────────────────────────
  • ESP8266WiFi          (built-in with ESP8266 core)
  • ESP8266WebServer     (built-in with ESP8266 core)
  • DHT sensor library   (Adafruit)
  • Adafruit Unified Sensor
  • MAX30105            (SparkFun MAX3010x Pulse and Proximity Sensor Library)
    -- OR --
    Adafruit MAX1704X / MAX30105 library
  • LiquidCrystal_I2C   (by Frank de Brabander)
  • Wire                 (built-in)
*/

// ═══════════════════════════════════════════════
//  CONFIGURATION — Edit these values
// ═══════════════════════════════════════════════
const char* WIFI_SSID     = "YOUR_WIFI_SSID";       // <-- Change this
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";   // <-- Change this

// Pin Definitions
#define DHT_PIN          2    // D4 on NodeMCU
#define DHT_TYPE         DHT11
#define BUZZER_PIN       14   // D5 on NodeMCU

// I2C LCD Address (common: 0x27 or 0x3F)
#define LCD_ADDRESS      0x27
#define LCD_COLS         16
#define LCD_ROWS         2

// Alert Thresholds
#define TEMP_HIGH        38.0   // °C — fever alert
#define TEMP_LOW         35.0   // °C — hypothermia alert
#define HR_HIGH          120    // bpm — tachycardia alert
#define HR_LOW           50     // bpm — bradycardia alert
#define SPO2_LOW         94     // % — hypoxia alert
#define HUMIDITY_HIGH    80     // % — high humidity alert

// Sensor read interval (ms)
#define READ_INTERVAL    2000

// ═══════════════════════════════════════════════
//  INCLUDES
// ═══════════════════════════════════════════════
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Wire.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>
#include "MAX30105.h"
#include "heartRate.h"
#include "spo2_algorithm.h"

// ═══════════════════════════════════════════════
//  OBJECTS
// ═══════════════════════════════════════════════
ESP8266WebServer server(80);
DHT dht(DHT_PIN, DHT_TYPE);
LiquidCrystal_I2C lcd(LCD_ADDRESS, LCD_COLS, LCD_ROWS);
MAX30105 particleSensor;

// ═══════════════════════════════════════════════
//  GLOBAL SENSOR DATA
// ═══════════════════════════════════════════════
float temperature    = 0.0;
float humidity       = 0.0;
int32_t heartRate    = 0;
int32_t spO2         = 0;
bool    hrValid      = false;
bool    spO2Valid    = false;
bool    fingerDetect = false;
bool    alertActive  = false;
String  alertMsg     = "";
unsigned long lastRead       = 0;
unsigned long lastBuzzTime   = 0;
unsigned long deviceUptime   = 0;

// Heart rate beat detection rolling average
const byte RATE_SIZE = 4;
byte       rates[RATE_SIZE];
byte       rateSpot = 0;
long       lastBeat = 0;
float      beatsPerMinute;
int        beatAvg;

// ═══════════════════════════════════════════════
//  FORWARD DECLARATIONS
// ═══════════════════════════════════════════════
void handleRoot();
void handleData();
void handleHistory();
void handleReset();
void handleNotFound();
void readSensors();
void updateLCD();
void checkAlerts();
void buzzAlert();
void playStartupTone();
void playConnectedTone();

// ═══════════════════════════════════════════════
//  LCD CUSTOM CHARACTERS (heart ♥)
// ═══════════════════════════════════════════════
byte heartChar[8] = {
  0b00000,
  0b01010,
  0b11111,
  0b11111,
  0b01110,
  0b00100,
  0b00000,
  0b00000
};

// ═══════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  Serial.println(F("\n💖 Valentine Heart Monitor Starting..."));

  // Buzzer
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  // I2C
  Wire.begin(4, 5); // SDA=D2(GPIO4), SCL=D1(GPIO5)

  // LCD
  lcd.init();
  lcd.backlight();
  lcd.createChar(0, heartChar);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F(" Heart Monitor"));
  lcd.setCursor(0, 1);
  lcd.print(F("  Valentines    "));
  playStartupTone();
  delay(1500);

  // DHT11
  dht.begin();
  Serial.println(F("✓ DHT11 initialised"));

  // ── I2C Bus Scan (debug) ──────────────────────
  Serial.println(F("Scanning I2C bus..."));
  byte found = 0;
  for (byte addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  I2C device at 0x%02X\n", addr);
      found++;
    }
  }
  if (found == 0) Serial.println(F("  No I2C devices found! Check SDA/SCL wiring."));
  else Serial.printf("  %d device(s) found\n", found);

  // MAX30102
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("Init MAX30102..."));
  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println(F("✗ MAX30102 not found! Check wiring."));
    lcd.setCursor(0, 1);
    lcd.print(F("MAX30102 FAILED!"));
    delay(2000);
  } else {
    Serial.println(F("✓ MAX30102 found"));
    // MAX power LEDs: brightness=255, avg=4 samples, mode=2(Red+IR),
    // sampleRate=400, pulseWidth=411us, adcRange=16384
    particleSensor.setup(255, 4, 2, 400, 411, 16384);
    particleSensor.setPulseAmplitudeRed(0xFF);   // MAX brightness
    particleSensor.setPulseAmplitudeIR(0xFF);    // MAX brightness
    particleSensor.setPulseAmplitudeGreen(0);
    Serial.println(F("✓ MAX30102 LEDs at FULL power"));
    lcd.setCursor(0, 1);
    lcd.print(F("  Sensor OK!    "));
    delay(1000);
  }

  // WiFi
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("Connecting WiFi"));
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print(F("Connecting to WiFi"));
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    lcd.setCursor(attempts % 16, 1);
    lcd.print(F("."));
    attempts++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(F("\n✓ WiFi Connected!"));
    Serial.print(F("IP: "));
    Serial.println(WiFi.localIP());
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("WiFi Connected! "));
    lcd.setCursor(0, 1);
    lcd.print(WiFi.localIP());
    playConnectedTone();
  } else {
    Serial.println(F("\n✗ WiFi Failed! Running offline."));
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("WiFi FAILED!    "));
    lcd.setCursor(0, 1);
    lcd.print(F("Offline mode... "));
  }
  delay(2000);

  // Web Server Routes
  server.on("/",        handleRoot);
  server.on("/data",    handleData);
  server.on("/history", handleHistory);
  server.on("/reset",   handleReset);
  server.onNotFound(    handleNotFound);
  server.begin();
  Serial.println(F("✓ Web server started"));

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("Server Ready!   "));
  lcd.setCursor(0, 1);
  lcd.print(WiFi.localIP());
  delay(2000);
}

// ═══════════════════════════════════════════════
//  MAIN LOOP
// ═══════════════════════════════════════════════
void loop() {
  server.handleClient();
  deviceUptime = millis() / 1000;

  // MAX30102 must be pumped every loop tick — never put it on a slow timer
  readSensors();

  // LCD + alerts update every 2 seconds
  if (millis() - lastRead > READ_INTERVAL) {
    lastRead = millis();
    updateLCD();
    checkAlerts();
  }
}

// ═══════════════════════════════════════════════
//  READ SENSORS  (non-blocking state machine)
// ═══════════════════════════════════════════════

// We collect SPO2_SAMPLES samples across multiple loop() calls
// so we never block the web server.
#define SPO2_SAMPLES   50
static uint32_t _irBuf[SPO2_SAMPLES];
static uint32_t _redBuf[SPO2_SAMPLES];
static uint8_t  _sampleIdx   = 0;
static bool     _bufferReady = false;

void readSensors() {
  // ── DHT11 (fast, non-blocking) ──────────────
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t) && t > 0) temperature = t;
  if (!isnan(h) && h > 0) humidity    = h;

  // ── MAX30102 ─────────────────────────────────
  particleSensor.check();                 // pump the FIFO

  // Drain every available sample this tick
  while (particleSensor.available()) {
    uint32_t ir  = particleSensor.getIR();
    uint32_t red = particleSensor.getRed();
    particleSensor.nextSample();

    // Finger detection — lower threshold; IR > 5000 with finger present
    // (MAX power LEDs → ambient ~200-600, finger ~30000-100000)
    fingerDetect = (ir > 5000);

    if (!fingerDetect) {
      // Reset everything when finger lifted
      _sampleIdx   = 0;
      _bufferReady = false;
      hrValid      = false;
      spO2Valid    = false;
      beatAvg      = 0;
      heartRate    = 0;
      spO2         = 0;
      rateSpot     = 0;
      memset(rates, 0, sizeof(rates));
      continue;
    }

    // ── Beat detection (runs every sample) ────
    if (checkForBeat(ir)) {
      long delta = millis() - lastBeat;
      lastBeat = millis();
      if (delta > 0) {
        beatsPerMinute = 60000.0f / (float)delta;   // delta in ms
        if (beatsPerMinute > 20 && beatsPerMinute < 255) {
          rates[rateSpot++] = (byte)beatsPerMinute;
          rateSpot %= RATE_SIZE;
          int sum = 0;
          for (byte x = 0; x < RATE_SIZE; x++) sum += rates[x];
          beatAvg = sum / RATE_SIZE;
        }
      }
    }
    heartRate = beatAvg;
    hrValid   = (beatAvg >= 20 && beatAvg < 255);

    // ── Accumulate SpO2 buffer ────────────────
    _irBuf[_sampleIdx]  = ir;
    _redBuf[_sampleIdx] = red;
    _sampleIdx++;

    if (_sampleIdx >= SPO2_SAMPLES) {
      _sampleIdx   = 0;
      _bufferReady = true;
    }
  }

  // ── Run SpO2 algorithm when buffer is full ──
  if (_bufferReady && fingerDetect) {
    _bufferReady = false;   // re-arm for next batch

    int32_t  _spo2Out, _hrOut;
    int8_t   _spo2Valid, _hrValid;

    maxim_heart_rate_and_oxygen_saturation(
      _irBuf,  SPO2_SAMPLES, _redBuf,
      &_spo2Out, &_spo2Valid,
      &_hrOut,   &_hrValid
    );

    if (_spo2Valid && _spo2Out >= 70 && _spo2Out <= 100) {
      spO2      = _spo2Out;
      spO2Valid = true;
    }
    // Also trust the algorithm's HR if beat detector hasn't settled
    if (_hrValid && _hrOut > 20 && _hrOut < 255 && beatAvg == 0) {
      heartRate = _hrOut;
      hrValid   = true;
    }
  }

  Serial.printf("[MAX] IR=%lu RED=%lu Finger=%s HR=%d bpm SpO2=%d%% | DHT T=%.1fC H=%.1f%%\n",
    (unsigned long)particleSensor.getIR(),
    (unsigned long)particleSensor.getRed(),
    fingerDetect ? "YES" : "NO",
    (int)heartRate, (int)spO2,
    temperature, humidity);
}

// ═══════════════════════════════════════════════
//  UPDATE LCD
// ═══════════════════════════════════════════════
void updateLCD() {
  lcd.clear();
  if (!fingerDetect) {
    lcd.setCursor(0, 0);
    lcd.write(0); // heart char
    lcd.print(F(" Place finger  "));
    lcd.setCursor(0, 1);
    lcd.printf("T:%.1fC H:%.0f%%     ", temperature, humidity);
  } else {
    lcd.setCursor(0, 0);
    lcd.write(0);
    lcd.printf("HR:%3dbpm S:%2d%%  ", heartRate, spO2);
    lcd.setCursor(0, 1);
    lcd.printf("T:%.1fC H:%.0f%%     ", temperature, humidity);
  }
}

// ═══════════════════════════════════════════════
//  CHECK ALERTS
// ═══════════════════════════════════════════════
void checkAlerts() {
  alertActive = false;
  alertMsg    = "";

  if (temperature >= TEMP_HIGH) {
    alertActive = true;
    alertMsg    = "⚠️ HIGH FEVER!";
  } else if (temperature <= TEMP_LOW && temperature > 0) {
    alertActive = true;
    alertMsg    = "⚠️ LOW TEMP!";
  }
  if (hrValid && heartRate >= HR_HIGH) {
    alertActive = true;
    alertMsg   += " ⚠️ HIGH HR!";
  }
  if (hrValid && heartRate <= HR_LOW && heartRate > 0) {
    alertActive = true;
    alertMsg   += " ⚠️ LOW HR!";
  }
  if (spO2Valid && spO2 <= SPO2_LOW) {
    alertActive = true;
    alertMsg   += " ⚠️ LOW SpO2!";
  }

  if (alertActive && millis() - lastBuzzTime > 3000) {
    buzzAlert();
    lastBuzzTime = millis();
  }
}

// ═══════════════════════════════════════════════
//  BUZZER TONES
// ═══════════════════════════════════════════════
void buzzAlert() {
  for (int i = 0; i < 3; i++) {
    digitalWrite(BUZZER_PIN, HIGH); delay(200);
    digitalWrite(BUZZER_PIN, LOW);  delay(100);
  }
}

void playStartupTone() {
  int notes[] = {523, 587, 659, 698, 784};
  for (int i = 0; i < 5; i++) {
    tone(BUZZER_PIN, notes[i], 120);
    delay(150);
  }
  noTone(BUZZER_PIN);
}

void playConnectedTone() {
  tone(BUZZER_PIN, 880, 150); delay(160);
  tone(BUZZER_PIN, 1047, 150); delay(160);
  noTone(BUZZER_PIN);
}

// ═══════════════════════════════════════════════
//  WEB SERVER — /data (JSON API)
// ═══════════════════════════════════════════════
void handleData() {
  String json = "{";
  json += "\"temperature\":"  + String(temperature, 1) + ",";
  json += "\"humidity\":"     + String(humidity, 1)    + ",";
  json += "\"heartRate\":"    + String(heartRate)      + ",";
  json += "\"spO2\":"         + String(spO2)           + ",";
  json += "\"hrValid\":"      + String(hrValid      ? "true" : "false") + ",";
  json += "\"spo2Valid\":"    + String(spO2Valid    ? "true" : "false") + ",";
  json += "\"fingerDetect\":" + String(fingerDetect ? "true" : "false") + ",";
  json += "\"alertActive\":"  + String(alertActive  ? "true" : "false") + ",";
  json += "\"alertMsg\":\""   + alertMsg + "\",";
  json += "\"uptime\":"       + String(deviceUptime) + ",";
  json += "\"rssi\":"         + String(WiFi.RSSI())  + ",";
  json += "\"ip\":\""         + WiFi.localIP().toString() + "\"";
  json += "}";
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", json);
}

void handleReset() {
  alertActive = false;
  alertMsg    = "";
  server.send(200, "application/json", "{\"status\":\"ok\"}");
}

void handleNotFound() {
  server.send(404, "text/plain", "404 Not Found");
}

// ═══════════════════════════════════════════════
//  WEB SERVER — / (Main Dashboard)
// ═══════════════════════════════════════════════
void handleRoot() {
  String html = R"rawhtml(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>💖 Heart Monitor</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link href="https://fonts.googleapis.com/css2?family=Playfair+Display:wght@400;700;900&family=Raleway:wght@300;400;600&display=swap" rel="stylesheet">
<style>
  :root {
    --pink-bright: #ff2d78;
    --pink-mid:    #ff6b9d;
    --pink-soft:   #ffb3cc;
    --pink-pale:   #ffd6e7;
    --black:       #0d0d0d;
    --black-mid:   #1a1a2e;
    --black-card:  #16213e;
    --black-light: #2a2a4a;
    --white:       #fff5f8;
    --glow:        0 0 20px rgba(255,45,120,0.6), 0 0 40px rgba(255,45,120,0.3);
    --glow-soft:   0 0 10px rgba(255,107,157,0.4);
  }
  * { margin:0; padding:0; box-sizing:border-box; }

  body {
    background: var(--black);
    color: var(--white);
    font-family: 'Raleway', sans-serif;
    min-height: 100vh;
    overflow-x: hidden;
  }

  /* Animated background */
  body::before {
    content: '';
    position: fixed;
    inset: 0;
    background:
      radial-gradient(ellipse at 10% 20%, rgba(255,45,120,0.12) 0%, transparent 50%),
      radial-gradient(ellipse at 90% 80%, rgba(255,45,120,0.08) 0%, transparent 50%),
      radial-gradient(ellipse at 50% 50%, rgba(26,26,46,0.9) 0%, var(--black) 100%);
    z-index: 0;
    pointer-events: none;
  }

  /* Floating hearts background */
  .hearts-bg {
    position: fixed;
    inset: 0;
    overflow: hidden;
    z-index: 0;
    pointer-events: none;
  }
  .heart-float {
    position: absolute;
    font-size: 1.2rem;
    opacity: 0.06;
    animation: floatUp linear infinite;
  }
  @keyframes floatUp {
    0%   { transform: translateY(110vh) rotate(0deg); opacity: 0; }
    10%  { opacity: 0.06; }
    90%  { opacity: 0.06; }
    100% { transform: translateY(-10vh) rotate(360deg); opacity: 0; }
  }

  .wrapper {
    position: relative;
    z-index: 1;
    max-width: 1100px;
    margin: 0 auto;
    padding: 2rem 1.5rem;
  }

  /* ── HEADER ── */
  header {
    text-align: center;
    margin-bottom: 2.5rem;
    padding: 2rem 0;
    position: relative;
  }
  .header-line {
    width: 120px;
    height: 2px;
    background: linear-gradient(90deg, transparent, var(--pink-bright), transparent);
    margin: 0 auto 1rem;
  }
  header h1 {
    font-family: 'Playfair Display', serif;
    font-size: clamp(2rem, 5vw, 3.5rem);
    font-weight: 900;
    color: var(--white);
    letter-spacing: -0.02em;
    line-height: 1.1;
  }
  header h1 span {
    color: var(--pink-bright);
    text-shadow: var(--glow);
  }
  header p {
    margin-top: 0.75rem;
    color: var(--pink-soft);
    font-size: 0.9rem;
    font-weight: 300;
    letter-spacing: 0.15em;
    text-transform: uppercase;
  }
  .pulse-heart {
    display: inline-block;
    animation: heartbeat 1.2s ease-in-out infinite;
    font-size: 2rem;
    margin-bottom: 0.5rem;
  }
  @keyframes heartbeat {
    0%, 100% { transform: scale(1); }
    15%       { transform: scale(1.35); }
    30%       { transform: scale(1.1); }
    45%       { transform: scale(1.3); }
  }

  /* ── ALERT BANNER ── */
  .alert-banner {
    display: none;
    background: linear-gradient(135deg, rgba(255,45,120,0.2), rgba(255,0,60,0.15));
    border: 1px solid var(--pink-bright);
    border-radius: 12px;
    padding: 1rem 1.5rem;
    margin-bottom: 2rem;
    text-align: center;
    animation: alertPulse 1s ease-in-out infinite;
    box-shadow: var(--glow);
  }
  .alert-banner.show { display: block; }
  .alert-banner span {
    font-size: 1rem;
    font-weight: 600;
    color: var(--pink-bright);
    letter-spacing: 0.05em;
  }
  @keyframes alertPulse {
    0%, 100% { box-shadow: 0 0 10px rgba(255,45,120,0.4); }
    50%       { box-shadow: 0 0 30px rgba(255,45,120,0.8); }
  }

  /* ── STATUS BAR ── */
  .status-bar {
    display: flex;
    align-items: center;
    justify-content: center;
    gap: 1.5rem;
    margin-bottom: 2rem;
    flex-wrap: wrap;
  }
  .status-dot {
    display: flex;
    align-items: center;
    gap: 0.5rem;
    font-size: 0.8rem;
    color: rgba(255,245,248,0.6);
    letter-spacing: 0.08em;
    text-transform: uppercase;
  }
  .dot {
    width: 8px; height: 8px;
    border-radius: 50%;
    background: #4caf50;
    box-shadow: 0 0 8px #4caf50;
    animation: blink 2s ease-in-out infinite;
  }
  .dot.offline { background: #f44336; box-shadow: 0 0 8px #f44336; }
  .dot.warning { background: var(--pink-bright); box-shadow: var(--glow-soft); }
  @keyframes blink {
    0%, 100% { opacity: 1; }
    50%       { opacity: 0.4; }
  }

  /* ── GRID ── */
  .grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(220px, 1fr));
    gap: 1.25rem;
    margin-bottom: 2rem;
  }

  /* ── METRIC CARD ── */
  .card {
    background: linear-gradient(145deg, var(--black-card), var(--black-light));
    border: 1px solid rgba(255,45,120,0.15);
    border-radius: 20px;
    padding: 1.75rem 1.5rem;
    position: relative;
    overflow: hidden;
    transition: transform 0.3s ease, box-shadow 0.3s ease;
  }
  .card:hover {
    transform: translateY(-4px);
    box-shadow: 0 12px 40px rgba(255,45,120,0.2);
    border-color: rgba(255,45,120,0.4);
  }
  .card::before {
    content: '';
    position: absolute;
    top: -40px; right: -40px;
    width: 100px; height: 100px;
    background: radial-gradient(circle, rgba(255,45,120,0.12) 0%, transparent 70%);
    border-radius: 50%;
    pointer-events: none;
  }
  .card.featured {
    border-color: rgba(255,45,120,0.4);
    background: linear-gradient(145deg, #1f1030, #2a1a40);
    grid-column: span 2;
  }
  @media (max-width: 600px) { .card.featured { grid-column: span 1; } }

  .card-icon {
    font-size: 1.8rem;
    margin-bottom: 0.75rem;
    display: block;
  }
  .card-label {
    font-size: 0.72rem;
    font-weight: 600;
    text-transform: uppercase;
    letter-spacing: 0.15em;
    color: var(--pink-soft);
    margin-bottom: 0.5rem;
  }
  .card-value {
    font-family: 'Playfair Display', serif;
    font-size: 2.8rem;
    font-weight: 700;
    color: var(--white);
    line-height: 1;
    transition: color 0.3s;
  }
  .card-value.alert-val { color: var(--pink-bright); text-shadow: var(--glow); }
  .card-unit {
    font-family: 'Raleway', sans-serif;
    font-size: 1rem;
    font-weight: 300;
    color: rgba(255,245,248,0.5);
    margin-left: 4px;
  }
  .card-sub {
    margin-top: 0.5rem;
    font-size: 0.78rem;
    color: rgba(255,245,248,0.45);
  }
  .status-badge {
    display: inline-block;
    margin-top: 0.6rem;
    padding: 0.25rem 0.7rem;
    border-radius: 20px;
    font-size: 0.72rem;
    font-weight: 600;
    letter-spacing: 0.05em;
    text-transform: uppercase;
  }
  .badge-ok      { background: rgba(76,175,80,0.15);  color: #81c784; border: 1px solid rgba(76,175,80,0.3); }
  .badge-warn    { background: rgba(255,45,120,0.15); color: var(--pink-bright); border: 1px solid rgba(255,45,120,0.4); }
  .badge-waiting { background: rgba(255,255,255,0.05); color: rgba(255,245,248,0.4); border: 1px solid rgba(255,255,255,0.1); }

  /* ── HEART RATE BAR ── */
  .hr-bar-wrap {
    margin-top: 1rem;
    height: 4px;
    background: rgba(255,255,255,0.08);
    border-radius: 2px;
    overflow: hidden;
  }
  .hr-bar {
    height: 100%;
    background: linear-gradient(90deg, var(--pink-bright), var(--pink-soft));
    border-radius: 2px;
    transition: width 0.8s ease;
    box-shadow: var(--glow-soft);
  }

  /* ── ECGLINE ── */
  .ecg-wrap {
    background: linear-gradient(145deg, var(--black-card), var(--black-light));
    border: 1px solid rgba(255,45,120,0.15);
    border-radius: 20px;
    padding: 1.75rem;
    margin-bottom: 2rem;
  }
  .ecg-title {
    font-size: 0.72rem;
    font-weight: 600;
    text-transform: uppercase;
    letter-spacing: 0.15em;
    color: var(--pink-soft);
    margin-bottom: 1rem;
  }
  canvas#ecg {
    width: 100%;
    height: 80px;
    display: block;
    border-radius: 8px;
  }

  /* ── FOOTER / INFO BAR ── */
  .info-bar {
    display: flex;
    justify-content: space-between;
    align-items: center;
    flex-wrap: wrap;
    gap: 0.75rem;
    padding: 1.25rem 1.5rem;
    background: linear-gradient(145deg, var(--black-card), var(--black-light));
    border: 1px solid rgba(255,45,120,0.12);
    border-radius: 16px;
    margin-bottom: 2rem;
    font-size: 0.78rem;
    color: rgba(255,245,248,0.45);
  }
  .info-bar span { display: flex; align-items: center; gap: 0.4rem; }

  /* ── FOOTER ── */
  footer {
    text-align: center;
    padding: 1.5rem 0;
    font-size: 0.78rem;
    color: rgba(255,245,248,0.25);
    letter-spacing: 0.08em;
  }
  footer span { color: var(--pink-bright); }

  /* ── REFRESH indicator ── */
  .refresh-ring {
    display: inline-block;
    width: 14px; height: 14px;
    border: 2px solid rgba(255,45,120,0.3);
    border-top-color: var(--pink-bright);
    border-radius: 50%;
    animation: spin 1s linear infinite;
    vertical-align: middle;
    margin-right: 4px;
  }
  .refresh-ring.paused { animation-duration: 0s; border-top-color: #4caf50; }
  @keyframes spin { to { transform: rotate(360deg); } }
</style>
</head>
<body>

<!-- Floating hearts -->
<div class="hearts-bg" id="heartsContainer"></div>

<div class="wrapper">
  <header>
    <div class="pulse-heart">💗</div>
    <div class="header-line"></div>
    <h1>Heart<span>Monitor</span></h1>
    <p>Valentine Edition &nbsp;•&nbsp; Real-Time Health Dashboard</p>
  </header>

  <!-- Alert Banner -->
  <div class="alert-banner" id="alertBanner">
    <span id="alertText">⚠️ Alert</span>
  </div>

  <!-- Status Bar -->
  <div class="status-bar">
    <div class="status-dot"><span class="dot" id="connDot"></span><span id="connStatus">Connecting...</span></div>
    <div class="status-dot"><span class="dot" id="fingerDot" style="background:#888;box-shadow:none"></span><span id="fingerStatus">No finger detected</span></div>
    <div class="status-dot"><span class="refresh-ring" id="refreshRing"></span><span id="lastUpdate">—</span></div>
  </div>

  <!-- Metric Cards -->
  <div class="grid">
    <!-- Heart Rate — featured -->
    <div class="card featured" id="cardHR">
      <span class="card-icon">💓</span>
      <div class="card-label">Heart Rate</div>
      <div>
        <span class="card-value" id="hrVal">—</span>
        <span class="card-unit">bpm</span>
      </div>
      <div class="hr-bar-wrap">
        <div class="hr-bar" id="hrBar" style="width:0%"></div>
      </div>
      <div class="card-sub">Normal: 60–100 bpm</div>
      <span class="status-badge badge-waiting" id="hrBadge">Waiting for finger</span>
    </div>

    <!-- SpO2 -->
    <div class="card" id="cardSpO2">
      <span class="card-icon">🫁</span>
      <div class="card-label">Blood Oxygen (SpO₂)</div>
      <div>
        <span class="card-value" id="spo2Val">—</span>
        <span class="card-unit">%</span>
      </div>
      <div class="card-sub">Normal: ≥95%</div>
      <span class="status-badge badge-waiting" id="spo2Badge">Waiting</span>
    </div>

    <!-- Temperature -->
    <div class="card" id="cardTemp">
      <span class="card-icon">🌡️</span>
      <div class="card-label">Body Temperature</div>
      <div>
        <span class="card-value" id="tempVal">—</span>
        <span class="card-unit">°C</span>
      </div>
      <div class="card-sub">Normal: 36.1–37.2 °C</div>
      <span class="status-badge badge-waiting" id="tempBadge">Reading...</span>
    </div>

    <!-- Humidity -->
    <div class="card" id="cardHumid">
      <span class="card-icon">💧</span>
      <div class="card-label">Humidity</div>
      <div>
        <span class="card-value" id="humidVal">—</span>
        <span class="card-unit">%</span>
      </div>
      <div class="card-sub">Comfort: 40–60%</div>
      <span class="status-badge badge-waiting" id="humidBadge">Reading...</span>
    </div>
  </div>

  <!-- ECG Line -->
  <div class="ecg-wrap">
    <div class="ecg-title">💗 Live Heartbeat Waveform (Simulated)</div>
    <canvas id="ecg"></canvas>
  </div>

  <!-- Info Bar -->
  <div class="info-bar">
    <span>📶 <span id="rssiVal">—</span> dBm</span>
    <span>🌐 <span id="ipVal">—</span></span>
    <span>⏱ Uptime: <span id="uptimeVal">—</span></span>
  </div>

  <footer>Made with <span>♥</span> — ESP8266 Valentine Health Monitor &nbsp;|&nbsp; Auto-refresh every 2s</footer>
</div>

<script>
// ── Floating hearts background
(function() {
  const c = document.getElementById('heartsContainer');
  const hearts = ['♥','❤','💕','💗','💖','💓'];
  for (let i = 0; i < 18; i++) {
    const s = document.createElement('span');
    s.className = 'heart-float';
    s.textContent = hearts[i % hearts.length];
    s.style.left = (Math.random() * 100) + '%';
    s.style.fontSize = (0.8 + Math.random() * 1.5) + 'rem';
    s.style.animationDuration = (12 + Math.random() * 18) + 's';
    s.style.animationDelay = (-Math.random() * 20) + 's';
    c.appendChild(s);
  }
})();

// ── ECG Canvas
const ecgCanvas = document.getElementById('ecg');
const ctx = ecgCanvas.getContext('2d');
let ecgPoints = [];
let ecgX = 0;
let bpmForECG = 72;

function resizeECG() {
  ecgCanvas.width  = ecgCanvas.offsetWidth;
  ecgCanvas.height = ecgCanvas.offsetHeight || 80;
}
resizeECG();
window.addEventListener('resize', resizeECG);

function ecgWaveformY(x, bpm) {
  const W = ecgCanvas.width;
  const period = Math.max(30, W / (bpm / 5));
  const t = (x % period) / period;
  if (t < 0.05) return 0;
  if (t < 0.10) return -5 * Math.sin((t - 0.05) / 0.05 * Math.PI);
  if (t < 0.15) return 0;
  if (t < 0.20) return -35 * Math.sin((t - 0.15) / 0.05 * Math.PI);
  if (t < 0.22) return 12 * Math.sin((t - 0.20) / 0.02 * Math.PI);
  if (t < 0.32) return -8 * Math.sin((t - 0.22) / 0.10 * Math.PI);
  return 0;
}

function drawECG() {
  const W = ecgCanvas.width, H = ecgCanvas.height;
  ctx.clearRect(0, 0, W, H);
  // grid
  ctx.strokeStyle = 'rgba(255,45,120,0.07)';
  ctx.lineWidth = 1;
  for (let x = 0; x < W; x += 40) {
    ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, H); ctx.stroke();
  }
  for (let y = 0; y < H; y += 20) {
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(W, y); ctx.stroke();
  }
  // wave
  const grad = ctx.createLinearGradient(0, 0, W, 0);
  grad.addColorStop(0, 'rgba(255,45,120,0.1)');
  grad.addColorStop(0.5, '#ff2d78');
  grad.addColorStop(1, 'rgba(255,45,120,0.1)');
  ctx.strokeStyle = grad;
  ctx.lineWidth = 2.5;
  ctx.shadowColor = '#ff2d78';
  ctx.shadowBlur = 8;
  ctx.beginPath();
  for (let x = 0; x < W; x++) {
    const y = H / 2 + ecgWaveformY(x + ecgX, bpmForECG);
    if (x === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  }
  ctx.stroke();
  ctx.shadowBlur = 0;
  ecgX = (ecgX + 1.5) % ecgCanvas.width;
  requestAnimationFrame(drawECG);
}
drawECG();

// ── Data fetch & UI update
function formatUptime(s) {
  const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), sec = s % 60;
  return (h ? h + 'h ' : '') + (m ? m + 'm ' : '') + sec + 's';
}

function setBadge(el, state) {
  el.className = 'status-badge';
  if (state === 'ok')   { el.classList.add('badge-ok');      el.textContent = '✓ Normal'; }
  if (state === 'warn') { el.classList.add('badge-warn');     el.textContent = '⚠ Alert';  }
  if (state === 'wait') { el.classList.add('badge-waiting');  el.textContent = 'Waiting…'; }
  if (state === 'read') { el.classList.add('badge-waiting');  el.textContent = 'Reading…'; }
}

let lastFetch = Date.now();

async function fetchData() {
  const ring = document.getElementById('refreshRing');
  ring.classList.remove('paused');
  try {
    const res = await fetch('/data');
    const d   = await res.json();
    ring.classList.add('paused');
    lastFetch = Date.now();
    document.getElementById('lastUpdate').textContent =
      'Updated ' + new Date().toLocaleTimeString();

    // Connection dot
    document.getElementById('connDot').className = 'dot';
    document.getElementById('connStatus').textContent = 'Connected';

    // Finger
    const fDot = document.getElementById('fingerDot');
    const fSt  = document.getElementById('fingerStatus');
    if (d.fingerDetect) {
      fDot.style.background = '#ff2d78';
      fDot.style.boxShadow  = '0 0 8px #ff2d78';
      fSt.textContent = 'Finger detected';
      bpmForECG = d.heartRate > 20 ? d.heartRate : 72;
    } else {
      fDot.style.background = '#888';
      fDot.style.boxShadow  = 'none';
      fSt.textContent = 'Place finger on sensor';
    }

    // Heart Rate
    const hrEl    = document.getElementById('hrVal');
    const hrBadge = document.getElementById('hrBadge');
    if (d.hrValid && d.heartRate > 0) {
      hrEl.textContent = d.heartRate;
      hrEl.classList.toggle('alert-val', d.heartRate > 100 || d.heartRate < 60);
      document.getElementById('hrBar').style.width =
        Math.min(100, (d.heartRate / 180) * 100) + '%';
      setBadge(hrBadge, (d.heartRate >= 60 && d.heartRate <= 100) ? 'ok' : 'warn');
    } else {
      hrEl.textContent = '—';
      hrEl.classList.remove('alert-val');
      document.getElementById('hrBar').style.width = '0%';
      setBadge(hrBadge, 'wait');
    }

    // SpO2
    const spo2El  = document.getElementById('spo2Val');
    const spo2Bdg = document.getElementById('spo2Badge');
    if (d.spo2Valid && d.spO2 > 0) {
      spo2El.textContent = d.spO2;
      spo2El.classList.toggle('alert-val', d.spO2 < 95);
      setBadge(spo2Bdg, d.spO2 >= 95 ? 'ok' : 'warn');
    } else {
      spo2El.textContent = '—';
      spo2El.classList.remove('alert-val');
      setBadge(spo2Bdg, 'wait');
    }

    // Temperature
    const tempEl  = document.getElementById('tempVal');
    const tempBdg = document.getElementById('tempBadge');
    if (d.temperature > 0) {
      tempEl.textContent = parseFloat(d.temperature).toFixed(1);
      const ok = d.temperature >= 36.1 && d.temperature <= 37.5;
      tempEl.classList.toggle('alert-val', !ok);
      setBadge(tempBdg, ok ? 'ok' : 'warn');
    } else {
      setBadge(tempBdg, 'read');
    }

    // Humidity
    const humidEl  = document.getElementById('humidVal');
    const humidBdg = document.getElementById('humidBadge');
    if (d.humidity > 0) {
      humidEl.textContent = Math.round(d.humidity);
      const ok = d.humidity >= 40 && d.humidity <= 60;
      humidEl.classList.toggle('alert-val', !ok);
      setBadge(humidBdg, ok ? 'ok' : 'warn');
    } else {
      setBadge(humidBdg, 'read');
    }

    // Alert banner
    const banner = document.getElementById('alertBanner');
    if (d.alertActive && d.alertMsg) {
      banner.classList.add('show');
      document.getElementById('alertText').textContent = d.alertMsg;
    } else {
      banner.classList.remove('show');
    }

    // Info bar
    document.getElementById('rssiVal').textContent  = d.rssi;
    document.getElementById('ipVal').textContent    = d.ip;
    document.getElementById('uptimeVal').textContent = formatUptime(d.uptime);

  } catch(e) {
    document.getElementById('connDot').className = 'dot offline';
    document.getElementById('connStatus').textContent = 'Disconnected';
    ring.classList.remove('paused');
  }
}

fetchData();
setInterval(fetchData, 2000);
</script>
</body>
</html>
)rawhtml";

  server.send(200, "text/html", html);
}

void handleHistory() {
  server.send(200, "application/json", "{\"msg\":\"History not implemented yet\"}");
}
