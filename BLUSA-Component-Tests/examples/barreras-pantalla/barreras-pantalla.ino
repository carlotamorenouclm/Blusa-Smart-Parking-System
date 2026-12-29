// BLUSA - NFC + two barriers + OLED display with the state of each barrier
// Board: ESP32-H2 -> "ESP32H2 Dev Module", USB CDC On Boot: Enabled
//
//   PN532 (I2C mode):   VCC -> 3V3, GND -> G, SDA -> 12, SCL -> 22
//   OLED SH1106 (I2C):  VCC -> 3V3, GND -> G, SDA -> 12, SCK -> 22  (0x3C)
//   Entry servo:        signal -> 10
//   Exit servo:         signal -> 11
//   Servos + -> 5 V from the external supply; servos - -> supply GND AND board G
//
// How it works:
//   - Authorized card     -> "ACCESS GRANTED" and the ENTRY opens.
//   - Unauthorized card   -> "ACCESS DENIED", the barrier does not move.
//   - The EXIT opens with the 's' command (it acts as the exit sensor
//     while the HC-SR04 sensors are not connected).
//   - The display always shows what each barrier is doing:
//     CLOSED, OPENING, OPEN (with the countdown) or CLOSING.
//
// Serial Monitor commands (115200, "New Line"):
//   r  register the next card            l  list authorized cards
//   b  delete the registered cards       e  open the entry manually
//   s  open the exit                     ?  help
//
// Libraries: Adafruit PN532, Adafruit SH110X and Adafruit GFX.

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PN532.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// Types go first: Arduino IDE declares the functions before the rest.
struct Card {
    uint8_t uid[7];
    uint8_t length;
};
enum class BarrierState { Closed, Opening, Open, Closing };
struct Barrier;

// ---------------- Pins ----------------
constexpr int I2C_SDA = 12;
constexpr int I2C_SCL = 22;
constexpr uint8_t SERVO_ENTRY_PIN = 10;
constexpr uint8_t SERVO_EXIT_PIN = 11;

// ---------------- Servos ----------------
constexpr uint32_t SERVO_FREQ_HZ = 50;
constexpr uint8_t SERVO_RES_BITS = 14;
constexpr uint32_t PERIOD_US = 1000000 / SERVO_FREQ_HZ;
constexpr uint32_t PULSE_MIN_US = 500;
constexpr uint32_t PULSE_MAX_US = 2400;

constexpr int ANGLE_CLOSED = 0;
constexpr int ANGLE_OPEN = 90;
constexpr float SPEED_DEG_PER_MS = 0.09f;      // ~1 s to open 90 degrees
constexpr unsigned long OPEN_TIME_MS = 3000;   // time open before closing

uint32_t angleToDuty(float angle) {
    const float pulse = PULSE_MIN_US + angle * (PULSE_MAX_US - PULSE_MIN_US) / 180.0f;
    return (uint32_t)(pulse * ((1UL << SERVO_RES_BITS) - 1) / PERIOD_US);
}

const char *stateText(BarrierState s) {
    switch (s) {
        case BarrierState::Closed: return "CLOSED";
        case BarrierState::Opening: return "OPENING";
        case BarrierState::Open: return "OPEN";
        case BarrierState::Closing: return "CLOSING";
    }
    return "?";
}

// Barrier with smooth movement and automatic closing, without blocking the loop.
struct Barrier {
    const char *name;
    uint8_t pin;
    float angle = ANGLE_CLOSED;
    int target = ANGLE_CLOSED;
    unsigned long lastUpdate = 0;
    unsigned long openedAt = 0;
    BarrierState state = BarrierState::Closed;

    bool begin() {
        if (!ledcAttach(pin, SERVO_FREQ_HZ, SERVO_RES_BITS)) return false;
        ledcWrite(pin, angleToDuty(angle));
        lastUpdate = millis();
        return true;
    }

    void setState(BarrierState s) {
        if (state == s) return;
        state = s;
        Serial.printf("  %s barrier: %s\n", name, stateText(s));
    }

