/*
 * ACE6263 - Wearable Health Monitoring System (SDG 3: Good Health & Well-being)
 * ----------------------------------------------------------------------------
 * MCU:        ESP32 DevKit V1
 * Platform:   Blynk IoT (remote monitoring + remote control)
 *
 * Sensors:    DS18B20  - body temperature      (1-Wire, GPIO4, 4.7k pull-up)
 *             MAX30102 - heart rate + SpO2      (I2C,    GPIO21 SDA / GPIO22 SCL)
 *             AD8232   - ECG waveform           (analog, GPIO34; lead-off 32/33)
 *
 * Actuators:  Active buzzer 5V                  (GPIO25, direct)
 *             WS2812 NeoPixel (status LED)      (GPIO27)
 *             Coin vibration motor             (GPIO26 -> 2N2222 base, 1k + flyback diode)
 *
 * Libraries (Arduino Library Manager):
 *   - Blynk
 *   - SparkFun MAX3010x Pulse and Proximity Sensor Library
 *   - DallasTemperature
 *   - OneWire
 *   - Adafruit NeoPixel
 *
 * Prototype only - NOT a medical device. Vitals are indicative.
 */

/* ====== Blynk credentials (fill in from the Blynk console) ====== */
#define BLYNK_TEMPLATE_ID   "TMPLxxxxxxxx"
#define BLYNK_TEMPLATE_NAME "Health Monitor"
#define BLYNK_AUTH_TOKEN    "YourBlynkAuthToken"
#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h"
#include "spo2_algorithm.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_NeoPixel.h>

/* ====== Wi-Fi ====== */
char ssid[] = "YourWiFiSSID";
char pass[] = "YourWiFiPassword";

/* ====== Pin map (matches project brief) ====== */
#define PIN_DS18B20   4     // 1-Wire data (needs 4.7k pull-up to 3.3V)
#define PIN_ECG_OUT   34    // AD8232 analog output (ADC1_CH6, input-only)
#define PIN_ECG_LOP   32    // AD8232 LO+  (lead-off detect)
#define PIN_ECG_LOM   33    // AD8232 LO-  (lead-off detect)
#define PIN_BUZZER    25    // active buzzer
#define PIN_VIBRATION 26    // vibration motor via 2N2222
#define PIN_NEOPIXEL  27    // WS2812 data
#define NUM_PIXELS    1     // single status LED (set to 8 if using a strip)

/* ====== Blynk virtual pins ====== */
#define V_HR          V0
#define V_SPO2        V1
#define V_TEMP        V2
#define V_ECG         V3
#define V_LED_STATUS  V4
#define V_EVENT_LOG   V5
#define V_TEST_ALERT  V10
#define V_SILENT      V11
#define V_FIND        V12
#define V_BRIGHTNESS  V13
#define V_THR_HR_LOW  V20
#define V_THR_HR_HIGH V21
#define V_THR_SPO2    V22
#define V_THR_TEMP    V23

/* ====== Status codes ====== */
enum Status { NORMAL = 0, WARNING = 1, ALERT = 2 };

/* ====== Thresholds (defaults from brief; live-tunable via V20-V23) ====== */
float hrLowAlert  = 40,  hrLowWarn  = 50,  hrHighWarn = 100, hrHighAlert = 120;
float spo2Alert   = 90,  spo2Warn   = 95;
float tempLowAlert = 35.0, tempLowWarn = 36.1, tempHighWarn = 37.5, tempHighAlert = 38.5;

/* ====== Alert escalation (3 consecutive bad samples ~= 3s @ 1Hz) ====== */
#define PERSISTENCE 3
int badCount = 0;

/* ====== Remote-control flags ====== */
bool silentMode      = false;   // suppress buzzer, keep LED + vibration
int  ledBrightness   = 80;      // 0-100 (%)
unsigned long testAlertUntil = 0;
unsigned long findUntil      = 0;

/* ====== Objects ====== */
MAX30105 particleSensor;
OneWire oneWire(PIN_DS18B20);
DallasTemperature ds18b20(&oneWire);
Adafruit_NeoPixel pixel(NUM_PIXELS, PIN_NEOPIXEL, NEO_GRB + NEO_KHZ800);
BlynkTimer timer;

/* ====== MAX30102 heart-rate (beat detection) ====== */
const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
long lastBeat = 0;
float beatsPerMinute = 0;
int   beatAvg = 0;

/* ====== MAX30102 SpO2 (maxim algorithm, rolling buffer) ====== */
#define SPO2_BUFFER 100
uint32_t irBuffer[SPO2_BUFFER];
uint32_t redBuffer[SPO2_BUFFER];
int spo2BufIdx = 0;
bool spo2BufReady = false;
int32_t spo2Value = 98;
int8_t  spo2Valid = 1;
int32_t hrAlgo = 0;
int8_t  hrValid = 0;

/* ====== Rolling median smoothing (last 5 samples) ====== */
#define MED_WINDOW 5
float hrMed[MED_WINDOW]   = {75, 75, 75, 75, 75};
float spo2Med[MED_WINDOW] = {98, 98, 98, 98, 98};
float tempMed[MED_WINDOW] = {36.8, 36.8, 36.8, 36.8, 36.8};
int medIdx = 0;

