/*
 * ACE6263 - Wearable Health Monitoring System (SDG 3: Good Health & Well-being)
 * DIRECT CONNECTION build - ESP32 hosts its own Wi-Fi HTTP server. No Blynk / no cloud.
 * ----------------------------------------------------------------------------
 * Board: ESP32 DevKit V1
 *
 * On boot the 0.96" OLED shows "Connecting WiFi...", then the device IP address.
 * After that it shows the live vitals. The Streamlit dashboard (dashboard.py,
 * ESP32 base URL = that IP) polls this device over the same Wi-Fi.
 *
 *   GET  http://<esp-ip>/data            -> JSON vitals + actuator state
 *   GET  http://<esp-ip>/cmd?test=1      -> 3s test alert
 *   GET  http://<esp-ip>/cmd?find=1      -> 10s locate buzzer
 *   GET  http://<esp-ip>/cmd?silent=1    -> silent mode on (0 = off)
 *   GET  http://<esp-ip>/cmd?brightness=80
 *   GET  http://<esp-ip>/cmd?hr_high_alert=120&spo2_alert=90&temp_high_alert=38.5 ...
 *
 * Sensors:   DS18B20 (temp, GPIO4), MAX30102 (HR+SpO2, I2C 21/22)
 * Display:   SSD1306 128x64 OLED (I2C 21/22, addr 0x3C - shares the bus with MAX30102)
 * Actuators: buzzer (GPIO25), HW-479 RGB LED (R=27 G=14 B=13), vibration via 2N2222 (GPIO26)
 *
 * Libraries: SparkFun MAX3010x, DallasTemperature, OneWire, Adafruit NeoPixel,
 *            Adafruit SSD1306, Adafruit GFX
 *            (WiFi.h + WebServer.h ship with the ESP32 board package)
 *
 * Prototype only - NOT a medical device.
 */

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "MAX30105.h"
#include "heartRate.h"
#include "spo2_algorithm.h"
#include <OneWire.h>
#include <DallasTemperature.h>

/* ====== Wi-Fi (same network as the laptop running Streamlit) ====== */
const char* ssid = "YourWiFiSSID";       // <-- set your 2.4 GHz Wi-Fi name before flashing
const char* pass = "YourWiFiPassword";   // <-- set your Wi-Fi password before flashing

WebServer server(80);

/* ====== Pin map (ESP32 DevKit V1) ====== */
#define PIN_SDA       21    // I2C data  - MAX30102 + OLED
#define PIN_SCL       22    // I2C clock - MAX30102 + OLED
#define PIN_DS18B20   4     // 1-Wire (needs 4.7k pull-up to 3.3V)
#define PIN_BUZZER    25    // active buzzer
#define PIN_VIBRATION 26    // vibration motor via 2N2222
#define PIN_LED_R     27    // HW-479 RGB LED - Red   (common cathode)
#define PIN_LED_G     14    // HW-479 RGB LED - Green
#define PIN_LED_B     13    // HW-479 RGB LED - Blue

/* ====== OLED ====== */
#define SCREEN_W 128
#define SCREEN_H 64
#define OLED_ADDR 0x3C
Adafruit_SSD1306 display(SCREEN_W, SCREEN_H, &Wire, -1);

enum Status { NORMAL = 0, WARNING = 1, ALERT = 2 };
const char* STATUS_TXT[] = {"NORMAL", "WARNING", "ALERT"};

/* ====== Thresholds (defaults from brief; tunable via /cmd) ====== */
float hrLowAlert = 40, hrLowWarn = 50, hrHighWarn = 100, hrHighAlert = 120;
float spo2Alert = 90, spo2Warn = 95;
float tempLowAlert = 30.0, tempLowWarn = 30.0, tempHighWarn = 37.5, tempHighAlert = 38.5;

#define PERSISTENCE 3
int badCount = 0;

/* ====== Remote-control state (set via /cmd) ====== */
bool silentMode = false;
int  ledBrightness = 80;
unsigned long testAlertUntil = 0;
unsigned long findUntil = 0;

/* ====== Latest published values (served by /data) ====== */
float gHr = 0, gSpo2 = 0, gTemp = 0;
Status gOverall = NORMAL, gHrS = NORMAL, gSpo2S = NORMAL, gTempS = NORMAL;
String deviceIp = "0.0.0.0";

/* ====== Objects ====== */
MAX30105 particleSensor;
OneWire oneWire(PIN_DS18B20);
DallasTemperature ds18b20(&oneWire);

