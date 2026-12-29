// BLUSA - I2C bus scanner (ESP32-H2)
// Looks for devices on SDA = 12, SCL = 22 and repeats the scan every 3 s.
//   0x24 -> PN532 (NFC)
//   0x3C / 0x3D -> SSD1306 / SH1106 OLED display
// No libraries. Board "ESP32H2 Dev Module", USB CDC On Boot: Enabled.

#include <Arduino.h>
#include <Wire.h>

constexpr int I2C_SDA = 12;
constexpr int I2C_SCL = 22;

const char *deviceName(uint8_t addr) {
    switch (addr) {
        case 0x24: return "PN532 (NFC)";
        case 0x3C:
        case 0x3D: return "OLED display";
        case 0x27:
        case 0x3F: return "LCD with I2C backpack";
        case 0x20: return "PCF8574 expander";
        default: return "unknown";
    }
}

void setup() {
    Serial.begin(115200);
    delay(2000);
    Serial.printf("BLUSA - I2C scanner (SDA=%d, SCL=%d, and also swapped)\n", I2C_SDA, I2C_SCL);
}

// Scans the bus with one pin order. Returns how many devices there are.
uint8_t scan(int sda, int scl, bool &pn532, bool &oled) {
    Wire.end();
    Wire.begin(sda, scl);
    Wire.setClock(100000);
    delay(20);
    uint8_t found = 0;
    Serial.printf("\nScanning with SDA=%d, SCL=%d...\n", sda, scl);
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("  0x%02X  %s\n", addr, deviceName(addr));
            found++;
            if (addr == 0x24) pn532 = true;
            if (addr == 0x3C || addr == 0x3D) oled = true;
        }
    }
    Serial.printf("  Found: %u\n", found);
    return found;
}

void loop() {
    bool pn532 = false, oled = false;
    const uint8_t normal = scan(I2C_SDA, I2C_SCL, pn532, oled);
    bool pn532x = false, oledx = false;
    const uint8_t crossed = scan(I2C_SCL, I2C_SDA, pn532x, oledx);

    Serial.println("Summary:");
    Serial.printf("  PN532: %s\n", pn532 ? "OK" : pn532x ? "OK but SDA/SCL SWAPPED" : "NOT FOUND");
    Serial.printf("  OLED : %s\n", oled ? "OK" : oledx ? "OK but SDA/SCL SWAPPED" : "NOT FOUND");
    if (normal == 0 && crossed == 0) {
        Serial.println("  No devices: check common GND, 3V3, PN532 switches in I2C mode.");
    }
    delay(3000);
}
