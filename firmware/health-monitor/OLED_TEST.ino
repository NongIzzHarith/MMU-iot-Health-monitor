/*
 * Simple OLED Test with Shapes
 * 
 * This code cycles through text and shapes to test the OLED.
 * No Serial Monitor needed.
 * 
 * Connections:
 *   OLED VCC -> ESP32 3.3V
 *   OLED GND -> ESP32 GND
 *   OLED SDA -> GPIO21
 *   OLED SCL -> GPIO22
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
#define OLED_ADDR     0x3C

#define I2C_SDA       21
#define I2C_SCL       22

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

void setup() {
  Wire.begin(I2C_SDA, I2C_SCL);
  
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    while (1);  // Stop if OLED not found
  }
  
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.display();
  delay(500);
}

void loop() {
  // ====== Show "OLED OK" ======
  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(20, 10);
  display.println("OLED");
  display.setTextSize(1);
  display.setCursor(25, 40);
  display.println("WORKING");
  display.display();
  delay(2000);
  
  // ====== Draw a box ======
  display.clearDisplay();
  display.drawRect(10, 10, 108, 44, SSD1306_WHITE);
  display.display();
  delay(1500);
  
  // ====== Draw a filled box ======
  display.clearDisplay();
  display.fillRect(10, 10, 108, 44, SSD1306_WHITE);
  display.display();
  delay(1500);
  
  // ====== Draw a circle ======
  display.clearDisplay();
  display.drawCircle(64, 32, 25, SSD1306_WHITE);
  display.display();
  delay(1500);
  
  // ====== Draw a filled circle ======
  display.clearDisplay();
  display.fillCircle(64, 32, 20, SSD1306_WHITE);
  display.display();
  delay(1500);
}
