#include <Arduino.h>

// Wiring: GPIO4 -> 1 kOhm resistor -> buzzer (+).
// The other buzzer terminal goes to GND. Do not connect to 5 V.
constexpr uint8_t BUZZER_PIN = 4;

void printHelp() {
    Serial.println("BLUSA - Buzzer test on GPIO4 with a 1 kOhm resistor");
    Serial.println("d: continuous 200 ms pulse (active buzzer test)");
    Serial.println("t: three short tones of 1000, 2000 and 4000 Hz");
    Serial.println("m: play the BLUSA melody once");
    Serial.println("?: show these instructions");
}

void setup() {
    digitalWrite(BUZZER_PIN, LOW);
    pinMode(BUZZER_PIN, OUTPUT);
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
    if (command == 'd' || command == 'D') {
        Serial.println("Continuous pulse: 200 ms");
        digitalWrite(BUZZER_PIN, HIGH);
        delay(200);
        digitalWrite(BUZZER_PIN, LOW);
        Serial.println("End of the pulse. Buzzer off.");
    } else if (command == 't' || command == 'T') {
        if (!ledcAttach(BUZZER_PIN, 1000, 10)) {
            Serial.println("Error configuring the tones. Buzzer off.");
            return;
        }
        const unsigned int frequencies[] = {1000, 2000, 4000};
        for (unsigned int frequency : frequencies) {
            Serial.printf("Tone: %u Hz\n", frequency);
            ledcWriteTone(BUZZER_PIN, frequency);
            delay(200);
            ledcWrite(BUZZER_PIN, 0);
            delay(300);
        }
        ledcDetach(BUZZER_PIN);
        pinMode(BUZZER_PIN, OUTPUT);
        digitalWrite(BUZZER_PIN, LOW);
        Serial.println("End of the tones. Buzzer off.");
    } else if (command == 'm' || command == 'M') {
        // Original melody, in a high octave for the buzzer.
        struct Note {
            unsigned int frequency;
            unsigned int duration;
        };
        const Note melody[] = {
            {1047, 180}, {1319, 180}, {1568, 360}, {1319, 180},
            {1175, 180}, {1397, 180}, {1760, 360}, {1568, 180},
            {1319, 180}, {1568, 180}, {2093, 360}, {1760, 180},
            {1568, 180}, {1397, 180}, {1175, 180}, {1047, 540}
        };
        if (!ledcAttach(BUZZER_PIN, 1000, 10)) {
            Serial.println("Error configuring the melody. Buzzer off.");
            return;
        }
        Serial.println("Playing the BLUSA melody...");
        for (const Note &note : melody) {
            ledcWriteTone(BUZZER_PIN, note.frequency);
            delay(note.duration);
            ledcWrite(BUZZER_PIN, 0);
            delay(50);
        }
        ledcDetach(BUZZER_PIN);
        pinMode(BUZZER_PIN, OUTPUT);
        digitalWrite(BUZZER_PIN, LOW);
        Serial.println("End of the melody. Buzzer off.");
    } else if (command == '?') {
        printHelp();
    }
}
