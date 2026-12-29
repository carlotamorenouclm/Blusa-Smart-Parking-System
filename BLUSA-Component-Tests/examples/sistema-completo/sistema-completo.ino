// BLUSA - Complete system: entry with NFC card and automatic exit
// Board: "ESP32H2 Dev Module", USB CDC On Boot: Enabled
// Libraries: Adafruit PN532, Adafruit SH110X and Adafruit GFX.
//
//   PN532 and OLED SH1106 (I2C): SDA -> 12, SCL -> 22, VCC -> 3V3
//   S1 entry arrival:  TRIG -> 5    ECHO -> divider -> 0
//   S2 entry passage:  TRIG -> 24   ECHO -> divider -> 1
//   S3 exit arrival:   TRIG -> 5    ECHO -> divider -> 13
//   S4 exit passage:   TRIG -> 24   ECHO -> divider -> 14
//   Entry servo -> 10    Exit servo -> 11    (+ to external 5 V)
//   All GND connected together.
//
// ENTRY: S1 sees a car -> the display asks for the card.
//   Valid:     "ACCESS GRANTED", opens, and closes once S2 has seen it pass.
//   Not valid: "ACCESS DENIED", stays closed and asks for the card again.
// EXIT: S3 sees a car -> opens by itself, and closes once S4 has seen it pass.
//
// The barriers do not close on a timer. If a car opens one and then backs
// away, type "c" in the Serial Monitor (115200) to close it.

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#if !CONFIG_IDF_TARGET_ESP32H2
#error "Select the ESP32H2 Dev Module board"
#endif

// ---------------- Model settings ----------------
constexpr float ENTRY_ARRIVAL_CM = 15.0f;  // S1: car arriving at the entry
constexpr float EXIT_ARRIVAL_CM = 7.0f;    // S3: car arriving at the exit (there is a fixed cable at 9 cm)
constexpr float PASSAGE_CM = 8.0f;   // S2 and S4: car under the barrier
constexpr int ENTRY_ANGLE_CLOSED = 0;
constexpr int EXIT_ANGLE_CLOSED = 0;
constexpr int ANGLE_OPEN = 90;
constexpr unsigned long DENIED_TIME_MS = 2500;  // how long "DENIED" is shown

// ---------------- Authorized cards ----------------
struct Card {
    uint8_t uid[7];
    uint8_t length;
};

// To add another one, tap it: the Serial Monitor prints the line to copy.
const Card AUTHORIZED[] = {
    {{0xA9, 0x7A, 0x3C, 0xE6}, 4},
};

// ---------------- Pins ----------------
constexpr uint8_t I2C_SDA = 12;
constexpr uint8_t I2C_SCL = 22;
constexpr uint8_t TRIG_ARRIVAL = 5;   // S1 and S3
constexpr uint8_t TRIG_PASSAGE = 24;  // S2 and S4

// ---------------- Sensors ----------------
constexpr unsigned long ECHO_TIMEOUT_US = 8000;  // a little over 1 m
constexpr unsigned long MEASURE_EVERY_MS = 65;   // alternating arrival and passage
constexpr uint8_t CONFIRMATIONS = 2;  // consecutive readings needed to confirm a car
constexpr uint8_t RELEASES = 4;       // consecutive readings without it to consider it gone

struct Sensor {
    const char *name;
    uint8_t echo;
    float nearCm;
    uint8_t hits = 0;
    uint8_t misses = 0;
    bool present = false;

    void update(unsigned long echoUs) {
        const float cm = echoUs / 58.0f;  // 0 = no echo
        const bool before = present;
        if (cm > 0 && cm <= nearCm) {
            misses = 0;
            if (hits < CONFIRMATIONS) hits++;
            if (hits >= CONFIRMATIONS) present = true;
        } else {
            hits = 0;
            if (misses < RELEASES) misses++;
            if (misses >= RELEASES) present = false;
        }
        if (present != before) {
            if (present) Serial.printf("%s: car at %.1f cm\n", name, cm);
            else Serial.printf("%s: clear\n", name);
        }
    }
};

