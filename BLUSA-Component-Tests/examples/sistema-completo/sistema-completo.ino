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
//
// SPACES: each confirmed entry takes one space and each confirmed exit frees
// one. When the parking is full, the entry does not ask for a card.
//
// WEB PAGE: open web/index.html in Chrome or Edge with the board connected by
// USB. It shows the free spaces and adds or removes member cards. Members and
// occupied spaces are kept in the board's memory when it is powered off.

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_PN532.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#if !CONFIG_IDF_TARGET_ESP32H2
#error "Select the ESP32H2 Dev Module board"
#endif

// ---------------- Model settings ----------------
constexpr int CAPACITY = 4;                  // parking spaces
constexpr float ENTRY_ARRIVAL_CM = 15.0f;  // S1: car arriving at the entry
constexpr float EXIT_ARRIVAL_CM = 7.0f;    // S3: car arriving at the exit (there is a fixed cable at 9 cm)
constexpr float PASSAGE_CM = 8.0f;   // S2 and S4: car under the barrier
constexpr int ENTRY_ANGLE_CLOSED = 0;
constexpr int EXIT_ANGLE_CLOSED = 0;
constexpr int ANGLE_OPEN = 90;
constexpr unsigned long DENIED_TIME_MS = 2500;  // how long "DENIED" is shown
constexpr unsigned long SCAN_TIME_MS = 30000;   // time to tap a new card from the web page

// Arduino IDE declares the functions before the rest, so it needs these names.
struct Sensor;
struct Lane;

// ---------------- Members ----------------
constexpr size_t MAX_MEMBERS = 30;
constexpr size_t MAX_NAME = 32;  // bytes

struct Member {
    uint8_t uid[7];
    uint8_t length;
    char name[MAX_NAME + 1];
};

// Only used the first time the program runs. After that, members are managed
// from the web page.
const Member FIRST_MEMBER = {{0xA9, 0x7A, 0x3C, 0xE6}, 4, "Member 1"};

Preferences memory;  // flash memory, survives power off
Member members[MAX_MEMBERS];
size_t memberCount = 0;
int occupied = 0;

bool saveMembers() {
    if (memberCount == 0) return memory.putBool("empty", true) > 0;
    const size_t size = memberCount * sizeof(Member);
    if (memory.putBytes("members", members, size) != size) return false;
    return memory.putBool("empty", false) > 0;
}

void loadMemory() {
    memory.begin("blusa", false);
    occupied = constrain(memory.getInt("occupied", 0), 0, CAPACITY);
    if (memory.getBool("empty", false)) return;
    const size_t size = memory.getBytesLength("members");
    if (size > 0 && size <= sizeof(members) && size % sizeof(Member) == 0) {
        memory.getBytes("members", members, size);
        memberCount = size / sizeof(Member);
    } else {
        members[0] = FIRST_MEMBER;
        memberCount = 1;
        saveMembers();
    }
}

// Returns the position of the card in members[], or -1.
int findMember(const uint8_t *uid, uint8_t length) {
    for (size_t i = 0; i < memberCount; i++)
        if (members[i].length == length && memcmp(members[i].uid, uid, length) == 0) return i;
    return -1;
}

// ---------------- Spaces ----------------
int freeSpaces() { return CAPACITY - occupied; }

