// BLUSA - Combined test: PN532 NFC reader + two servos (barriers)
// Board: ESP32-H2 -> "ESP32H2 Dev Module", USB CDC On Boot: Enabled
//
//   PN532 (I2C mode): VCC -> 3V3, GND -> G, SDA -> 12, SCL -> 22
//   Entry servo:      signal -> 10
//   Exit servo:       signal -> 11
//   Servos + -> 5 V (external supply recommended with two servos)
//   Servos - -> supply GND AND board G (common ground)
//
// How it works:
//   - Authorized card   -> the ENTRY barrier opens and closes by itself.
//   - Unauthorized card -> ACCESS DENIED, the barrier does not move.
//   - The EXIT barrier opens with the 's' command (it simulates the exit
//     sensor, which is not connected yet).
//
// Serial Monitor commands (115200, "New Line"):
//   r  register the next card tapped as authorized
//   l  list authorized cards
//   b  clear the authorized list (those in AUTHORIZED[] are kept)
//   e  open the entry barrier manually
//   s  open the exit barrier
//   ?  help
//
// Library: "Adafruit PN532" (with its dependencies).

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>

// UID of a card. It goes first because Arduino IDE declares the
// functions before the rest of the code.
struct Card {
    uint8_t uid[7];
    uint8_t length;
};

// ---------------- Pins ----------------
constexpr int I2C_SDA = 12;
constexpr int I2C_SCL = 22;
constexpr uint8_t SERVO_ENTRY_PIN = 10;
constexpr uint8_t SERVO_EXIT_PIN = 11;

// ---------------- Servos ----------------
constexpr uint32_t SERVO_FREQ_HZ = 50;
constexpr uint8_t SERVO_RES_BITS = 14;
constexpr uint32_t PERIOD_US = 1000000 / SERVO_FREQ_HZ;
constexpr uint32_t PULSE_MIN_US = 500;   // 0 degrees
constexpr uint32_t PULSE_MAX_US = 2400;  // 180 degrees

constexpr int ANGLE_CLOSED = 0;
constexpr int ANGLE_OPEN = 90;
constexpr float SPEED_DEG_PER_MS = 0.09f;      // ~1 s to open 90 degrees
constexpr unsigned long OPEN_TIME_MS = 3000;   // time open before closing

uint32_t angleToDuty(float angle) {
    const float pulse = PULSE_MIN_US + angle * (PULSE_MAX_US - PULSE_MIN_US) / 180.0f;
    return (uint32_t)(pulse * ((1UL << SERVO_RES_BITS) - 1) / PERIOD_US);
}

// Barrier with smooth movement and automatic closing, without blocking the loop.
struct Barrier {
    const char *name;
    uint8_t pin;
    float angle;
    int target;
    unsigned long lastUpdate;
    unsigned long openedAt;
    bool waitingToClose;

    bool begin() {
        if (!ledcAttach(pin, SERVO_FREQ_HZ, SERVO_RES_BITS)) return false;
        angle = ANGLE_CLOSED;
        target = ANGLE_CLOSED;
        ledcWrite(pin, angleToDuty(angle));
        lastUpdate = millis();
        waitingToClose = false;
        return true;
    }

    void open() {
        Serial.printf("  %s barrier: OPENING\n", name);
        target = ANGLE_OPEN;
        openedAt = millis();  // if it was already open, extends the time
        waitingToClose = true;
    }

    void update() {
        const unsigned long now = millis();
        const float maxStep = SPEED_DEG_PER_MS * (now - lastUpdate);
        lastUpdate = now;

        if (waitingToClose && angle >= ANGLE_OPEN && now - openedAt >= OPEN_TIME_MS) {
            Serial.printf("  %s barrier: CLOSING\n", name);
            target = ANGLE_CLOSED;
            waitingToClose = false;
        }

        if (angle == target) return;
        if (fabsf(target - angle) <= maxStep) {
            angle = target;
            if (target == ANGLE_OPEN) {
                Serial.printf("  %s barrier: open\n", name);
                openedAt = now;  // counts the open time from when it reaches the top
            } else {
                Serial.printf("  %s barrier: closed\n", name);
            }
        } else {
            angle += (target > angle) ? maxStep : -maxStep;
        }
        ledcWrite(pin, angleToDuty(angle));
    }
};

Barrier entry{"ENTRY", SERVO_ENTRY_PIN};
Barrier exitBarrier{"EXIT", SERVO_EXIT_PIN};

// ---------------- NFC ----------------
Adafruit_PN532 nfc(-1, -1, &Wire);
bool nfcOk = false;

// Fixed authorized cards. Copy the UIDs from the monitor here so they
// stay authorized after a restart.
const Card AUTHORIZED[] = {
    // {{0xDE, 0xAD, 0xBE, 0xEF}, 4},
};
constexpr size_t AUTHORIZED_COUNT = sizeof(AUTHORIZED) / sizeof(AUTHORIZED[0]);

// Cards registered with the 'r' command (lost on restart).
constexpr size_t MAX_REGISTERED = 10;
Card registered[MAX_REGISTERED];
size_t registeredCount = 0;
bool registerNext = false;

uint8_t lastUid[7];
uint8_t lastUidLength = 0;