// ---------------- Barriers ----------------
constexpr uint32_t SERVO_FREQ_HZ = 50;
constexpr uint8_t SERVO_RES_BITS = 14;
constexpr uint32_t PERIOD_US = 1000000 / SERVO_FREQ_HZ;
constexpr uint32_t PULSE_MIN_US = 500;     // 0 degrees
constexpr uint32_t PULSE_MAX_US = 2400;    // 180 degrees
constexpr float SPEED_DEG_PER_MS = 0.09f;  // ~1 s for 90 degrees
constexpr float MAX_STEP_DEG = 6.0f;       // no jumps if the loop is delayed

struct Barrier {
    uint8_t pin;
    int closedAngle;
    float angle = closedAngle;
    int target = closedAngle;
    unsigned long lastMove = 0;

    void write() {
        const float pulse = PULSE_MIN_US + angle * (PULSE_MAX_US - PULSE_MIN_US) / 180.0f;
        ledcWrite(pin, (uint32_t)(pulse * ((1UL << SERVO_RES_BITS) - 1) / PERIOD_US));
    }

    bool begin() {
        if (!ledcAttach(pin, SERVO_FREQ_HZ, SERVO_RES_BITS)) return false;
        write();
        lastMove = millis();
        return true;
    }

    void move() {
        const unsigned long now = millis();
        const float step = min(SPEED_DEG_PER_MS * (now - lastMove), MAX_STEP_DEG);
        lastMove = now;
        if (angle == target) return;
        if (fabsf(target - angle) <= step) angle = target;
        else angle += target > angle ? step : -step;
        write();
    }

    bool isOpen() const { return target == ANGLE_OPEN && angle == ANGLE_OPEN; }
    bool isClosed() const { return target == closedAngle && angle == closedAngle; }
};

// ---------------- Lanes ----------------
enum class LaneState {
    Free,         // closed, no car
    WaitingCard,  // closed, car waiting to tap the card (entry only)
    Open,         // open, the car has not reached the barrier yet
    Passing,      // open, car under the barrier
    Closing       // moving down
};

struct Lane {
    const char *name;
    bool needsCard;
    Sensor arrival;
    Sensor passage;
    Barrier barrier;
    LaneState state = LaneState::Free;

    void open() {
        Serial.printf("%s: OPENING\n", name);
        barrier.target = ANGLE_OPEN;
        state = LaneState::Open;
    }

    void close() {
        Serial.printf("%s: CLOSING\n", name);
        barrier.target = barrier.closedAngle;
        state = LaneState::Closing;
    }

    void update() {
        switch (state) {
            case LaneState::Free:
                if (!arrival.present) break;
                if (needsCard) {
                    Serial.printf("%s: tap your card\n", name);
                    state = LaneState::WaitingCard;
                } else {
                    open();
                }
                break;
            case LaneState::WaitingCard:  // the card is checked in checkCard()
                if (!arrival.present) state = LaneState::Free;
                break;
            case LaneState::Open:
                if (passage.present) state = LaneState::Passing;
                break;
            case LaneState::Passing:
                if (passage.present || !barrier.isOpen()) break;
                Serial.printf("%s: car has passed\n", name);
                // At the exit, if another car is already waiting, stay open. At the
                // entry, close: the next car needs its own card.
                if (!needsCard && arrival.present) state = LaneState::Open;
                else close();
                break;
            case LaneState::Closing:
                // Never comes down on a car.
                if (passage.present || (!needsCard && arrival.present)) open();
                else if (barrier.isClosed()) state = LaneState::Free;
                break;
        }
    }
};

Lane entryLane{"ENTRY", true, {"S1", 0, ENTRY_ARRIVAL_CM}, {"S2", 1, PASSAGE_CM}, {10, ENTRY_ANGLE_CLOSED}};
Lane exitLane{"EXIT", false, {"S3", 13, EXIT_ARRIVAL_CM}, {"S4", 14, PASSAGE_CM}, {11, EXIT_ANGLE_CLOSED}};