float median5(float *a) {
  float b[MED_WINDOW];
  memcpy(b, a, sizeof(b));
  for (int i = 0; i < MED_WINDOW - 1; i++)
    for (int j = i + 1; j < MED_WINDOW; j++)
      if (b[j] < b[i]) { float tmp = b[i]; b[i] = b[j]; b[j] = tmp; }
  return b[MED_WINDOW / 2];
}

/* ====== ECG downsampling (read 250 Hz, push 50 Hz to save bandwidth) ====== */
unsigned long lastEcgSample = 0;
int ecgDecimator = 0;

/* ====================================================================== */
/* Blynk control handlers                                                  */
/* ====================================================================== */
BLYNK_WRITE(V_TEST_ALERT) { if (param.asInt()) testAlertUntil = millis() + 3000; }   // 3s test
BLYNK_WRITE(V_FIND)       { if (param.asInt()) findUntil = millis() + 10000; }       // 10s locate buzz
BLYNK_WRITE(V_SILENT)     { silentMode = param.asInt(); }
BLYNK_WRITE(V_BRIGHTNESS) { ledBrightness = constrain(param.asInt(), 0, 100); }

BLYNK_WRITE(V_THR_HR_LOW)  { hrLowAlert  = param.asFloat(); }
BLYNK_WRITE(V_THR_HR_HIGH) { hrHighAlert = param.asFloat(); }
BLYNK_WRITE(V_THR_SPO2)    { spo2Alert   = param.asFloat(); }
BLYNK_WRITE(V_THR_TEMP)    { tempHighAlert = param.asFloat(); }

BLYNK_CONNECTED() {
  // Pull current control widget values on (re)connect
  Blynk.syncVirtual(V_SILENT, V_BRIGHTNESS, V_THR_HR_LOW, V_THR_HR_HIGH, V_THR_SPO2, V_THR_TEMP);
}

/* ====================================================================== */
/* Classification (two-sided ranges from the brief)                        */
/* ====================================================================== */
Status classifyHR(float v) {
  if (v < hrLowAlert || v > hrHighAlert) return ALERT;
  if (v < hrLowWarn  || v > hrHighWarn)  return WARNING;
  return NORMAL;
}
Status classifySpO2(float v) {
  if (v < spo2Alert) return ALERT;
  if (v < spo2Warn)  return WARNING;
  return NORMAL;
}
Status classifyTemp(float v) {
  if (v > tempHighAlert || v < tempLowAlert) return ALERT;
  if (v > tempHighWarn  || v < tempLowWarn)  return WARNING;
  return NORMAL;
}

/* ====================================================================== */
/* Actuators                                                               */
/* ====================================================================== */
void setLed(Status s) {
  uint8_t b = map(ledBrightness, 0, 100, 0, 255);
  uint32_t c;
  if (s == ALERT)        c = pixel.Color(b, 0, 0);          // red
  else if (s == WARNING) c = pixel.Color(b, (b * 3) / 4, 0); // amber
  else                   c = pixel.Color(0, b, 0);          // green
  pixel.setPixelColor(0, c);
  pixel.show();
}

void updateActuators(Status overall, Status hrS, Status spo2S) {
  bool escalated   = (badCount >= PERSISTENCE);
  bool findActive  = (millis() < findUntil);

  // LED mirrors current state immediately (status colour)
  setLed(escalated ? overall : NORMAL);

  // Buzzer: alert (and not silenced) OR find-my-wearable active
  bool buzzer = ((escalated && overall == ALERT) && !silentMode) || findActive;
  digitalWrite(PIN_BUZZER, buzzer ? HIGH : LOW);

  // Vibration: HR or SpO2 alert only (brief: temp alert does NOT vibrate). Silent mode keeps it.
  bool vibrate = escalated && (hrS == ALERT || spo2S == ALERT);
  digitalWrite(PIN_VIBRATION, vibrate ? HIGH : LOW);
}

