// BLUSA - Test of the four HC-SR04 sensors (S1..S4) on the ESP32-H2
// Board: "ESP32H2 Dev Module", USB CDC On Boot: Enabled. No libraries.
//
//   S1 (arrival, entry): TRIG -> pin 5          ECHO -> divider -> pin 0
//   S2 (passage, entry): TRIG -> pin 24 ("TX")  ECHO -> divider -> pin 1
//   S3 (arrival, exit):  TRIG -> pin 5          ECHO -> divider -> pin 13
//   S4 (passage, exit):  TRIG -> pin 24 ("TX")  ECHO -> divider -> pin 14
//   S1/S3 and S2/S4 share TRIG: they fire together and one ECHO is read.
//   VCC -> 5 V    GND -> common GND with the board
//   Divider: ECHO --[2.2k]--*--[3.3k]-- GND, and from point * to the pin.
//
// Serial Monitor at 115200.

#include <Arduino.h>

#if !CONFIG_IDF_TARGET_ESP32H2
#error "This test is for the ESP32-H2: select the ESP32H2 Dev Module board"
#endif

struct Sensor {
    const char *name;
    uint8_t trig;
    uint8_t echo;
};

constexpr Sensor SENSORS[] = {
    {"S1", 5, 0}, {"S2", 24, 1}, {"S3", 5, 13}, {"S4", 24, 14}};
constexpr unsigned long ECHO_TIMEOUT_US = 30000;

void measure(const Sensor &s) {
    // When idle, ECHO must be low.
    if (digitalRead(s.echo) == HIGH) {
        Serial.printf("%s: ECHO always high   ", s.name);
        return;
    }
    digitalWrite(s.trig, HIGH);
    delayMicroseconds(12);
    digitalWrite(s.trig, LOW);
    const unsigned long us = pulseIn(s.echo, HIGH, ECHO_TIMEOUT_US);
    const float cm = us / 58.0f;
    if (us == 0) {
        Serial.printf("%s: no echo   ", s.name);
    } else if (cm < 2.0f || cm > 400.0f) {
        Serial.printf("%s: %.1f cm (out of range)   ", s.name, cm);
    } else {
        Serial.printf("%s: %.1f cm   ", s.name, cm);
    }
}

void setup() {
    Serial.begin(115200);
    for (const Sensor &s : SENSORS) {
        pinMode(s.trig, OUTPUT);
        digitalWrite(s.trig, LOW);
        pinMode(s.echo, INPUT_PULLDOWN);
    }
    delay(1000);
    Serial.println("BLUSA - Test of the four ultrasonic sensors on ESP32-H2");
}

void loop() {
    for (const Sensor &s : SENSORS) {
        measure(s);
        delay(65);  // prevents one sensor from hearing another one's echo
    }
    Serial.println();
    delay(250);
}