void setOccupied(int count) {
    count = constrain(count, 0, CAPACITY);
    if (count == occupied) return;
    occupied = count;
    memory.putInt("occupied", occupied);
}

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
    bool isMoving() const { return angle != target; }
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
    bool countCar = true;  // whether the next passage changes the free spaces

    void open(bool newCar = true) {
        countCar = newCar;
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
                if (countCar) {
                    setOccupied(occupied + (needsCard ? 1 : -1));
                    Serial.printf("@{\"type\":\"event\",\"event\":\"%s\"}\n", needsCard ? "entry" : "exit");
                }
                // At the exit, if another car is already waiting, stay open. At the
                // entry, close: the next car needs its own card.
                if (!needsCard && arrival.present) open();
                else close();
                break;
            case LaneState::Closing:
                // Never comes down on a car.
                // If only the passage sensor sees it, it is the car that has
                // just been counted: reopen without counting it again.
                if (!needsCard && arrival.present) open();
                else if (passage.present) open(false);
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
bool scanning = false;  // the web page is waiting for a new card
unsigned long scanAt = 0;
uint8_t lastLength = 0;  // card resting on the reader (0 = none)

bool startNfc() {
    nfc.begin();
    if (!nfc.getFirmwareVersion()) return false;
    return nfc.SAMConfig();
}

void printUid(const uint8_t *uid, uint8_t length) {
    for (uint8_t i = 0; i < length; i++) Serial.printf("%02X", uid[i]);
}

// Sends a message about a card to the web page.
void sendCard(const char *start, const uint8_t *uid, uint8_t length) {
    const int i = findMember(uid, length);
    Serial.printf("@{%s,\"uid\":\"", start);
    printUid(uid, length);
    Serial.printf("\",\"name\":\"%s\"}\n", i >= 0 ? members[i].name : "");
}

// Reads the card only while a car is waiting at the entry and there is space,
// or while the web page is adding a member.
void checkCard() {
    static uint8_t lastUid[7];
    static bool reading = false;

    if (scanning && millis() - scanAt >= SCAN_TIME_MS) scanning = false;
    const bool carWaiting = entryLane.state == LaneState::WaitingCard && freeSpaces() > 0;
    if (!carWaiting) denied = false;
    if (!carWaiting && !scanning) {
        lastLength = 0;
        reading = false;
        return;
    }
    if (denied && millis() - deniedAt >= DENIED_TIME_MS) denied = false;
    if (!nfcOk) return;
    // Set the reader up again for each car, so that nothing is left over from
    // the previous card.
    if (!reading) {
        nfcOk = nfc.SAMConfig();
        if (!nfcOk) return;
        reading = true;
    }

    uint8_t uid[10] = {0};
    uint8_t length = 0;
    // Short wait so the exit barrier does not stall.
    if (!nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &length, 50)) {
        lastLength = 0;  // card removed
        // Check that the reader is still alive (with the exit still, because
        // it takes up to 1 s if it does not answer). retryNfc() recovers it.
        static unsigned long lastCheck = 0;
        if (millis() - lastCheck >= 2000 && !exitLane.barrier.isMoving()) {
            nfcOk = nfc.getFirmwareVersion() != 0;
            lastCheck = millis();
            if (!nfcOk) Serial.println("ERROR: the PN532 has stopped responding");
        }
        return;
    }
    if (length == 0 || length > sizeof(lastUid)) return;
    // A card left on the reader is checked only once.
    if (length == lastLength && memcmp(uid, lastUid, length) == 0) return;
    memcpy(lastUid, uid, length);
    lastLength = length;

    if (scanning) {  // new member: only report the card, do not open
        scanning = false;
        sendCard("\"type\":\"card\"", uid, length);
    } else if (findMember(uid, length) >= 0) {
        Serial.println("ENTRY: ACCESS GRANTED");
        sendCard("\"type\":\"event\",\"event\":\"granted\"", uid, length);
        denied = false;
        entryLane.open();
    } else {
        Serial.println("ENTRY: ACCESS DENIED");
        sendCard("\"type\":\"event\",\"event\":\"denied\"", uid, length);
        denied = true;
        deniedAt = millis();
    }
}

// If the reader does not respond, retry while the barriers are still.
void retryNfc() {
    static unsigned long lastTry = 0;
    if (nfcOk || millis() - lastTry < 3000) return;
    if (exitLane.barrier.isMoving() || entryLane.barrier.isMoving()) return;
    nfcOk = startNfc();
    lastTry = millis();
    Serial.println(nfcOk ? "PN532 OK" : "ERROR: the PN532 does not respond (SDA 12, SCL 22, I2C mode)");
}

// ---------------- Display ----------------
Adafruit_SH1106G display(128, 64, &Wire, -1);
bool displayOk = false;

