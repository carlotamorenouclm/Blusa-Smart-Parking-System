// BLUSA - Test: a car approaches and the entry barrier opens
// Board: "ESP32H2 Dev Module", USB CDC On Boot: Enabled. No libraries.
//
//   S1 (arrival): TRIG -> 5          ECHO -> divider -> 0
//   S2 (passage): TRIG -> 24 ("TX")  ECHO -> divider -> 1
//   Entry servo: signal -> 10, + -> external 5 V, - -> common GND
//
// How it works:
//   - S1 detects a car: the barrier opens.
//   - It stays open, with no time limit, until S2 sees the car pass
//     and then stops seeing it (it has fully passed). Then it closes.
//   - If several cars enter in a row, it waits until all have passed.
//   - If a car appears while it is moving down, it goes back up.
//   - If a car reaches S1 and backs away, the barrier stays
//     open: type "c" in the monitor to close it.
//   - S2 alone does not open the barrier if it is closed.
//
// Serial Monitor at 115200.

#include <Arduino.h>

#if !CONFIG_IDF_TARGET_ESP32H2
#error "This test is for the ESP32-H2: select the ESP32H2 Dev Module board"
#endif

// ---------------- Model settings ----------------
constexpr float S1_NEAR_CM = 15.0f;  // car arriving
constexpr float S2_NEAR_CM = 8.0f;   // car under the barrier
constexpr int ANGLE_CLOSED = 0;
constexpr int ANGLE_OPEN = 90;

// ---------------- Sensors ----------------
constexpr unsigned long ECHO_TIMEOUT_US = 8000;    // a little over 1 m
constexpr unsigned long MEASURE_EVERY_MS = 65;     // alternating S1 and S2
constexpr uint8_t CONFIRMATIONS = 2;  // consecutive readings needed to confirm a car
constexpr uint8_t RELEASES = 4;       // consecutive readings without it (~0.5 s) to consider it gone

struct Sensor {
    const char *name;
    uint8_t trig;
    uint8_t echo;
    float nearCm;
    float cm;        // 0 = no echo
    uint8_t hits;
    uint8_t misses;
    bool present;

    void begin() {
        pinMode(trig, OUTPUT);
        digitalWrite(trig, LOW);
        pinMode(echo, INPUT_PULLDOWN);
    }

    void measure() {
        cm = 0;
        if (digitalRead(echo) == LOW) {
            digitalWrite(trig, HIGH);
            delayMicroseconds(12);
            digitalWrite(trig, LOW);
            cm = pulseIn(echo, HIGH, ECHO_TIMEOUT_US) / 58.0f;
        }
        if (cm > 0 && cm <= nearCm) {
            misses = 0;
            if (hits < CONFIRMATIONS) hits++;
            if (hits >= CONFIRMATIONS) present = true;
        } else {
            hits = 0;
            if (misses < RELEASES) misses++;
            if (misses >= RELEASES) present = false;
        }
    }

    void print() const {
        if (cm > 0) Serial.printf("%s: %.1f cm%s   ", name, cm, present ? " [CAR]" : "");
        else Serial.printf("%s: no echo   ", name);
    }
};

Sensor s1{"S1", 5, 0, S1_NEAR_CM, 0, 0, 0, false};
Sensor s2{"S2", 24, 1, S2_NEAR_CM, 0, 0, 0, false};

// ---------------- Barrier ----------------
constexpr uint8_t SERVO_PIN = 10;
constexpr uint32_t SERVO_FREQ_HZ = 50;
constexpr uint8_t SERVO_RES_BITS = 14;
constexpr uint32_t PERIOD_US = 1000000 / SERVO_FREQ_HZ;
constexpr uint32_t PULSE_MIN_US = 500;   // 0 degrees
constexpr uint32_t PULSE_MAX_US = 2400;  // 180 degrees
constexpr float SPEED_DEG_PER_MS = 0.09f;  // ~1 s for 90 degrees

float angle = ANGLE_CLOSED;
int target = ANGLE_CLOSED;
unsigned long lastMove = 0;

void writeAngle() {
    const float pulse = PULSE_MIN_US + angle * (PULSE_MAX_US - PULSE_MIN_US) / 180.0f;
    ledcWrite(SERVO_PIN, (uint32_t)(pulse * ((1UL << SERVO_RES_BITS) - 1) / PERIOD_US));
}

void moveBarrier() {
    const unsigned long now = millis();
    const float step = SPEED_DEG_PER_MS * (now - lastMove);
    lastMove = now;
    if (angle == target) return;
    if (fabsf(target - angle) <= step) {
        angle = target;
        Serial.println(target == ANGLE_OPEN ? ">> Barrier open" : ">> Barrier closed");
    } else {
        angle += target > angle ? step : -step;
    }
    writeAngle();
}

// Cars that have reached S1 and have not finished passing S2 yet.
unsigned int carsInside = 0;
bool s1Before = false;
bool s2Before = false;
bool passing = false;  // S2 is seeing a car crossing the barrier

void openBarrier() {
    if (target == ANGLE_OPEN) return;
    Serial.println(">> OPENING");
    target = ANGLE_OPEN;
}

void decide() {
    const bool closed = target == ANGLE_CLOSED && angle == ANGLE_CLOSED;

    if (s1.present && !s1Before) {
        carsInside++;
        Serial.printf(">> Car at S1 (still to pass: %u)\n", carsInside);
        openBarrier();
    }
    if (s2.present && !s2Before && !closed) {
        passing = true;
        Serial.println(">> Car passing S2");
        openBarrier();  // in case the barrier was moving down
    }
    if (!s2.present && passing) {
        passing = false;
        if (carsInside > 0) carsInside--;
        Serial.printf(">> Car has passed (still to pass: %u)\n", carsInside);
    }
    s1Before = s1.present;
    s2Before = s2.present;

    if (target == ANGLE_OPEN && angle == ANGLE_OPEN && carsInside == 0 && !s1.present && !s2.present) {
        Serial.println(">> Lane clear: CLOSING");
        target = ANGLE_CLOSED;
    }
}

// "c": closes manually, only if no sensor sees a car.
void readCommand() {
    if (!Serial.available() || Serial.read() != 'c') return;
    if (s1.present || s2.present) {
        Serial.println(">> Not closing: there is a car in front of a sensor");
    } else {
        carsInside = 0;
        Serial.println(">> Manual close");
    }
}

void setup() {
    Serial.begin(115200);
    s1.begin();
    s2.begin();
    if (!ledcAttach(SERVO_PIN, SERVO_FREQ_HZ, SERVO_RES_BITS)) {
        while (true) {
            Serial.println("ERROR: could not start the servo");
            delay(1000);
        }
    }
    writeAngle();
    delay(1000);
    lastMove = millis();
    Serial.println("BLUSA - Move a car close to S1 to open the barrier");
}

void loop() {
    static unsigned long lastMeasure = 0;
    static unsigned long lastPrint = 0;
    static bool first = true;
    const unsigned long now = millis();

    if (now - lastMeasure >= MEASURE_EVERY_MS) {
        lastMeasure = now;
        (first ? s1 : s2).measure();
        first = !first;
        decide();
    }
    readCommand();
    moveBarrier();
    if (now - lastPrint >= 500) {
        lastPrint = now;
        s1.print();
        s2.print();
        Serial.println();
    }
    delay(5);
}