/* ====================================================================== */
/* 1 Hz vitals task: smooth -> classify -> persistence -> actuators -> push */
/* ====================================================================== */
void readVitalsTask() {
  // --- Body temperature (DS18B20) ---
  ds18b20.requestTemperatures();
  float tC = ds18b20.getTempCByIndex(0);
  if (tC < -50 || tC > 80) tC = tempMed[medIdx];  // bad read -> hold

  // --- SpO2 from rolling buffer (maxim algorithm) ---
  if (spo2BufReady) {
    maxim_heart_rate_and_oxygen_saturation(
        irBuffer, SPO2_BUFFER, redBuffer, &spo2Value, &spo2Valid, &hrAlgo, &hrValid);
  }
  float spo2Now = (spo2Valid && spo2Value > 0) ? spo2Value : spo2Med[medIdx];

  // --- Heart rate from beat detection (beatAvg maintained in loop) ---
  float hrNow = (beatAvg > 20) ? beatAvg : hrMed[medIdx];

  // --- Rolling median smoothing (reduces jitter / single-sample noise) ---
  hrMed[medIdx]   = hrNow;
  spo2Med[medIdx] = spo2Now;
  tempMed[medIdx] = tC;
  medIdx = (medIdx + 1) % MED_WINDOW;

  float hr   = median5(hrMed);
  float spo2 = median5(spo2Med);
  float temp = median5(tempMed);

  // --- Classify + escalate ---
  Status hrS   = classifyHR(hr);
  Status spo2S = classifySpO2(spo2);
  Status tempS = classifyTemp(temp);
  Status overall = max(hrS, max(spo2S, tempS));

  if (overall != NORMAL) badCount++; else badCount = 0;

  // Test alert overrides vitals so the demo can trigger actuators on cue
  if (millis() < testAlertUntil) { overall = ALERT; hrS = ALERT; badCount = max(badCount, PERSISTENCE); }

  updateActuators(overall, hrS, spo2S);

  // --- Push to Blynk (1 Hz) ---
  Blynk.virtualWrite(V_HR,   (int)hr);
  Blynk.virtualWrite(V_SPO2, (int)spo2);
  Blynk.virtualWrite(V_TEMP, temp);
  Blynk.virtualWrite(V_LED_STATUS, overall);  // 0 green / 1 yellow / 2 red

  // Immediate push notification + event log on escalation to ALERT
  if (badCount == PERSISTENCE && overall == ALERT) {
    String msg = "ALERT HR:" + String((int)hr) + " SpO2:" + String((int)spo2) + " T:" + String(temp, 1);
    Blynk.logEvent("vital_alert", msg);
    Blynk.virtualWrite(V_EVENT_LOG, msg);
  }

  Serial.printf("HR:%.0f SpO2:%.0f Temp:%.1f overall:%d bad:%d\n", hr, spo2, temp, overall, badCount);
}

/* ====================================================================== */
/* Continuous MAX30102 sampling for HR beats + SpO2 buffer                 */
/* ====================================================================== */
void sampleMax30102() {
  long irValue = particleSensor.getIR();
  long redValue = particleSensor.getRed();

  // Fill rolling SpO2 buffer
  irBuffer[spo2BufIdx]  = irValue;
  redBuffer[spo2BufIdx] = redValue;
  spo2BufIdx++;
  if (spo2BufIdx >= SPO2_BUFFER) { spo2BufIdx = 0; spo2BufReady = true; }

  // Beat detection -> running average BPM (finger present when IR is high)
  if (irValue > 50000 && checkForBeat(irValue)) {
    long delta = millis() - lastBeat;
    lastBeat = millis();
    beatsPerMinute = 60.0 / (delta / 1000.0);
    if (beatsPerMinute > 20 && beatsPerMinute < 255) {
      rates[rateSpot++] = (byte)beatsPerMinute;
      rateSpot %= RATE_SIZE;
      int sum = 0;
      for (byte i = 0; i < RATE_SIZE; i++) sum += rates[i];
      beatAvg = sum / RATE_SIZE;
    }
  }
  if (irValue < 50000) beatAvg = 0;  // no finger on sensor
}

/* ====================================================================== */
/* ECG: sample analog at ~250 Hz, push ~50 Hz to Blynk; report lead-off    */
/* ====================================================================== */
void sampleEcg() {
  if (micros() - lastEcgSample < 4000) return;   // 4 ms -> 250 Hz
  lastEcgSample = micros();

  // Lead-off detection (AD8232 LO+/LO- go HIGH when an electrode is off)
  if (digitalRead(PIN_ECG_LOP) == HIGH || digitalRead(PIN_ECG_LOM) == HIGH) {
    if (++ecgDecimator >= 5) { ecgDecimator = 0; Blynk.virtualWrite(V_ECG, 0); }
    return;
  }
  int ecg = analogRead(PIN_ECG_OUT);            // 0..4095
  if (++ecgDecimator >= 5) {                    // decimate 250 Hz -> 50 Hz
    ecgDecimator = 0;
    Blynk.virtualWrite(V_ECG, ecg);
  }
}

/* ====================================================================== */
void setup() {
  Serial.begin(115200);

  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_VIBRATION, OUTPUT);
  pinMode(PIN_ECG_LOP, INPUT);
  pinMode(PIN_ECG_LOM, INPUT);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_VIBRATION, LOW);

  pixel.begin();
  pixel.setBrightness(255);
  setLed(NORMAL);

  // DS18B20
  ds18b20.begin();

  // MAX30102
  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("MAX30102 not found - check wiring");
  } else {
    particleSensor.setup();                 // default config
    particleSensor.setPulseAmplitudeRed(0x0A);
    particleSensor.setPulseAmplitudeIR(0x0A);
  }

  // Blynk over Wi-Fi
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  // 1 Hz vitals push
  timer.setInterval(1000L, readVitalsTask);

  Serial.println("Health Monitor ready");
}

void loop() {
  Blynk.run();
  timer.run();
  sampleMax30102();   // continuous (HR beats + SpO2 buffer)
  sampleEcg();        // ~250 Hz analog read, decimated push
}