/* ====== MAX30102 HR beat detection ====== */
const byte RATE_SIZE = 4;
byte rates[RATE_SIZE]; byte rateSpot = 0;
long lastBeat = 0; float beatsPerMinute = 0; int beatAvg = 0;

/* ====== MAX30102 SpO2 rolling buffer ====== */
#define SPO2_BUFFER 100
#define FINGER_IR 5000   // IR above this = finger on the sensor (tuned for this LED current)
uint32_t irBuffer[SPO2_BUFFER], redBuffer[SPO2_BUFFER];
int spo2BufIdx = 0; bool spo2BufReady = false;
int32_t spo2Value = 98; int8_t spo2Valid = 1; int32_t hrAlgo = 0; int8_t hrValid = 0;

/* ====== Validity flags (OLED + JSON show only real-time readings) ====== */
bool fingerPresent = false;
bool gHrValid = false, gSpo2Valid = false, gTempValid = false;
long gIr = 0;
bool gBuzzer = false, gVibration = false;   // tracked state (digitalRead is unreliable on output pins)

unsigned long lastVitals = 0;

/* ====================================================================== */
/* OLED screens                                                            */
/* ====================================================================== */
void oledMessage(const char* l1, const char* l2) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 16); display.println(l1);
  display.setCursor(0, 36); display.println(l2);
  display.display();
}

void oledShowIp() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 8);  display.println("WiFi connected");
  display.drawLine(0, 20, 128, 20, SSD1306_WHITE);
  display.setCursor(0, 28); display.println("Dashboard IP:");
  display.setTextSize(1);
  display.setCursor(0, 44); display.println(deviceIp);
  display.display();
}

void oledShowReadings() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // Header
  display.setTextSize(1);
  display.setCursor(0, 0); display.print("HEALTH MONITOR");
  display.drawLine(0, 11, 128, 11, SSD1306_WHITE);

  // Vitals (show "--" until there is a real live reading)
  display.setCursor(0, 18);
  if (gHrValid)   display.printf("HR   : %3.0f BPM", gHr); else display.print("HR   :  --  BPM");
  display.setCursor(0, 30);
  if (gSpo2Valid) display.printf("SpO2 : %3.0f %%", gSpo2); else display.print("SpO2 :  --  %");
  display.setCursor(0, 42);
  if (gTempValid) display.printf("Temp : %4.1f C", gTemp); else display.print("Temp :  --  C");

  // Status bar
  display.drawLine(0, 53, 128, 53, SSD1306_WHITE);
  display.setCursor(0, 56); display.print("Status: ");
  display.print(STATUS_TXT[gOverall]);
  display.display();
}

/* ====================================================================== */
/* Classification (two-sided ranges from the brief)                        */
/* ====================================================================== */
Status classifyHR(float v)   { if (v < hrLowAlert || v > hrHighAlert) return ALERT; if (v < hrLowWarn || v > hrHighWarn) return WARNING; return NORMAL; }
Status classifySpO2(float v) { if (v < spo2Alert) return ALERT; if (v < spo2Warn) return WARNING; return NORMAL; }
Status classifyTemp(float v) { if (v > tempHighAlert) return ALERT; if (v > tempHighWarn) return WARNING; return NORMAL; }  // fever only; low-temp alert removed

void setRgb(uint8_t r, uint8_t g, uint8_t bl) {
  // Common cathode: HIGH/PWM = on. (If colours are inverted, your module is
  // common anode -> change these to 255 - value.)
  analogWrite(PIN_LED_R, r);
  analogWrite(PIN_LED_G, g);
  analogWrite(PIN_LED_B, bl);
}

void setLed(Status s) {
  uint8_t b = map(ledBrightness, 0, 100, 0, 255);
  if (s == ALERT)        setRgb(b, 0, 0);            // red
  else if (s == WARNING) setRgb(b, (b * 3) / 4, 0);  // amber/yellow
  else                   setRgb(0, b, 0);            // green
}

void updateActuators() {
  bool escalated  = (badCount >= PERSISTENCE);
  bool findActive = (millis() < findUntil);
  setLed(escalated ? gOverall : NORMAL);
  gBuzzer = ((escalated && gOverall == ALERT) && !silentMode) || findActive;
  if (gBuzzer) tone(PIN_BUZZER, 2500); else noTone(PIN_BUZZER);   // passive buzzer needs a frequency to beep
  gVibration = escalated && (gHrS == ALERT || gSpo2S == ALERT);   // temp alert does not vibrate
  digitalWrite(PIN_VIBRATION, gVibration ? HIGH : LOW);
}

