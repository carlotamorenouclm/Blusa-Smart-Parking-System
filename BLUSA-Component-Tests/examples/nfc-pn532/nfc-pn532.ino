// BLUSA - PN532 NFC reader test over I2C
// Supported boards (chosen automatically from the board selected in the IDE):
//
// ESP32-H2 (ESP32-H2-MINI-1, current board) -> Board "ESP32H2 Dev Module"
//   PN532 VCC -> pin 3V3        (not 5 V: this keeps SDA/SCL at 3.3 V)
//   PN532 GND -> pin G
//   PN532 SDA -> pin 12         (ESP32-H2 default I2C)
//   PN532 SCL -> pin 22
//   Avoid 2, 3, 8, 9, 25 (boot pins / RGB LED) and 26, 27 (USB).
//
// LOLIN S3 (ESP32-S3, previous board) -> white "I2C" connector:
//   Red 3.3V, Black GND, Blue GPIO42 (SDA), Yellow GPIO41 (SCL)
//
// PN532 switches in I2C mode (see README). IRQ and RSTO not connected.
// The sketch first tries the SDA/SCL order shown and, if the PN532 does not
// respond, the swapped order. It uses the one that works and reports it.
//
// Library: "Adafruit PN532" (install with its dependencies).

#include <Wire.h>
#include <Adafruit_PN532.h>

constexpr uint8_t PN532_ADDR = 0x24;

struct I2CPins {
    int sda;
    int scl;
};
// Test order: first the wiring shown above, then the swapped one.
#if defined(CONFIG_IDF_TARGET_ESP32H2)
const char *BOARD_NAME = "ESP32-H2";
const I2CPins PIN_OPTIONS[] = {
    {12, 22},
    {22, 12},
};
#else
const char *BOARD_NAME = "LOLIN S3 (ESP32-S3)";
const I2CPins PIN_OPTIONS[] = {
    {42, 41},
    {41, 42},
};
#endif

// No IRQ or RESET wires: the library polls the status over I2C.
Adafruit_PN532 nfc(-1, -1, &Wire);

uint8_t lastUid[7];
uint8_t lastUidLength = 0;

// List of authorized cards. Copy the UIDs shown in the monitor here.
struct Card {
    uint8_t uid[7];
    uint8_t length;
};
const Card AUTHORIZED[] = {
    // {{0xDE, 0xAD, 0xBE, 0xEF}, 4},
};
constexpr size_t AUTHORIZED_COUNT = sizeof(AUTHORIZED) / sizeof(AUTHORIZED[0]);

// Scans the I2C bus. Returns true if the PN532 (0x24) shows up.
bool scanI2C() {
    bool found = false;
    bool pn532 = false;
    for (uint8_t addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("    Device at 0x%02X%s\n", addr,
                          addr == PN532_ADDR ? "  <- PN532" : "");
            found = true;
            if (addr == PN532_ADDR) {
                pn532 = true;
            }
        }
    }
    if (!found) {
        Serial.println("    None.");
    }
    return pn532;
}

// Tries each pin order until the PN532 responds.
// Returns the firmware version (0 if it does not respond with any).
uint32_t findPN532(I2CPins &used) {
    for (const I2CPins &pins : PIN_OPTIONS) {
        Serial.printf("Trying SDA=GPIO%d, SCL=GPIO%d...\n", pins.sda, pins.scl);
        Wire.end();
        Wire.begin(pins.sda, pins.scl);
        Wire.setClock(100000);
        delay(50);

        if (!scanI2C()) {
            continue;
        }
        nfc.begin();
        uint32_t version = nfc.getFirmwareVersion();
        if (version) {
            used = pins;
            return version;
        }
        Serial.println("    0x24 shows up but the PN532 does not return the firmware.");
    }
    return 0;
}

bool isAuthorized(const uint8_t *uid, uint8_t length) {
    for (size_t i = 0; i < AUTHORIZED_COUNT; i++) {
        if (AUTHORIZED[i].length == length &&
            memcmp(AUTHORIZED[i].uid, uid, length) == 0) {
            return true;
        }
    }
    return false;
}

void printUid(const uint8_t *uid, uint8_t length) {
    Serial.print("UID (");
    Serial.print(length);
    Serial.print(" bytes): ");
    for (uint8_t i = 0; i < length; i++) {
        Serial.printf("%02X ", uid[i]);
    }
    // Format ready to copy into AUTHORIZED[]
    Serial.print("  ->  {{");
    for (uint8_t i = 0; i < length; i++) {
        Serial.printf("0x%02X%s", uid[i], i < length - 1 ? ", " : "");
    }
    Serial.printf("}, %u},\n", length);
}

void setup() {
    Serial.begin(115200);
    delay(3000);  // Time to open the Serial Monitor
    Serial.println();
    Serial.printf("BLUSA - PN532 NFC reader test (I2C) on %s\n", BOARD_NAME);

    I2CPins used{};
    uint32_t version = findPN532(used);
    if (!version) {
        Serial.println("ERROR: PN532 not found with any pin order.");
        Serial.printf("Check: VCC to 3.3V, GND, SDA/SCL on GPIO%d/GPIO%d,\n",
                      PIN_OPTIONS[0].sda, PIN_OPTIONS[0].scl);
        Serial.println("PN532 switches in I2C mode. Press RST to retry.");
        while (true) {
            delay(1000);
        }
    }

    Serial.printf("PN532 found with SDA=GPIO%d, SCL=GPIO%d.\n", used.sda, used.scl);
    if (used.sda != PIN_OPTIONS[0].sda) {
        Serial.println("  Warning: the SDA and SCL wires are swapped compared to the diagram.");
    }
    Serial.printf("Chip PN5%02X, firmware %u.%u\n",
                  (version >> 24) & 0xFF, (version >> 16) & 0xFF,
                  (version >> 8) & 0xFF);

    nfc.SAMConfig();  // Configures the reader to read cards
    Serial.println("Tap an NFC card on the reader...");
}

void loop() {
    uint8_t uid[7] = {0};
    uint8_t uidLength = 0;

    // Waits for an ISO14443A card (MIFARE, NTAG...) for 500 ms at most.
    bool found = nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLength, 500);

    if (!found) {
        // Periodic message to show that the program is still alive.
        static unsigned long lastBeat = 0;
        if (millis() - lastBeat > 5000) {
            lastBeat = millis();
            Serial.println("Waiting for a card...");
        }
        if (lastUidLength != 0) {
            Serial.println("Card removed.");
            lastUidLength = 0;
        }
        return;
    }

    // Reports only once per card while it stays on the reader.
    if (uidLength == lastUidLength && memcmp(uid, lastUid, uidLength) == 0) {
        delay(200);
        return;
    }
    memcpy(lastUid, uid, uidLength);
    lastUidLength = uidLength;

    printUid(uid, uidLength);
    if (AUTHORIZED_COUNT == 0) {
        Serial.println("  (AUTHORIZED list empty: only the UID is shown)");
    } else if (isAuthorized(uid, uidLength)) {
        Serial.println("  ACCESS GRANTED");
    } else {
        Serial.println("  ACCESS DENIED");
    }
}
