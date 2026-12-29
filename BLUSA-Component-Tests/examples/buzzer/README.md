# Buzzer test — LOLIN S3

Standalone copy of the program tested on 3 November 2026.
It includes a short pulse, three tones and a BLUSA melody.
Sound was confirmed on the buzzer used; its model, rated voltage and whether it
is active or passive were not identified.

## Wiring used

With the USB disconnected, assemble:

```text
GPIO4 -> 1 kOhm resistor -> positive (+) of the buzzer
GND   -------------------> other buzzer terminal
```

GPIO4 is the pin marked 4 on the board, not the fourth pin or group 4 of the
breadboard. The brown-black-red resistor has no polarity.
Do not connect the buzzer to 5 V or 3V3 in this setup.

## Repeat the test with VS Code and PlatformIO

1. Open this `buzzer` folder (the one containing this README and its own
   `platformio.ini`) from File > Open Folder.
2. Connect the LOLIN S3 to the Mac through the OTG USB with a data cable.
3. In PlatformIO > Project Tasks > lolin_s3 > General, select Upload.
   This replaces whatever program is on the board.
4. Open Monitor at 115200 baud.
5. Type one of the following commands and press Enter.

| Command | Action |
| --- | --- |
| `d` | Continuous 200 ms pulse |
| `t` | Three tones of 1000, 2000 and 4000 Hz |
| `m` | Play the BLUSA melody once, about 5 seconds |
| `?` | Show the instructions |

The buzzer stays off until it receives a command and turns off again when it
finishes. The serial output confirms that the program ran; the sound must be
checked by ear. With 1 kOhm it may sound quiet, and silence alone does not
prove that another buzzer is faulty.

## Tool versions

The platform is pinned to Espressif32 6.13.0, used during the test, with
Arduino-ESP32 2.0.17. The program uses its LEDC 2.x API; do not upgrade to
Arduino-ESP32 3.x without adapting those calls.

This copy is kept outside the main `src` so that it is preserved while the
tests for the following components are prepared.
