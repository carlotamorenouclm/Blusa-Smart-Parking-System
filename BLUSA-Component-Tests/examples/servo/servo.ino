// BLUSA - Barrier servo test (SG90 / MG90S or similar)
// Supported boards (chosen automatically from the board selected in the IDE):
//
// ESP32-H2 (current board) -> Board "ESP32H2 Dev Module"
//   Servo signal (orange/yellow) -> pin 10
// LOLIN S3 (previous board)
//   Servo signal (orange/yellow) -> GPIO17
//
//   Servo + (red)     -> 5 V from an external supply (see README)
//   Servo - (brown)   -> supply GND AND board GND (common ground)
//   The ESP32's 3.3 V signal is enough for the servo.
//
// Needs no libraries: generates the 50 Hz pulse with the LEDC peripheral
// (core "esp32 by Espressif" 3.x).
//
// Serial Monitor commands (115200, "New Line"):
//   c        close the barrier (0 degrees)
//   a        open the barrier (90 degrees)
//   s        slow sweep 0 -> 180 -> 0
//   0..180   go to that angle (e.g. 45 and Enter)
//   x        stop sending pulses (the servo is released)
//   ?        help

#include <Arduino.h>

#if defined(CONFIG_IDF_TARGET_ESP32H2)
const char *BOARD_NAME = "ESP32-H2";
constexpr uint8_t SERVO_PIN = 10;
#else
const char *BOARD_NAME = "LOLIN S3 (ESP32-S3)";
constexpr uint8_t SERVO_PIN = 17;
#endif

constexpr uint32_t SERVO_FREQ_HZ = 50;   // 20 ms period
constexpr uint8_t SERVO_RES_BITS = 14;   // 0..16383
constexpr uint32_t PERIOD_US = 1000000 / SERVO_FREQ_HZ;

// Pulse width for 0 and 180 degrees. Typical SG90 values.
// If the servo buzzes or hits a stop at either end, bring these values
// closer together (e.g. 600 and 2300).
constexpr uint32_t PULSE_MIN_US = 500;
constexpr uint32_t PULSE_MAX_US = 2400;

constexpr int ANGLE_CLOSED = 0;
constexpr int ANGLE_OPEN = 90;
constexpr int STEP_DELAY_MS = 10;  // smooth movement: lower current peak

bool attached = false;
int currentAngle = -1;  // unknown until the first movement

uint32_t angleToDuty(int angle) {
    const uint32_t pulse = PULSE_MIN_US + (uint32_t)angle * (PULSE_MAX_US - PULSE_MIN_US) / 180;
    return pulse * ((1UL << SERVO_RES_BITS) - 1) / PERIOD_US;
}

bool ensureAttached() {
    if (attached) return true;
    if (!ledcAttach(SERVO_PIN, SERVO_FREQ_HZ, SERVO_RES_BITS)) {
        Serial.println("Error: could not configure LEDC on the servo pin.");
        return false;
    }
    attached = true;
    return true;
}

void writeAngle(int angle) {
    ledcWrite(SERVO_PIN, angleToDuty(angle));
    currentAngle = angle;
}

// Moves the servo degree by degree to the requested angle.
void moveTo(int target) {
    target = constrain(target, 0, 180);
    if (!ensureAttached()) return;

    if (currentAngle < 0) {
        // First command: we do not know where it is, so jump directly.
        writeAngle(target);
        delay(500);
    } else {
        const int step = (target > currentAngle) ? 1 : -1;
        while (currentAngle != target) {
            writeAngle(currentAngle + step);
            delay(STEP_DELAY_MS);
        }
    }
    Serial.printf("Servo at %d degrees (pulse %lu us)\n", target,
                  (unsigned long)(PULSE_MIN_US + (uint32_t)target * (PULSE_MAX_US - PULSE_MIN_US) / 180));
}

void detachServo() {
    if (!attached) return;
    ledcWrite(SERVO_PIN, 0);
    ledcDetach(SERVO_PIN);
    attached = false;
    currentAngle = -1;
    Serial.println("Pulses stopped. The servo is released.");
}

void printHelp() {
    Serial.printf("BLUSA - Servo test on %s, signal pin %u\n", BOARD_NAME, SERVO_PIN);
    Serial.println("c: close the barrier (0 degrees)");
    Serial.println("a: open the barrier (90 degrees)");
    Serial.println("s: slow sweep 0 -> 180 -> 0");
    Serial.println("0..180 + Enter: go to that angle");
    Serial.println("x: stop sending pulses");
    Serial.println("?: show these instructions");
}

void setup() {
    Serial.begin(115200);
    delay(2000);
    printHelp();
    Serial.println("Moving the servo to the closed position...");
    moveTo(ANGLE_CLOSED);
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
    if (isDigit(c)) {
        const int angle = line.toInt();
        if (angle < 0 || angle > 180) {
            Serial.println("Angle out of range (0..180).");
            return;
        }
        moveTo(angle);
    } else if (c == 'c') {
        Serial.println("Closing the barrier...");
        moveTo(ANGLE_CLOSED);
    } else if (c == 'a') {
        Serial.println("Opening the barrier...");
        moveTo(ANGLE_OPEN);
    } else if (c == 's') {
        Serial.println("Sweep 0 -> 180 -> 0...");
        moveTo(0);
        moveTo(180);
        moveTo(0);
    } else if (c == 'x') {
        detachServo();
    } else if (c == '?') {
        printHelp();
    } else {
        Serial.println("Unknown command. Type ? to see the help.");
    }
}
