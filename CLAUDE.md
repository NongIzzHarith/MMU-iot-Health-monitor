# ACE6263 - Embedded IoT Group Project

> Project root context for the wearable health monitor. Auto-loaded by Claude Code.
> Last updated: 9 June 2026

## Course / submission facts

- **Subject:** ACE6263 - Embedded Systems
- **Released:** 27 April 2026 (Week 5)
- **Interim progress report:** Sat 23 May 2026 (past)
- **Final submission:** Fri **26 June 2026** (Week 13) - live deadline
- **Weight:** 15% of course (graded out of 30, scaled)
- **Late penalty:** -1.5% per day
- **Team size:** 4 members

## Hard requirements (from the brief)

- >= 3 sensor types (4-person team)
- >= 3 actuator types (4-person team)
- Remote monitoring AND remote control via an IoT platform
- GitHub repo with regular commits per member (3 marks)
- Aligned to a UN SDG
- Final report 6-10 pages, 12pt Times New Roman, single-spacing, A4
- Bill of materials with quantity, price, justification
- 1-page individual reflection per member (specific contributions)
- Final zip: source code + Word report + landscape video w/ subtitles

## Mark breakdown (out of 30)

| Component | Marks |
|---|---|
| Interim progress (hardware + software) | 2 |
| Report (intro + discussion + conclusion + BOM) | 8 |
| GitHub activity (commit regularity + quality) | 3 |
| Video | 2 |
| Presentation + demo (system + IoT + individual Q&A) | 15 |
| **Total** | **30 = 15%** |

Biggest single bucket = presentation + individual Q&A (15). Every member must be able to defend the whole system, not just their lane.

---

## Locked decisions

| Item | Decision |
|---|---|
| **Topic** | Wearable health monitoring system (inspired by TikTok @zon.projek) |
| **SDG** | SDG 3 - Good Health and Well-being |
| **Imagined user** | TBD - elderly living alone / post-surgery patient / general wellness |
| **MCU** | ESP32 DevKit V1 (Wi-Fi built in, plenty of GPIO, Blynk-friendly) |
| **IoT platform** | Blynk (matches TikTok reference, free tier sufficient) |
| **Form factor** | Wearable (wrist + chest electrodes for ECG); breadboard for interim |
| **Build philosophy** | Keep simple. Minimum that meets the rubric. No scope creep. |

## Sensors (3 types - meets minimum)

| # | Sensor | Measures | Interface | Why |
|---|---|---|---|---|
| 1 | **DS18B20** | Body / ambient temperature | 1-Wire | Cheap, +/-0.5C, waterproof - works for skin contact |
| 2 | **MAX30102** | Heart rate + SpO2 | I2C | Matches TikTok reference. Optical heart sensing. |
| 3 | **AD8232** | ECG waveform | Analog | Electrical heart sensing - distinct from MAX30102. Looks medical-grade in demo. |

## Actuators (3 types - meets minimum)

| # | Actuator | Mode | Driver | Why |
|---|---|---|---|---|
| 1 | **Active buzzer 5V** | Audible alert | Direct GPIO (low current) | Loud alert on abnormal vitals / fall |
| 2 | **WS2812 NeoPixel (1 LED or short strip)** | Visual status | Direct data line | Green / yellow / red status colour |
| 3 | **Coin vibration motor** | Silent / tactile alert | NPN transistor (2N2222) + 1k base resistor + flyback diode | Silent wearable alert |

**IMPORTANT:** Vibration motor MUST be driven via transistor - exceeds ESP32 GPIO current limit if connected directly. Include in BOM.

## Remote control story (rubric requires control, not just monitoring)

The actuators are on-body, but the Blynk dashboard can:

- Fire a "Test alert" (buzzer + vibration + LED for 3s)
- Toggle "Silent mode" (suppress buzzer, keep LED + vibration)
- Set LED brightness slider
- "Find my wearable" button (10s loud buzz)
- Update threshold values live (HR / SpO2 / temp cutoffs)

This counts as remote control. State this explicitly in the report.

---

## Alert logic / thresholds

| Metric | Normal | Warning | Alert | Action on alert |
|---|---|---|---|---|
| Heart Rate (BPM) | 50-100 | 40-49 or 101-120 | <40 or >120 | LED red + buzzer + vibration + Blynk push |
| SpO2 (%) | >=95 | 90-94 | <90 | LED red + buzzer + vibration + Blynk push |
| Body temp (C) | 36.1-37.5 | 37.6-38.5 | >38.5 or <35 | LED red + buzzer + Blynk push (no vibration) |
| ECG (interpretation) | Regular rhythm | Occasional irregularity | Sustained arrhythmia / no signal | LED red + buzzer + push |
| (Fall removed - no MPU6050) | - | - | - | - |

**Persistence rule:** 3 consecutive bad samples (~3s) before escalating. Single bad reading = noise, ignored.

## Sampling rates

- HR / SpO2 / temp: 1 Hz
- ECG: 250 Hz (analog read; downsample to 50 Hz before Blynk push to save bandwidth)
- Push to Blynk: 1 Hz for vitals; immediately on alert event

## Smoothing

Rolling median of last 5 samples before threshold check. Reduces dashboard jitter and false alerts.

---

## Bill of materials (starter)

