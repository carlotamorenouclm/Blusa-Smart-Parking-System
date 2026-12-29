// BLUSA - Test: distances of the exit sensors (S3 and S4)
// Board: "ESP32H2 Dev Module", USB CDC On Boot: Enabled. No libraries.
//
//   S3 (arrival): TRIG -> 5     ECHO -> divider -> 13
//   S4 (passage): TRIG -> 24    ECHO -> divider -> 14
//
// Does not move the barriers. Use it to see at what distance the cables
// show up and to choose EXIT_ARRIVAL_CM and PASSAGE_CM in sistema-completo.
// Serial Monitor at 115200.

#include <Arduino.h>

#if !CONFIG_IDF_TARGET_ESP32H2
#error "Select the ESP32H2 Dev Module board"
#endif

constexpr unsigned long ECHO_TIMEOUT_US = 30000;

void measure(const char *name, uint8_t trig, uint8_t echo) {
    if (digitalRead(echo) == HIGH) {
        Serial.printf("%s: ECHO always high   ", name);
        return;
    }
    digitalWrite(trig, HIGH);
    delayMicroseconds(12);
    digitalWrite(trig, LOW);
    const unsigned long us = pulseIn(echo, HIGH, ECHO_TIMEOUT_US);
    if (us == 0) Serial.printf("%s: no echo   ", name);
    else Serial.printf("%s: %.1f cm   ", name, us / 58.0f);
}

void setup() {
    Serial.begin(115200);
    for (uint8_t trig : {5, 24}) {
        pinMode(trig, OUTPUT);
        digitalWrite(trig, LOW);
    }
    for (uint8_t echo : {13, 14}) pinMode(echo, INPUT_PULLDOWN);
}

void loop() {
    measure("S3", 5, 13);
    delay(100);
    measure("S4", 24, 14);
    Serial.println();
    delay(100);
}