// Fires a shared TRIG and measures the echo of both sensors at once.
void measurePair(uint8_t trig, Sensor &a, Sensor &b) {
    Sensor *sensors[2] = {&a, &b};
    unsigned long rise[2] = {0, 0};
    unsigned long width[2] = {0, 0};
    bool started[2] = {false, false};
    bool done[2];
    // If ECHO is already high (previous echo not finished), skip this reading.
    for (int i = 0; i < 2; i++) done[i] = digitalRead(sensors[i]->echo) == HIGH;

    digitalWrite(trig, HIGH);
    delayMicroseconds(12);
    digitalWrite(trig, LOW);

    const unsigned long start = micros();
    while (!(done[0] && done[1]) && micros() - start < ECHO_TIMEOUT_US) {
        for (int i = 0; i < 2; i++) {
            if (done[i]) continue;
            const bool high = digitalRead(sensors[i]->echo) == HIGH;
            if (high && !started[i]) {
                started[i] = true;
                rise[i] = micros();
            } else if (!high && started[i]) {
                width[i] = micros() - rise[i];
                done[i] = true;
            }
        }
    }
    a.update(width[0]);
    b.update(width[1]);
}

void readSensors() {
    static unsigned long lastMeasure = 0;
    static bool arrivalTurn = true;
    if (millis() - lastMeasure < MEASURE_EVERY_MS) return;
    lastMeasure = millis();
    if (arrivalTurn) measurePair(TRIG_ARRIVAL, entryLane.arrival, exitLane.arrival);
    else measurePair(TRIG_PASSAGE, entryLane.passage, exitLane.passage);
    arrivalTurn = !arrivalTurn;
}

// ---------------- NFC ----------------
Adafruit_PN532 nfc(-1, -1, &Wire);
bool nfcOk = false;
bool denied = false;  // showing "ACCESS DENIED"
unsigned long deniedAt = 0;

bool startNfc() {
    nfc.begin();
    if (!nfc.getFirmwareVersion()) return false;
    return nfc.SAMConfig();
}

bool isAuthorized(const uint8_t *uid, uint8_t length) {
    for (const Card &card : AUTHORIZED)
        if (card.length == length && memcmp(card.uid, uid, length) == 0) return true;
    return false;
}

void printCard(const uint8_t *uid, uint8_t length) {
    Serial.print("Card: {{");
    for (uint8_t i = 0; i < length; i++)
        Serial.printf("0x%02X%s", uid[i], i < length - 1 ? ", " : "");
    Serial.printf("}, %u},\n", length);
}

// Reads the card only while a car is waiting at the entry.
void checkCard() {
    static uint8_t lastUid[7];
    static uint8_t lastLength = 0;

    if (entryLane.state != LaneState::WaitingCard) {
        lastLength = 0;
        denied = false;
        return;
    }
    if (denied && millis() - deniedAt >= DENIED_TIME_MS) denied = false;
    if (!nfcOk) return;

    uint8_t uid[7] = {0};
    uint8_t length = 0;
    // Short wait so the exit barrier does not stall.
    if (!nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &length, 50)) {
        lastLength = 0;  // card removed
        // Check that the reader is still alive (with the exit idle, because
        // it takes up to 1 s if it does not answer). retryNfc() recovers it.
        static unsigned long lastCheck = 0;
        if (millis() - lastCheck >= 2000 && exitLane.state == LaneState::Free) {
            nfcOk = nfc.getFirmwareVersion() != 0;
            lastCheck = millis();
            if (!nfcOk) Serial.println("ERROR: the PN532 has stopped responding");
        }
        return;
    }
    // A card left on the reader is checked only once.
    if (length == lastLength && memcmp(uid, lastUid, length) == 0) return;
    memcpy(lastUid, uid, length);
    lastLength = length;

    printCard(uid, length);
    if (isAuthorized(uid, length)) {
        Serial.println("ENTRY: ACCESS GRANTED");
        denied = false;
        entryLane.open();
    } else {
        Serial.println("ENTRY: ACCESS DENIED");
        denied = true;
        deniedAt = millis();
    }
}

