// BLUSA - Wiring test of the TWO servos (only servos connected)
// Board: "ESP32H2 Dev Module", USB CDC On Boot: Enabled. No libraries.
//
//   Entry servo signal -> pin 10
//   Exit servo signal  -> pin 11
//   Servos + (red)     -> 5 V from the external supply
//   Servos - (brown)   -> supply GND AND board pin G (common ground)
//
// On startup it runs an automatic test:
//   1) moves only the ENTRY   (0 -> 90 -> 0)
//   2) moves only the EXIT    (0 -> 90 -> 0)
//   3) moves BOTH at once (power supply test)
//
// Serial Monitor commands (115200, "New Line"):
//   e / s    open and close only the entry / only the exit
//   d        open and close both at once
//   t        repeat the automatic test
//   e45      move the entry to 45 degrees (any 0..180 works)
//   s120     move the exit to 120 degrees
//   x        release both servos (stop sending pulses)
//   ?        help

#include <Arduino.h>
#include <esp_system.h>

constexpr uint8_t PIN_ENTRY = 10;
constexpr uint8_t PIN_EXIT = 11;

constexpr uint32_t SERVO_FREQ_HZ = 50;
constexpr uint8_t SERVO_RES_BITS = 14;
constexpr uint32_t PERIOD_US = 1000000 / SERVO_FREQ_HZ;
constexpr uint32_t PULSE_MIN_US = 500;   // 0 degrees
constexpr uint32_t PULSE_MAX_US = 2400;  // 180 degrees
constexpr int ANGLE_CLOSED = 0;
constexpr int ANGLE_OPEN = 90;
constexpr int STEP_DELAY_MS = 10;

struct Servo {
    const char *name;
    uint8_t pin;
    int angle = -1;
    bool attached = false;
};

Servo entry{"ENTRY", PIN_ENTRY};
Servo exitServo{"EXIT", PIN_EXIT};

uint32_t angleToDuty(int angle) {
    const uint32_t pulse = PULSE_MIN_US + (uint32_t)angle * (PULSE_MAX_US - PULSE_MIN_US) / 180;
    return pulse * ((1UL << SERVO_RES_BITS) - 1) / PERIOD_US;
}

bool attach(Servo &s) {
    if (s.attached) return true;
    if (!ledcAttach(s.pin, SERVO_FREQ_HZ, SERVO_RES_BITS)) {
        Serial.printf("ERROR: could not configure pin %u (%s).\n", s.pin, s.name);
        return false;
    }
    s.attached = true;
    return true;
}

void writeAngle(Servo &s, int angle) {
    ledcWrite(s.pin, angleToDuty(angle));
    s.angle = angle;
}

// Moves one or two servos degree by degree (together if both are given).
void moveTogether(Servo *a, int targetA, Servo *b, int targetB) {
    Servo *list[2] = {a, b};
    int target[2] = {targetA, targetB};
    for (int i = 0; i < 2; i++) {
        if (!list[i]) continue;
        target[i] = constrain(target[i], 0, 180);
        if (!attach(*list[i])) return;
        if (list[i]->angle < 0) writeAngle(*list[i], target[i]);  // unknown position: jump
    }
    bool moving = true;
    while (moving) {
        moving = false;
        for (int i = 0; i < 2; i++) {
            if (!list[i] || list[i]->angle == target[i]) continue;
            writeAngle(*list[i], list[i]->angle + (target[i] > list[i]->angle ? 1 : -1));
            moving = true;
        }
        delay(STEP_DELAY_MS);
    }
    delay(300);
    for (int i = 0; i < 2; i++) {
        if (list[i]) Serial.printf("  %s (pin %u) at %d degrees\n", list[i]->name, list[i]->pin, list[i]->angle);
    }
}

void cycle(Servo &s) {
    Serial.printf("Moving only %s (pin %u). The other barrier must NOT move.\n", s.name, s.pin);
    moveTogether(&s, ANGLE_OPEN, nullptr, 0);
    delay(700);
    moveTogether(&s, ANGLE_CLOSED, nullptr, 0);
}

void cycleBoth() {
    Serial.println("Moving BOTH at once. If the board restarts, the power supply is too weak.");
    moveTogether(&entry, ANGLE_OPEN, &exitServo, ANGLE_OPEN);
    delay(700);
    moveTogether(&entry, ANGLE_CLOSED, &exitServo, ANGLE_CLOSED);
}

void selfTest() {
    Serial.println("\n=== Automatic test ===");
    cycle(entry);
    delay(1000);
    cycle(exitServo);
    delay(1000);
    cycleBoth();
    Serial.println("=== Done. If everything moved as described, the wiring is correct. ===\n");
}

void release() {
    for (Servo *s : {&entry, &exitServo}) {
        if (!s->attached) continue;
        ledcWrite(s->pin, 0);
        ledcDetach(s->pin);
        s->attached = false;
        s->angle = -1;
    }
    Serial.println("Pulses stopped: both servos are released.");
}

void printHelp() {
    Serial.println("BLUSA - Test of the two servos (ESP32-H2)");
    Serial.println("  e / s : open and close only entry / only exit");
    Serial.println("  d     : both at once");
    Serial.println("  t     : repeat the automatic test");
    Serial.println("  e45 / s120 : move entry / exit to that angle");
    Serial.println("  x     : release the servos");
    Serial.println("  ?     : help");
}

void setup() {
    Serial.begin(115200);
    delay(3000);
    Serial.printf("Reason for the last reset: %d (1 = power-on; another value after a\n"
                  "movement usually means a voltage drop)\n", (int)esp_reset_reason());
    printHelp();
    Serial.println("Moving both barriers to closed...");
    moveTogether(&entry, ANGLE_CLOSED, &exitServo, ANGLE_CLOSED);
    selfTest();
}

void loop() {
    if (!Serial.available()) {
        delay(10);
        return;
    }
    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) return;

    const char c = tolower(line[0]);
    const bool hasAngle = line.length() > 1 && isDigit(line[1]);
    const int angle = hasAngle ? line.substring(1).toInt() : 0;

    if ((c == 'e' || c == 's') && hasAngle) {
        if (angle < 0 || angle > 180) {
            Serial.println("Angle out of range (0..180).");
            return;
        }
        Servo &s = (c == 'e') ? entry : exitServo;
        moveTogether(&s, angle, nullptr, 0);
    } else if (c == 'e') {
        cycle(entry);
    } else if (c == 's') {
        cycle(exitServo);
    } else if (c == 'd') {
        cycleBoth();
    } else if (c == 't') {
        selfTest();
    } else if (c == 'x') {
        release();
    } else if (c == '?') {
        printHelp();
    } else {
        Serial.println("Unknown command. Type ? to see the help.");
    }
}
