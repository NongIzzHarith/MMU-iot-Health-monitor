/*
 * DS18B20 Temperature Test - Minimal
 * 
 * Just reads and displays temperature.
 * Open Serial Monitor at 115200 baud.
 */

#include <OneWire.h>
#include <DallasTemperature.h>

#define ONE_WIRE_BUS 4

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

void setup() {
  Serial.begin(115200);
  pinMode(ONE_WIRE_BUS, INPUT_PULLUP);
  sensors.begin();
}

void loop() {
  sensors.requestTemperatures();
  Serial.print("Temp: ");
  Serial.print(sensors.getTempCByIndex(0));
  Serial.println(" C");
  delay(1000);
}
