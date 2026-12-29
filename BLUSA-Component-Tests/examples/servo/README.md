# Barrier servo test — ESP32-H2 (Arduino IDE)

Checks that the servo moves to the barrier positions (closed = 0°,
open = 90°) and that the board does not restart because of voltage drops when
it moves. It needs no libraries.

## 1. Wiring

With the USB disconnected:

| Servo wire | Connect to |
| --- | --- |
| Orange / yellow (signal) | ESP32-H2 pin `10` |
| Red (+) | `+5 V` of the external supply |
| Brown / black (−) | Supply `GND` **and** ESP32-H2 `G` |

- **Common ground required:** without a shared GND the servo does not
  understand the signal or it jitters.
- **Do not power the servo from a GPIO or from `3V3`.** When it starts moving,
  an SG90 can draw more than 500 mA and restart the board.
- For a short test with **a single SG90**, you can use the board's `5V` pin
  (it comes from the USB). Place a 470–1000 µF capacitor between `5V` and `GND`
  next to the servo. For the final assembly with two servos, use an external
  5 V supply rated for at least 2 A.
- Pin 10 does not clash with the PN532 (pins 12 and 22). Avoid pins 2, 3, 8, 9
  and 25 (boot / RGB LED) and pins 26 and 27 (USB).

## 2. Upload and test

1. Open `servo.ino` (the folder must be called `servo`).
2. In **Tools**:
   - Board: **ESP32H2 Dev Module**
   - **USB CDC On Boot: Enabled**. This is required if the board shows up as
     `usbmodem` (native USB): without this option the monitor shows nothing and
     the servo does not receive the commands.
   - Port: the board's port
3. Press **Upload**. If the upload fails, hold `BOOT`, press `RESET` and
   release `BOOT`.
4. Open the **Serial Monitor at 115200 baud** with the line ending set to
   **New Line**.

On startup, the servo goes to 0° (closed). Commands:

| Command | Action |
| --- | --- |
| `a` | Open the barrier (90°) |
| `c` | Close the barrier (0°) |
| `s` | Slow sweep 0° → 180° → 0° |
| `0`…`180` | Go to that angle |
| `x` | Stop sending pulses (the servo is released) |
| `?` | Help |

## 3. What to check

- [ ] `a` and `c` move the arm about 90° smoothly.
- [ ] The board **does not restart** when the servo moves; the monitor does not
      show the startup help again.
- [ ] At the ends (`0` and `180`) the servo does not buzz or strain.
- [ ] Mount the barrier arm so that it is horizontal at 0°.
      If `ANGLE_OPEN` (90°) does not leave the barrier vertical, adjust the
      value in the sketch.

## Troubleshooting

| Symptom | Likely cause |
| --- | --- |
| Nothing happens and the monitor is empty | **USB CDC On Boot** disabled. Set it to **Enabled** and upload the sketch again (issue found on 23-11-2026) |
| It does not move | The common ground is missing, the signal wire is not on pin 10 or the servo is not getting 5 V |
| It jitters or moves erratically | Loose common ground, weak supply or missing capacitor |
| The board restarts when it moves | The servo is powered from the same USB without a capacitor: use an external supply |
| It buzzes at 0° or 180° | Adjust `PULSE_MIN_US` / `PULSE_MAX_US` (e.g. 600 / 2300) |
| `Error: could not configure LEDC` | The ESP32 core is old: update **esp32 by Espressif** to version 3.x |