/* ====================================================================== */
/* 1 Hz vitals: smooth -> classify -> persistence -> actuators -> OLED      */
/* ====================================================================== */
void readVitals() {
  // --- Body temperature (DS18B20) --- valid only when the sensor is actually connected
  ds18b20.requestTemperatures();
  float tC = ds18b20.getTempCByIndex(0);
  gTempValid = (tC > -50 && tC < 85);    // DS18B20 returns -127 when disconnected
  gTemp = tC;

  // --- SpO2 --- valid only with a finger on the sensor and a good algorithm result
  if (spo2BufReady)
    maxim_heart_rate_and_oxygen_saturation(irBuffer, SPO2_BUFFER, redBuffer, &spo2Value, &spo2Valid, &hrAlgo, &hrValid);
  gSpo2Valid = fingerPresent && spo2Valid && spo2Value > 0 && spo2Value <= 100;
  gSpo2 = spo2Value;

  // --- Heart rate (from the same maxim algorithm that gives SpO2; robust) ---
  gHrValid = fingerPresent && hrValid && hrAlgo > 20 && hrAlgo < 250;
  gHr = hrAlgo;

  // Classify only the metrics that have real data (never alert on missing data)
  gHrS   = gHrValid   ? classifyHR(gHr)     : NORMAL;
  gSpo2S = gSpo2Valid ? classifySpO2(gSpo2) : NORMAL;
  gTempS = gTempValid ? classifyTemp(gTemp) : NORMAL;
  gOverall = max(gHrS, max(gSpo2S, gTempS));
  if (gOverall != NORMAL) badCount++; else badCount = 0;

  if (millis() < testAlertUntil) { gOverall = ALERT; gHrS = ALERT; badCount = max(badCount, PERSISTENCE); }

  updateActuators();
  oledShowReadings();
  Serial.printf("IR:%ld HR:%d(v%d) SpO2:%d(v%d) T:%.1f(v%d) st:%d buz:%d silent:%d\n",
                gIr, (int)gHr, gHrValid, (int)gSpo2, gSpo2Valid, gTemp, gTempValid, gOverall,
                gBuzzer, silentMode);
}

void sampleMax30102() {
  long ir = particleSensor.getIR(), red = particleSensor.getRed();
  gIr = ir;
  fingerPresent = (ir > FINGER_IR);   // finger on the sensor when IR is high
  irBuffer[spo2BufIdx] = ir; redBuffer[spo2BufIdx] = red;
  if (++spo2BufIdx >= SPO2_BUFFER) { spo2BufIdx = 0; spo2BufReady = true; }
  if (ir > FINGER_IR && checkForBeat(ir)) {
    long delta = millis() - lastBeat; lastBeat = millis();
    beatsPerMinute = 60.0 / (delta / 1000.0);
    if (beatsPerMinute > 20 && beatsPerMinute < 255) {
      rates[rateSpot++] = (byte)beatsPerMinute; rateSpot %= RATE_SIZE;
      int sum = 0; for (byte i = 0; i < RATE_SIZE; i++) sum += rates[i];
      beatAvg = sum / RATE_SIZE;
    }
  }
  if (ir < FINGER_IR) beatAvg = 0;
}

/* ====================================================================== */
/* HTTP handlers                                                           */
/* ====================================================================== */
void handleData() {
  String json = "{";
  json += "\"hr\":"   + String(gHr, 0)   + ",";
  json += "\"spo2\":" + String(gSpo2, 0) + ",";
  json += "\"temp\":" + String(gTemp, 1) + ",";
  json += "\"hr_valid\":"   + String(gHrValid ? 1 : 0)   + ",";
  json += "\"spo2_valid\":" + String(gSpo2Valid ? 1 : 0) + ",";
  json += "\"temp_valid\":" + String(gTempValid ? 1 : 0) + ",";
  json += "\"status\":"   + String((int)gOverall)    + ",";
  json += "\"buzzer\":"   + String(gBuzzer ? 1 : 0)    + ",";
  json += "\"vibration\":" + String(gVibration ? 1 : 0) + ",";
  json += "\"silent\":"    + String(silentMode ? 1 : 0)        + ",";
  json += "\"brightness\":" + String(ledBrightness);
  json += "}";
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", json);
}

