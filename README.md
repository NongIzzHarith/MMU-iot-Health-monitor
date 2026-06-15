# 🩺 Health Monitoring System

ACE6263 Embedded IoT group project — a **wearable health monitor** built on an ESP32.
Aligned to **UN SDG 3 (Good Health & Well-being)**.

The ESP32 reads body vitals from its sensors, shows them on an onboard OLED, drives
status actuators, and hosts a small Wi-Fi HTTP server. A local **Streamlit dashboard**
connects directly to the device (no cloud) to display the vitals and send control commands.

> Prototype only — **not a medical device**.

## Team

| # | Name | ID |
|---|------|----|
| 1 | Nong Izz Harith Bin Nong Yahaya | 1211104520 |
| 2 | Parvin A/L Ramesh | 1211102789 |
| 3 | Adam Haiqal Bin Mohd Azman | 1221304779 |
| 4 | Fatin Najihah Binti Amran Sani | 1201101858 |

## Hardware

**MCU:** ESP32 DevKit V1

| Type | Component | Measures / Action |
|------|-----------|-------------------|
| Sensor | MAX30102 | Heart rate + SpO₂ |
| Sensor | DS18B20 | Body temperature |
| Actuator | Active buzzer | Audible alert |
| Actuator | HW-479 RGB LED | Status colour (green/yellow/red) |
| Actuator | Vibration motor | Silent tactile alert |
| Display | SSD1306 128×64 OLED | On-device readings |

### Pin map (ESP32 DevKit V1)

| Component | Pin | GPIO |
|-----------|-----|------|
| MAX30102 + OLED — SDA | D21 | 21 |
| MAX30102 + OLED — SCL | D22 | 22 |
| DS18B20 data | D4 | 4 (internal pull-up enabled) |
| Buzzer | D25 | 25 |
| Vibration (via 2N2222) | D26 | 26 |
| RGB LED — R / G / B | D27 / D14 / D13 | 27 / 14 / 13 |

OLED VCC → 5V; MAX30102 VIN → 5V; DS18B20 VCC → 3V3. Common ground throughout.
MAX30102 and OLED share the I²C bus (addresses 0x57 and 0x3C).

## Alert logic

| Metric | Normal | Warning | Alert |
|--------|--------|---------|-------|
| Heart Rate (BPM) | 50–100 | 40–49 / 101–120 | <40 / >120 |
| SpO₂ (%) | ≥95 | 90–94 | <90 |
| Body Temp (°C) | ≤37.5 | 37.6–38.5 | >38.5 (fever only) |

An alert must persist for **3 consecutive samples (~3 s)** before the buzzer/LED/vibration
escalate. On alert: LED red + buzzer beeps. Readings show `--` until a real signal is present.

## Firmware (`firmware/health-monitor/`)

Open `firmware/health-monitor/health-monitor.ino` in the Arduino IDE (ESP32 board package).

1. Set your **2.4 GHz** Wi-Fi `ssid` / `pass` at the top of the sketch (ESP32 can't use 5 GHz).
2. Install libraries: `SparkFun MAX3010x`, `DallasTemperature`, `OneWire`, `Adafruit SSD1306`, `Adafruit GFX`.
3. Flash. The OLED shows **"Connecting WiFi…" → device IP → live vitals**. The IP is also printed to Serial (115200 baud).

The device serves:
- `GET /data` → JSON `{hr, spo2, temp, status, buzzer, vibration, …}`
- `GET /cmd?test=1` / `?find=1` / `?silent=1` / `?brightness=80` / threshold setters

## Dashboard (`dashboard.py`)

Local Streamlit monitor that polls the ESP32 directly over HTTP.

```bash
python3 -m venv venv && source venv/bin/activate
pip install -r requirements.txt
streamlit run dashboard.py
```

In the sidebar, set **ESP32 base URL** to the IP shown on the OLED (e.g. `http://10.57.165.104`).
The laptop must be on the **same Wi-Fi** as the ESP32.

## Repo layout

```
.
├── dashboard.py                       # Streamlit local dashboard
├── requirements.txt
├── firmware/
│   ├── health-monitor/health-monitor.ino   # main ESP32 firmware (direct HTTP, no cloud)
│   └── blynk-version/                       # alternative Blynk build (reference)
├── CLAUDE.md                          # project brief / context
└── README.md
```
