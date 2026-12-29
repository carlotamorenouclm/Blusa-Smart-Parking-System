// BLUSA - SH1106 128x64 OLED display test (I2C, address 0x3C)
// Board "ESP32H2 Dev Module", USB CDC On Boot: Enabled.
// Libraries: Adafruit SH110X and Adafruit GFX.
//
//   OLED VCC -> 3V3     OLED GND -> G
//   OLED SDA -> 12      OLED SCK (SCL) -> 22   (same bus as the PN532)
//
// Shows the project name, a test frame and a sample parking
// screen with a counter that changes every second.
// This display is an SH1106: with the SSD1306 library it fills with dots.
// If you ever use an SSD1306, go back to Adafruit_SSD1306.

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

constexpr int I2C_SDA = 12;
constexpr int I2C_SCL = 22;
constexpr uint8_t OLED_ADDR = 0x3C;
constexpr int WIDTH = 128;
constexpr int HEIGHT = 64;
constexpr int CAPACITY = 10;

Adafruit_SH1106G display(WIDTH, HEIGHT, &Wire, -1);

void splash() {
    display.clearDisplay();
    display.drawRect(0, 0, WIDTH, HEIGHT, SH110X_WHITE);
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(3);
    display.setCursor(19, 12);
    display.print("BLUSA");
    display.setTextSize(1);
    display.setCursor(16, 46);
    display.print("Smart Parking");
    display.display();
}

void showParking(int occupied) {
    const int freeSpots = CAPACITY - occupied;
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);

    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("BLUSA Parking");
    display.drawLine(0, 10, WIDTH - 1, 10, SH110X_WHITE);

    display.setCursor(0, 16);
    display.print("Free spaces:");
    display.setTextSize(3);
    display.setCursor(0, 28);
    display.printf("%d/%d", freeSpots, CAPACITY);

    // Occupancy bar
    display.drawRect(0, 56, WIDTH, 8, SH110X_WHITE);
    display.fillRect(2, 58, (WIDTH - 4) * occupied / CAPACITY, 4, SH110X_WHITE);

    display.setTextSize(1);
    display.setCursor(86, 16);
    display.print(freeSpots == 0 ? "FULL" : "OPEN");
    display.display();
}

void setup() {
    Serial.begin(115200);
    delay(2000);
    Wire.begin(I2C_SDA, I2C_SCL);
    Wire.setClock(100000);

    if (!display.begin(OLED_ADDR, true)) {
        Serial.println("ERROR: could not start the display at 0x3C.");
        return;
    }
    Serial.println("Display started at 0x3C. Showing BLUSA...");
    splash();
    delay(3000);
    Serial.println("Showing the sample space counter.");
}

void loop() {
    static int occupied = 0;
    static int step = 1;
    showParking(occupied);
    Serial.printf("Occupied: %d, free: %d\n", occupied, CAPACITY - occupied);
    occupied += step;
    if (occupied == CAPACITY || occupied == 0) step = -step;
    delay(1000);
}
