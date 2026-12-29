#include <Arduino.h>

// HC-SR04: VCC -> 5V, GND -> GND, TRIG -> GPIO5.
// ECHO -> 1k -> GPIO6 -> 1k -> 1k -> GND.
// Do not connect ECHO directly to the ESP32.
constexpr uint8_t TRIG_PIN = 5;
constexpr uint8_t ECHO_PIN = 6;
constexpr unsigned long ECHO_TIMEOUT_US = 30000;

void printHelp() {
    Serial.println("BLUSA - HC-SR04 test: TRIG=GPIO5, ECHO=GPIO6 with divider");
    Serial.println("r: take 20 measurements; ?: show instructions");
}

void setup() {
    digitalWrite(TRIG_PIN, LOW);
    pinMode(TRIG_PIN, OUTPUT);
    pinMode(ECHO_PIN, INPUT);
    Serial.begin(115200);
    delay(2000);
    printHelp();
}

void loop() {
    if (!Serial.available()) {
        delay(10);
        return;
    }
    const char command = Serial.read();
    if (command == '?') {
        printHelp();
    } else if (command == 'r' || command == 'R') {
        Serial.println("Start: 20 measurements. Move a flat object in front of the sensor.");
        for (unsigned int sample = 1; sample <= 20; ++sample) {
            digitalWrite(TRIG_PIN, LOW);
            delayMicroseconds(2);
            digitalWrite(TRIG_PIN, HIGH);
            delayMicroseconds(10);
            digitalWrite(TRIG_PIN, LOW);
            const unsigned long duration = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
            Serial.printf("Measurement %u/20: ", sample);
            if (duration == 0) {
                Serial.println("No echo: check the wiring or object out of range.");
            } else {
                const float distanceCm = duration / 58.0f;
                Serial.printf("%.1f cm", distanceCm);
                if (distanceCm < 2.0f || distanceCm > 400.0f) {
                    Serial.print(" (outside the nominal range)");
                }
                Serial.println();
            }
            delay(200);
        }
        Serial.println("End of the test. Send r to repeat.");
    }
}