    void open() {
        target = ANGLE_OPEN;
        openedAt = millis();  // if it was already open, extends the time
        if (state != BarrierState::Open) setState(BarrierState::Opening);
    }

    // Seconds left before it starts to close (only while OPEN).
    int secondsLeft() const {
        const unsigned long elapsed = millis() - openedAt;
        if (elapsed >= OPEN_TIME_MS) return 0;
        return (OPEN_TIME_MS - elapsed + 999) / 1000;
    }

    void update() {
        const unsigned long now = millis();
        const float maxStep = SPEED_DEG_PER_MS * (now - lastUpdate);
        lastUpdate = now;

        if (state == BarrierState::Open && now - openedAt >= OPEN_TIME_MS) {
            target = ANGLE_CLOSED;
            setState(BarrierState::Closing);
        }

        if (angle == target) return;
        if (fabsf(target - angle) <= maxStep) {
            angle = target;
            if (target == ANGLE_OPEN) {
                openedAt = now;  // counts the open time from when it reaches the top
                setState(BarrierState::Open);
            } else {
                setState(BarrierState::Closed);
            }
        } else {
            angle += (target > angle) ? maxStep : -maxStep;
        }
        ledcWrite(pin, angleToDuty(angle));
    }
};

Barrier entry{"ENTRY", SERVO_ENTRY_PIN};
Barrier exitBarrier{"EXIT", SERVO_EXIT_PIN};

// ---------------- Display ----------------
constexpr uint8_t OLED_ADDR = 0x3C;
constexpr int SCREEN_W = 128;
constexpr int SCREEN_H = 64;
constexpr unsigned long MESSAGE_TIME_MS = 2500;

Adafruit_SH1106G display(SCREEN_W, SCREEN_H, &Wire, -1);
bool displayOk = false;

String message = "Tap your card";  // bottom line
unsigned long messageAt = 0;
bool messageTemporary = false;
bool screenDirty = true;

void showMessage(const String &text, bool temporary = true) {
    message = text;
    messageAt = millis();
    messageTemporary = temporary;
    screenDirty = true;
}

void drawBarrierLine(int y, const char *label, const Barrier &b) {
    display.setTextSize(1);
    display.setCursor(0, y);
    display.print(label);
    display.setTextSize(2);
    display.setCursor(22, y - 4);
    display.print(stateText(b.state));
    if (b.state == BarrierState::Open) {
        display.setTextSize(1);
        display.setCursor(122, y);
        display.print(b.secondsLeft());
    }
}

void drawScreen() {
    if (!displayOk) return;
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);

    display.setTextSize(1);
    display.setCursor(0, 0);
    display.print("BLUSA Parking");
    display.drawLine(0, 10, SCREEN_W - 1, 10, SH110X_WHITE);

    drawBarrierLine(20, "IN", entry);
    drawBarrierLine(38, "OUT", exitBarrier);

    display.drawLine(0, 52, SCREEN_W - 1, 52, SH110X_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 55);
    display.print(message);
    display.display();
}

// Redraws only when something changes (or every second during the countdown).
void updateScreen() {
    static BarrierState lastEntry = BarrierState::Closed, lastExit = BarrierState::Closed;
    static int lastSecEntry = -1, lastSecExit = -1;

    if (messageTemporary && millis() - messageAt >= MESSAGE_TIME_MS) {
        showMessage("Tap your card", false);
    }
    const int secEntry = entry.state == BarrierState::Open ? entry.secondsLeft() : -1;
    const int secExit = exitBarrier.state == BarrierState::Open ? exitBarrier.secondsLeft() : -1;

    if (entry.state != lastEntry || exitBarrier.state != lastExit || secEntry != lastSecEntry ||
        secExit != lastSecExit) {
        screenDirty = true;
    }
    if (!screenDirty) return;

    lastEntry = entry.state;
    lastExit = exitBarrier.state;
    lastSecEntry = secEntry;
    lastSecExit = secExit;
    screenDirty = false;
    drawScreen();
}

