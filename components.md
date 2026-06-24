# Components List

Complete list of hardware components used in the ESP32 Health Monitoring System.

---

## Microcontroller

| Component | Model | Description | Quantity |
|---|---|---|---|
| Microcontroller | ESP32 Dev Board MCU | Dual-core 240MHz, Wi-Fi + Bluetooth, 38 pins | 1 |

---

## Sensors

| Component | Model | Description | Quantity |
|---|---|---|---|
| Heart Rate + SpO2 Sensor | MAX30102 | Optical pulse oximetry and heart rate sensor, I2C interface, 1.8V–3.3V | 1 |
| Temperature Sensor | DS18B20 | Waterproof digital temperature sensor, 1-Wire interface, range: -55°C to +125°C | 1 |

---

## Display

| Component | Model | Description | Quantity |
|---|---|---|---|
| OLED Display | 0.96 inch SSD1306 | 128×64 pixel monochrome OLED, I2C interface, 3.3V–5V | 1 |

---

## Passive Components

| Component | Value | Description | Quantity |
|---|---|---|---|
| Resistor | 4.7kΩ | Pull-up resistor for DS18B20 DATA line (between DATA and 3.3V) | 1 |

---

## Wiring

| Component | Wire Type | Quantity |
|---|---|---|
| Jumper wires | Male to Female dupont cables | ~12 |
| Jumper wires | Male to Male dupont cables | ~4 |

---

## Power

| Component | Description | Quantity |
|---|---|---|
| USB Cable | Micro USB, for powering and programming ESP32 | 1 |
| Power source | USB power bank or PC USB port (5V) | 1 |

---

## Pin Connection Summary

### MAX30102 → ESP32
| MAX30102 Pin | ESP32 Pin |
|---|---|
| GND | GND |
| VIN | 3.3V |
| SDA | GPIO 21 |
| SCL | GPIO 22 |
| INT | Not connected |
| 3.3V | Not connected |

### DS18B20 → ESP32
| DS18B20 Pin | ESP32 Pin |
|---|---|
| GND (left leg) | GND |
| DATA (middle leg) | GPIO 4 |
| VDD (right leg) | 3.3V |

> Note: 4.7kΩ resistor must be connected between GPIO 4 and 3.3V.

### OLED SSD1306 → ESP32
| OLED Pin | ESP32 Pin |
|---|---|
| GND | GND |
| VCC | 3.3V |
| SDA | GPIO 21 |
| SCL | GPIO 22 |

> Note: OLED shares the same I2C bus (GPIO 21 + GPIO 22) as the MAX30102. No conflict as they use different I2C addresses (OLED = 0x3C, MAX30102 = 0x57).

---

## Estimated Cost

| Component | Estimated Price (MYR) |
|---|---|
| ESP32 Dev Board | RM 15 – RM 25 |
| MAX30102 module | RM 8 – RM 15 |
| DS18B20 sensor | RM 5 – RM 10 |
| OLED 0.96" SSD1306 | RM 8 – RM 15 |
| Resistor 4.7kΩ | RM 0.10 |
| Jumper wires | RM 3 – RM 5 |
| **Total (estimated)** | **RM 39 – RM 70** |

> Prices based on local Malaysian electronics shops (Shopee, Cytron, PMelectronics).

---

## Where to Buy (Malaysia)

- [Cytron Technologies](https://www.cytron.io) — local Malaysian supplier, reliable
- [PMelectronics](https://www.pmelectronics.com.my) — components and modules
- [Shopee Malaysia](https://shopee.com.my) — search each component name
- [Lazada Malaysia](https://www.lazada.com.my) — alternative online option