bool sameUid(const Card &c, const uint8_t *uid, uint8_t length) {
    return c.length == length && memcmp(c.uid, uid, length) == 0;
}

bool isAuthorized(const uint8_t *uid, uint8_t length) {
    for (size_t i = 0; i < AUTHORIZED_COUNT; i++)
        if (sameUid(AUTHORIZED[i], uid, length)) return true;
    for (size_t i = 0; i < registeredCount; i++)
        if (sameUid(registered[i], uid, length)) return true;
    return false;
}

void printUid(const uint8_t *uid, uint8_t length) {
    Serial.print("Card UID: ");
    for (uint8_t i = 0; i < length; i++) Serial.printf("%02X ", uid[i]);
    Serial.print("  ->  {{");
    for (uint8_t i = 0; i < length; i++)
        Serial.printf("0x%02X%s", uid[i], i < length - 1 ? ", " : "");
    Serial.printf("}, %u},\n", length);
}

void registerCard(const uint8_t *uid, uint8_t length) {
    if (isAuthorized(uid, length)) {
        Serial.println("  This card was already authorized.");
    } else if (registeredCount >= MAX_REGISTERED) {
        Serial.println("  List full. Use 'b' to clear it.");
    } else {
        memcpy(registered[registeredCount].uid, uid, length);
        registered[registeredCount].length = length;
        registeredCount++;
        Serial.println("  Card REGISTERED as authorized.");
    }
}

// Starts the PN532 trying 12/22 first and then the swapped order.
bool startPN532() {
    const int options[2][2] = {{I2C_SDA, I2C_SCL}, {I2C_SCL, I2C_SDA}};
    for (auto &o : options) {
        Wire.end();
        Wire.begin(o[0], o[1]);
        Wire.setClock(100000);
        delay(50);
        nfc.begin();
        const uint32_t version = nfc.getFirmwareVersion();
        if (version) {
            Serial.printf("PN532 found (SDA=%d, SCL=%d), firmware %u.%u\n", o[0], o[1],
                          (version >> 16) & 0xFF, (version >> 8) & 0xFF);
            if (o[0] != I2C_SDA) Serial.println("  Warning: SDA and SCL are swapped.");
            nfc.SAMConfig();
            return true;
        }
    }
    return false;
}

// ---------------- Serial Monitor ----------------
void printHelp() {
    Serial.println("BLUSA - NFC + servos test (ESP32-H2)");
    Serial.println("r: register the next card as authorized");
    Serial.println("l: list authorized cards");
    Serial.println("b: delete the cards registered with 'r'");
    Serial.println("e: open the entry barrier manually");
    Serial.println("s: open the exit barrier");
    Serial.println("?: help");
}

void listCards() {
    Serial.printf("Fixed authorized: %u, registered: %u\n",
                  (unsigned)AUTHORIZED_COUNT, (unsigned)registeredCount);
    for (size_t i = 0; i < AUTHORIZED_COUNT; i++) printUid(AUTHORIZED[i].uid, AUTHORIZED[i].length);
    for (size_t i = 0; i < registeredCount; i++) printUid(registered[i].uid, registered[i].length);
}

void handleSerial() {
    if (!Serial.available()) return;
    const char c = tolower(Serial.read());
    switch (c) {
        case 'r':
            registerNext = true;
            Serial.println("Tap the card you want to authorize...");
            break;
        case 'l': listCards(); break;
        case 'b':
            registeredCount = 0;
            Serial.println("Registered cards deleted.");
            break;
        case 'e': entry.open(); break;
        case 's': exitBarrier.open(); break;
        case '?': printHelp(); break;
        default: break;  // ignores '\n', '\r' and others
    }
}

// ---------------- Program ----------------
void setup() {
    Serial.begin(115200);
    delay(3000);
    printHelp();

    if (!entry.begin() || !exitBarrier.begin()) {
        Serial.println("ERROR: could not configure LEDC for the servos.");
    } else {
        Serial.println("Servos in closed position (0 degrees).");
    }

    nfcOk = startPN532();
    if (!nfcOk) {
        Serial.println("ERROR: PN532 not found. Check VCC 3V3, GND, SDA 12, SCL 22");
        Serial.println("and the switches in I2C mode. The servos still work with 'e' and 's'.");
    } else {
        Serial.println("Tap a card on the reader...");
    }
}

void loop() {
    handleSerial();
    entry.update();
    exitBarrier.update();
    if (!nfcOk) {
        delay(10);
        return;
    }

    uint8_t uid[7] = {0};
    uint8_t uidLength = 0;
    // Short timeout so the barriers keep moving smoothly.
    if (!nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength, 50)) {
        lastUidLength = 0;  // card removed
        return;
    }

    // Acts only once while the card stays on the reader.
    if (uidLength == lastUidLength && memcmp(uid, lastUid, uidLength) == 0) return;
    memcpy(lastUid, uid, uidLength);
    lastUidLength = uidLength;

    printUid(uid, uidLength);
    if (registerNext) {
        registerNext = false;
        registerCard(uid, uidLength);
        return;
    }

    if (isAuthorized(uid, uidLength)) {
        Serial.println("  ACCESS GRANTED");
        entry.open();
    } else {
        Serial.println("  ACCESS DENIED (use 'r' to register it)");
    }
}