// If the reader does not respond, retry while the barriers are still.
void retryNfc() {
    static unsigned long lastTry = 0;
    if (nfcOk || millis() - lastTry < 3000) return;
    if (exitLane.state != LaneState::Free || !entryLane.barrier.isClosed()) return;
    nfcOk = startNfc();
    lastTry = millis();
    Serial.println(nfcOk ? "PN532 OK" : "ERROR: the PN532 does not respond (SDA 12, SCL 22, I2C mode)");
}

// ---------------- Display ----------------
Adafruit_SH1106G display(128, 64, &Wire, -1);
bool displayOk = false;

void updateScreen() {
    static const char *shown[3] = {nullptr, nullptr, nullptr};
    const char *line1 = "BLUSA";
    const char *line2 = "Welcome";
    switch (entryLane.state) {
        case LaneState::Free:
            break;
        case LaneState::WaitingCard:
            if (!nfcOk) { line1 = "ERROR"; line2 = "NFC READER"; }
            else if (denied) { line1 = "ACCESS"; line2 = "DENIED"; }
            else { line1 = "TAP YOUR"; line2 = "CARD"; }
            break;
        case LaneState::Open:
        case LaneState::Passing:
            line1 = "ACCESS"; line2 = "GRANTED";
            break;
        case LaneState::Closing:
            line1 = "CLOSING"; line2 = "BARRIER";
            break;
    }
    const char *exitText = "Exit: closed";
    if (exitLane.state == LaneState::Closing) exitText = "Exit: closing";
    else if (exitLane.state != LaneState::Free) exitText = "Exit: open";

    // Redraw only when something changes (the texts are constants).
    if (!displayOk || (line1 == shown[0] && line2 == shown[1] && exitText == shown[2])) return;
    shown[0] = line1;
    shown[1] = line2;
    shown[2] = exitText;

    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(2);
    display.setCursor(0, 6);
    display.print(line1);
    display.setCursor(0, 28);
    display.print(line2);
    display.drawLine(0, 50, 127, 50, SH110X_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 55);
    display.print(exitText);
    display.display();
}

// ---------------- Serial Monitor ----------------
// "c": closes the open barriers that have no car in front of them.
void readCommand() {
    if (!Serial.available() || tolower(Serial.read()) != 'c') return;
    for (Lane *lane : {&entryLane, &exitLane}) {
        if (lane->state != LaneState::Open && lane->state != LaneState::Passing) continue;
        if (lane->arrival.present || lane->passage.present)
            Serial.printf("%s: not closing, there is a car\n", lane->name);
        else
            lane->close();
    }
}

// ---------------- Program ----------------
void setup() {
    Serial.begin(115200);
    for (uint8_t trig : {TRIG_ARRIVAL, TRIG_PASSAGE}) {
        pinMode(trig, OUTPUT);
        digitalWrite(trig, LOW);
    }
    for (Lane *lane : {&entryLane, &exitLane}) {
        pinMode(lane->arrival.echo, INPUT_PULLDOWN);
        pinMode(lane->passage.echo, INPUT_PULLDOWN);
        if (!lane->barrier.begin()) Serial.printf("ERROR: %s servo\n", lane->name);
    }
    delay(2000);
    Serial.println("BLUSA - Complete system");

    Wire.begin(I2C_SDA, I2C_SCL);
    displayOk = display.begin(0x3C, true);
    Serial.println(displayOk ? "Display OK" : "ERROR: the display does not respond (0x3C)");
    nfcOk = startNfc();
    Serial.println(nfcOk ? "PN532 OK" : "ERROR: the PN532 does not respond (SDA 12, SCL 22, I2C mode)");
}

void loop() {
    readSensors();
    entryLane.update();
    exitLane.update();
    checkCard();
    retryNfc();
    readCommand();
    entryLane.barrier.move();
    exitLane.barrier.move();
    updateScreen();
    delay(2);
}