void handleCmd() {
  if (server.hasArg("test"))       testAlertUntil = millis() + 3000;
  if (server.hasArg("find"))       findUntil = millis() + 10000;
  if (server.hasArg("silent"))     silentMode = (server.arg("silent").toInt() != 0);
  if (server.hasArg("brightness")) ledBrightness = constrain(server.arg("brightness").toInt(), 0, 100);
  if (server.hasArg("hr_low_alert"))    hrLowAlert    = server.arg("hr_low_alert").toFloat();
  if (server.hasArg("hr_high_alert"))   hrHighAlert   = server.arg("hr_high_alert").toFloat();
  if (server.hasArg("spo2_alert"))      spo2Alert     = server.arg("spo2_alert").toFloat();
  if (server.hasArg("temp_high_alert")) tempHighAlert = server.arg("temp_high_alert").toFloat();
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", "{\"ok\":1}");
}

/* ====================================================================== */
void setup() {
  // ====== INITIALIZE SERIAL AND ACTUATORS ======
  // Added by Parvin - Detailed setup comments
  Serial.begin(115200);

  // Configure actuator pins as outputs and ensure they start OFF
  // This prevents accidental beeping/vibration during power-up
  pinMode(PIN_BUZZER, OUTPUT); pinMode(PIN_VIBRATION, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW); digitalWrite(PIN_VIBRATION, LOW);
  
  // Boot beep - confirms device is starting up successfully
  // Frequency 2500Hz is audible but not too harsh
  tone(PIN_BUZZER, 2500); delay(150); noTone(PIN_BUZZER);  // boot beep

  // RGB LED pins - set to NORMAL (green) at startup
  // Green indicates system is ready and all vitals are normal
  pinMode(PIN_LED_R, OUTPUT); pinMode(PIN_LED_G, OUTPUT); pinMode(PIN_LED_B, OUTPUT);
  setLed(NORMAL);

  // ====== INITIALIZE I2C BUS AND DISPLAY ======
  // I2C bus is shared by OLED display and MAX30102 sensor
  // Both devices use GPIO21 (SDA) and GPIO22 (SCL)
  Wire.begin(PIN_SDA, PIN_SCL);

  // Initialize OLED display at address 0x3C
  // If display fails, check wiring and I2C address
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("SSD1306 not found - check wiring/address");
  }

  // Show initial message while WiFi connects
  oledMessage("Health Monitor", "Connecting WiFi...");

  // ====== INITIALIZE DS18B20 TEMPERATURE SENSOR ======
  // Use internal pull-up resistor (no external 4.7k needed)
  // This simplifies wiring and reduces component count
  pinMode(PIN_DS18B20, INPUT_PULLUP);   // ESP32 internal pull-up (no external resistor needed)
  ds18b20.begin();

  // ====== INITIALIZE MAX30102 HEART RATE SENSOR ======
  // Check if sensor is present on I2C bus
  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("MAX30102 not found - check wiring");
  } else {

    // Configure sensor with default settings
    particleSensor.setup();
    // Set LED pulse amplitude for optimal reading
    // 0x3F = maximum brightness for better signal
    particleSensor.setPulseAmplitudeRed(0x3F);
    particleSensor.setPulseAmplitudeIR(0x3F);
  }

  // ====== CONNECT TO WIFI ======
  // IMPORTANT: ESP32 can only connect to 2.4GHz networks (not 5GHz)
  // Wi-Fi credentials must be set at the top of this file
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  Serial.print("Connecting to Wi-Fi");
  
  // Wait until connected (this loop blocks until connection is established)
  while (WiFi.status() != WL_CONNECTED) { delay(400); Serial.print("."); }
  Serial.println();

  // ====== DISPLAY DEVICE IP ADDRESS ======
  // This IP is needed for the Streamlit dashboard to connect
  // User must type this IP into the dashboard sidebar
  deviceIp = WiFi.localIP().toString();
  Serial.print("Device IP: http://");
  Serial.println(deviceIp);   // <-- put this IP into the dashboard sidebar

  // Show IP on OLED for 4 seconds so user can read it
  // Dashboard must be on the same WiFi network
  oledShowIp();        // show the IP first...
  delay(4000);         // ...long enough to read and type it

  // ====== START HTTP SERVER ======
  // Two main endpoints:
  //   GET /data  - Returns JSON with all vitals and actuator states
  //   GET /cmd   - Accepts control commands (test alert, silent mode, etc.)
  server.on("/data", handleData);
  server.on("/cmd", handleCmd);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  server.handleClient();
  sampleMax30102();
  if (millis() - lastVitals >= 1000) { lastVitals = millis(); readVitals(); }  // ...then live readings
}