| Component | Qty | RM (indicative) | Notes |
|---|---|---|---|
| ESP32 DevKit V1 | 1 | 20-30 | Main MCU |
| MAX30102 module | 1 | 10-15 | I2C |
| AD8232 ECG module + 3 electrode pads | 1 | 30-50 | Analog. Buy spare pads (consumable). |
| DS18B20 (waterproof) | 1 | 8-12 | 1-Wire, needs 4.7k pull-up |
| Active buzzer 5V | 1 | 2-4 | Direct GPIO |
| WS2812 NeoPixel (1 or 8-LED strip) | 1 | 5-15 | Data line + 5V + GND |
| Coin vibration motor | 1 | 3-5 | Needs transistor driver |
| 2N2222 NPN transistor + 1k resistor + 1N4007 diode | 1 set | 2 | Vibration motor driver |
| Breadboard + jumper wires | 1 set | 15-25 | |
| USB powerbank (5V) | 1 | 25-40 | Portable for demo |
| Perfboard + headers (final build) | 1 set | 10-15 | |
| Enclosure (3D print or cardboard) | 1 | 0-30 | Cardboard fine for interim |
| **Total** | | **~RM 130-240** | ~RM 35-60 per person |

Buy 2 of the cheap sensors (MAX30102, DS18B20) for redundancy - DOA is common on Shopee.

---

## Roles (4 lanes)

| Lane | Owns | Interim deliverable | Risk if missed |
|---|---|---|---|
| **Hardware Lead** | Wiring, soldering, enclosure, sensors physically reading | Photo of working sensors on breadboard | No demo |
| **Firmware Lead** | ESP32 code (Arduino IDE), sensor reads, thresholds, actuator control, Blynk | GitHub repo with running .ino, serial output of sensor values | No data flowing |
| **IoT / Dashboard Lead** | Blynk dashboard layout, virtual pins, push notifications, control widgets | Blynk project shared with team, dummy values visible | No remote control = fail rubric |
| **Report / PM Lead** | Interim + final report draft, BOM tracking, GitHub hygiene, meeting notes | Interim report draft | Lose 8 of 30 marks |

**Cross-train:** individual Q&A is 5 marks each. Everyone must explain wiring, code, dashboard.

---

## Blynk dashboard layout (virtual pins)

1. Big HR gauge (BPM) - V0
2. SpO2 gauge (%) - V1
3. Temperature gauge (C) - V2
4. ECG live chart (last 10s) - V3
5. Status LED indicator (green/yellow/red mirror) - V4
6. Event log (last 10 alerts with timestamps) - V5
7. **CONTROLS:** Test alert button (V10), Silent mode toggle (V11), Find-my-wearable button (V12), LED brightness slider (V13)
8. Threshold sliders: HR low alert (V20), HR high alert (V21), SpO2 alert (V22), Temp high alert (V23)

---

## Pin map (ESP32)

| Pin | Use |
|---|---|
| GPIO 21 (SDA) | I2C - MAX30102 |
| GPIO 22 (SCL) | I2C - MAX30102 |
| GPIO 4 | 1-Wire - DS18B20 (with 4.7k pull-up to 3.3V) |
| GPIO 34 (ADC1_CH6) | Analog in - AD8232 OUTPUT |
| GPIO 32 | AD8232 LO+ (lead-off detect) |
| GPIO 33 | AD8232 LO- |
| GPIO 25 | Buzzer |
| GPIO 26 | Vibration motor (via 2N2222 base) |
| GPIO 27 | WS2812 NeoPixel data |

5V from USB / powerbank -> ESP32 VIN. 3.3V from ESP32 -> AD8232, MAX30102, DS18B20. Common ground throughout.

---

## Repo file layout

```
ace6263-health-monitor/
|-- CLAUDE.md
|-- BOM.md
|-- docs/                  (block-diagram, flowchart, wiring-diagram, interim report)
|-- firmware/
|   |-- health-monitor.ino
|-- dashboard/             (Blynk export) + local Streamlit dashboard.py
|-- media/                 (demo video, photos)
|-- report/                (final report + per-member reflections)
```

In THIS workspace: firmware lives at `firmware/health-monitor.ino`; the local Streamlit
monitor is `dashboard.py` (secondary local view - Blynk is the graded IoT platform).

---

## Working notes for Claude Code

When writing firmware:

- Arduino IDE / PlatformIO with ESP32 board package
- Libraries: `Blynk`, `SparkFun MAX3010x Pulse and Proximity Sensor Library`, `DallasTemperature`, `OneWire`, `Adafruit NeoPixel`
- ECG: read with `analogRead(34)`; lead-off detect on pins 32 + 33
- Don't add features beyond the locked-decisions table without asking
- Clear variable names, comments explaining medical context, no magic numbers (use `#define` for thresholds)
- Threshold values must be settable via Blynk virtual pins (tune live during demo)

The local Streamlit dashboard (`dashboard.py`) mirrors the same sensors, thresholds, and
actuator logic for offline/demo viewing. It defaults to a Simulation data source so it
runs without hardware. Keep its logic in sync with the firmware thresholds.

## Source TikTok (reference, not blueprint)

- https://www.tiktok.com/@zon.projek/video/7238514020695788801
- Stack: Arduino + Blynk + accelerometer + MAX30102 (HR + SpO2)
- Why we deviate: TikTok has zero actuators (fails rubric) and no ECG (we differentiate)

@AGENTS.md