void updateScreen() {
    static const char *shown[3] = {nullptr, nullptr, nullptr};
    static int shownFree = -1;
    char freeText[32];
    snprintf(freeText, sizeof(freeText), "Free: %d/%d", freeSpaces(), CAPACITY);
    const char *line1 = "Welcome";
    const char *line2 = "";  // empty = free spaces
    switch (entryLane.state) {
        case LaneState::Free:
            if (freeSpaces() == 0) { line1 = "PARKING"; line2 = "FULL"; }
            break;
        case LaneState::WaitingCard:
            if (freeSpaces() == 0) { line1 = "PARKING"; line2 = "FULL"; }
            else if (!nfcOk) { line1 = "ERROR"; line2 = "NFC READER"; }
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
    if (scanning) { line1 = "TAP NEW"; line2 = "CARD"; }
    const char *exitText = "Exit: closed";
    if (exitLane.state == LaneState::Closing) exitText = "Exit: closing";
    else if (exitLane.state != LaneState::Free) exitText = "Exit: open";

    // Redraw only when something changes (the texts are constants).
    if (!displayOk || (line1 == shown[0] && line2 == shown[1] && exitText == shown[2] &&
                       freeSpaces() == shownFree)) return;
    shown[0] = line1;
    shown[1] = line2;
    shown[2] = exitText;
    shownFree = freeSpaces();

    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(2);
    display.setCursor(0, 6);
    display.print(line1);
    display.setCursor(0, 28);
    display.print(line2[0] ? line2 : freeText);
    display.drawLine(0, 50, 127, 50, SH110X_WHITE);
    display.setTextSize(1);
    display.setCursor(0, 55);
    display.print(exitText);
    display.display();
}

// ---------------- Web page and Serial Monitor ----------------
// Commands, one per line:
//   GET                 send the members and the current state
//   SCAN / STOP         start / cancel reading a new card
//   ADD <uid> <name>    add a member
//   DEL <uid>           remove a member
//   OCC <n>             correct the number of occupied spaces
//   c                   close the open barriers that have no car in front
// Messages for the web page start with '@' and are JSON.
const char *barrierText(const Lane &lane) {
    if (lane.state == LaneState::Closing) return "closing";
    if (lane.state == LaneState::Open || lane.state == LaneState::Passing) return "open";
    return "closed";
}

void sendState(bool force) {
    static int last = -1;
    const bool waiting = entryLane.state == LaneState::WaitingCard;
    const int now = occupied * 1000 + (int)entryLane.state * 100 + (int)exitLane.state * 10 +
                    nfcOk * 2 + scanning;
    if (now == last && !force) return;
    last = now;
    Serial.printf("@{\"type\":\"state\",\"capacity\":%d,\"occupied\":%d,\"entry\":\"%s\",\"waiting\":%s,"
                  "\"exit\":\"%s\",\"nfc\":%s,\"scanning\":%s}\n",
                  CAPACITY, occupied, barrierText(entryLane), waiting ? "true" : "false",
                  barrierText(exitLane), nfcOk ? "true" : "false", scanning ? "true" : "false");
}

void sendMembers() {
    Serial.printf("@{\"type\":\"members\",\"max\":%d,\"members\":[", (int)MAX_MEMBERS);
    for (size_t i = 0; i < memberCount; i++) {
        Serial.print(i ? ",{\"uid\":\"" : "{\"uid\":\"");
        printUid(members[i].uid, members[i].length);
        Serial.printf("\",\"name\":\"%s\"}", members[i].name);
    }
    Serial.println("]}");
}

void sendResult(bool ok, const char *message) {
    Serial.printf("@{\"type\":\"%s\",\"message\":\"%s\"}\n", ok ? "ok" : "error", message);
}

// Reads a UID in hexadecimal (4 or 7 bytes). Returns its length, or 0.
uint8_t parseUid(const char *text, uint8_t *uid) {
    const size_t digits = strspn(text, "0123456789ABCDEFabcdef");
    if ((digits != 8 && digits != 14) || (text[digits] != ' ' && text[digits] != 0)) return 0;
    for (size_t i = 0; i < digits / 2; i++) {
        const char pair[3] = {text[2 * i], text[2 * i + 1], 0};
        uid[i] = strtoul(pair, nullptr, 16);
    }
    return digits / 2;
}

void addMember(const char *text) {
    Member member = {};
    member.length = parseUid(text, member.uid);
    if (!member.length) return sendResult(false, "Invalid card number");
    if (findMember(member.uid, member.length) >= 0) return sendResult(false, "This card is already a member");
    if (memberCount >= MAX_MEMBERS) return sendResult(false, "The member list is full");

    const char *name = text + member.length * 2;
    while (*name == ' ') name++;
    size_t n = 0;
    for (; *name && n < MAX_NAME; name++)  // no characters that would break the JSON
        if ((uint8_t)*name >= 32 && *name != '"' && *name != '\\') member.name[n++] = *name;
    if (n == 0) return sendResult(false, "The name is missing");

    members[memberCount++] = member;
    if (!saveMembers()) {
        memberCount--;
        return sendResult(false, "Could not save to memory");
    }
    sendMembers();
    sendResult(true, "Member added");
}

void removeMember(const char *text) {
    uint8_t uid[7];
    const uint8_t length = parseUid(text, uid);
    const int found = length ? findMember(uid, length) : -1;
    if (found < 0) return sendResult(false, "This card is not a member");
    const Member removed = members[found];
    members[found] = members[--memberCount];
    if (!saveMembers()) {
        members[memberCount++] = members[found];
        members[found] = removed;
        return sendResult(false, "Could not save to memory");
    }
    sendMembers();
    sendResult(true, "Member removed");
}

void closeBarriers() {
    for (Lane *lane : {&entryLane, &exitLane}) {
        if (lane->state != LaneState::Open && lane->state != LaneState::Passing) continue;
        if (lane->arrival.present || lane->passage.present)
            Serial.printf("%s: not closing, there is a car\n", lane->name);
        else
            lane->close();
    }
}

void runCommand(const char *line) {
    if (!strcmp(line, "c") || !strcmp(line, "C")) {
        closeBarriers();
    } else if (!strcmp(line, "GET")) {
        sendMembers();
        sendState(true);
    } else if (!strcmp(line, "SCAN")) {
        if (!nfcOk) return sendResult(false, "The NFC reader does not respond");
        scanning = true;
        scanAt = millis();
        lastLength = 0;
    } else if (!strcmp(line, "STOP")) {
        scanning = false;
    } else if (!strncmp(line, "ADD ", 4)) {
        addMember(line + 4);
    } else if (!strncmp(line, "DEL ", 4)) {
        removeMember(line + 4);
    } else if (!strncmp(line, "OCC ", 4)) {
        char *end;
        const long count = strtol(line + 4, &end, 10);
        if (end == line + 4 || *end || count < 0 || count > CAPACITY)
            return sendResult(false, "Invalid number of spaces");
        setOccupied(count);
        sendResult(true, "Spaces corrected");
    }
}

void readCommands() {
    static char line[80];
    static size_t length = 0;
    static bool tooLong = false;
    static unsigned long lastChar = 0;
    while (Serial.available()) {
        const char c = Serial.read();
        lastChar = millis();
        if (c == '\n' || c == '\r') {
            line[length] = 0;
            if (length && !tooLong) runCommand(line);
            length = 0;
            tooLong = false;
        } else if (length < sizeof(line) - 1) {
            line[length++] = c;
        } else {
            tooLong = true;
        }
    }
    // "c" also works with the Serial Monitor set to "No Line Ending".
    if (length == 1 && millis() - lastChar >= 300) {
        line[1] = 0;
        length = 0;
        runCommand(line);
    }
}

// ---------------- Program ----------------
void setup() {
    Serial.setTxBufferSize(4096);  // the member list must fit
    Serial.begin(115200);
    loadMemory();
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
    readCommands();
    entryLane.barrier.move();
    exitLane.barrier.move();
    updateScreen();
    sendState(false);
    delay(2);
}