// ---------------- NFC ----------------
Adafruit_PN532 nfc(-1, -1, &Wire);
bool nfcOk = false;

// Fixed authorized cards.
const Card AUTHORIZED[] = {
    {{0xA9, 0x7A, 0x3C, 0xE6}, 4},  // card tested on 22/12/2026
};
constexpr size_t AUTHORIZED_COUNT = sizeof(AUTHORIZED) / sizeof(AUTHORIZED[0]);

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
        showMessage("Already authorized");
    } else if (registeredCount >= MAX_REGISTERED) {
        Serial.println("  List full. Use 'b' to clear it.");
        showMessage("List full");
    } else {
        memcpy(registered[registeredCount].uid, uid, length);
        registered[registeredCount].length = length;
        registeredCount++;
        Serial.println("  Card REGISTERED as authorized.");
        showMessage("Card registered");
    }
}

bool startPN532() {
    nfc.begin();
    const uint32_t version = nfc.getFirmwareVersion();
    if (!version) return false;
    Serial.printf("PN532 found, firmware %u.%u\n", (version >> 16) & 0xFF,
                  (version >> 8) & 0xFF);
    nfc.SAMConfig();
    return true;
}

// ---------------- Serial Monitor ----------------
void printHelp() {
    Serial.println("BLUSA - NFC + barriers + display (ESP32-H2)");
    Serial.println("r: register the next card            l: list authorized cards");
    Serial.println("b: delete the registered cards       e: open the entry manually");
    Serial.println("s: open the exit                     ?: help");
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
            showMessage("Register: tap card", false);
            break;
        case 'l': listCards(); break;
        case 'b':
            registeredCount = 0;
            Serial.println("Registered cards deleted.");
            showMessage("Registered deleted");
            break;
        case 'e':
            showMessage("Manual entry");
            entry.open();
            break;
        case 's':
            showMessage("Vehicle leaving");
            exitBarrier.open();
            break;
        case '?': printHelp(); break;
        default: break;
    }
}

// ---------------- Program ----------------
void setup() {
    Serial.begin(115200);
    delay(2000);
    printHelp();

    Wire.begin(I2C_SDA, I2C_SCL);
    Wire.setClock(400000);  // faster display; PN532 and SH1106 support it

    displayOk = display.begin(OLED_ADDR, true);
    Serial.println(displayOk ? "Display OK (0x3C)." : "ERROR: display not found at 0x3C.");

    if (!entry.begin() || !exitBarrier.begin()) {
        Serial.println("ERROR: could not configure LEDC for the servos.");
    } else {
        Serial.println("Servos in closed position.");
    }

    nfcOk = startPN532();
    if (!nfcOk) {
        Serial.println("ERROR: PN532 not found. The exit still works with 's'.");
        showMessage("ERROR: NFC reader", false);
    }
    drawScreen();
}

void loop() {
    handleSerial();
    entry.update();
    exitBarrier.update();
    updateScreen();
    if (!nfcOk) {
        delay(10);
        return;
    }

    uint8_t uid[7] = {0};
    uint8_t uidLength = 0;
    // Short timeout so the barriers and the display keep updating.
    if (!nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength, 50)) {
        lastUidLength = 0;
        return;
    }
    if (uidLength == lastUidLength && memcmp(uid, lastUid, uidLength) == 0) return;
    memcpy(lastUid, uid, uidLength);
    lastUidLength = uidLength;

    printUid(uid, uidLength);
    // In register mode, a new card is only registered. If it was already
    // authorized, it is treated as a normal access and opens the entry.
    if (registerNext && !isAuthorized(uid, uidLength)) {
        registerNext = false;
        registerCard(uid, uidLength);
        return;
    }
    if (registerNext) {
        registerNext = false;
        Serial.println("  This card was already authorized.");
    }

    if (isAuthorized(uid, uidLength)) {
        Serial.println("  ACCESS GRANTED");
        showMessage("ACCESS GRANTED");
        entry.open();
    } else {
        Serial.println("  ACCESS DENIED (use 'r' to register it)");
        showMessage("ACCESS DENIED");
    }
}
