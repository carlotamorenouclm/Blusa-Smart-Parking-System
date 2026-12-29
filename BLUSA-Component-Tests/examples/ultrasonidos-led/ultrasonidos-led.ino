#include <Arduino.h>

namespace {
struct Sensor {
    uint8_t trig;
    uint8_t echo;
};

constexpr Sensor sensors[] = {{5, 6}, {7, 8}, {9, 10}, {11, 12}};
constexpr uint8_t redLed = 15;
constexpr uint8_t greenLed = 16;
constexpr float nearCm = 25.0f;
constexpr unsigned long echoTimeoutUs = 30000;

unsigned long readEcho(const Sensor& sensor) {
    digitalWrite(sensor.trig, HIGH);
    delayMicroseconds(12);
    digitalWrite(sensor.trig, LOW);
    return pulseIn(sensor.echo, HIGH, echoTimeoutUs);
}
}

void setup() {
    Serial.begin(115200);

    for (const auto& sensor : sensors) {
        pinMode(sensor.trig, OUTPUT);
        digitalWrite(sensor.trig, LOW);
        pinMode(sensor.echo, INPUT_PULLDOWN);
    }
    pinMode(redLed, OUTPUT);
    pinMode(greenLed, OUTPUT);
    digitalWrite(greenLed, LOW);
    digitalWrite(redLed, HIGH);
    delay(1000);
    digitalWrite(redLed, LOW);
    digitalWrite(greenLed, HIGH);
    delay(1000);
    digitalWrite(greenLed, LOW);
}

void loop() {
    bool hasReading = false;
    bool objectNear = false;
    unsigned int index = 0;

    for (const auto& sensor : sensors) {
        const unsigned long echoUs = readEcho(sensor);
        Serial.printf("S%u: ", ++index);
        if (echoUs == 0) {
            Serial.print("no echo");
        } else {
            const float cm = echoUs / 58.0f;
            if (cm < 2.0f || cm > 400.0f) {
                Serial.printf("%.1f cm (out of range)", cm);
            } else {
                Serial.printf("%.1f cm", cm);
                hasReading = true;
                objectNear |= cm <= nearCm;
            }
        }
        Serial.print("  ");

        // Wait before firing the next sensor to avoid crossed echoes.
        delay(65);
    }

    digitalWrite(redLed, objectNear ? HIGH : LOW);
    digitalWrite(greenLed, hasReading && !objectNear ? HIGH : LOW);
    Serial.printf("| LED: %s\n", objectNear ? "red" : hasReading ? "green" : "off");
    delay(250);
}
