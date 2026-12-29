# Complete system wiring — BLUSA on ESP32-H2

Assembly guide for the whole system (both lanes) on the model. It uses the pin
assignment in [PINES-ESP32-H2.md](PINES-ESP32-H2.md), already tested part by
part with the sketches in `examples/`.

> Assemble **with no USB or power supply connected**. Connect the power only
> at the end, after checking the wiring (section 6).

## 1. General diagram

```text
                     EXTERNAL 5 V SUPPLY (≥ 2 A)
                        +5V │        │ GND
            ┌───────────────┘        └───────────────┐
            │  +5V rail                      GND rail │  (breadboard)
            │   ├─ Entry servo    (+)                 ├─ Entry servo    (−)
            │   ├─ Exit servo     (+)                 ├─ Exit servo     (−)
            │   ├─ HC-SR04 S1..S4 (VCC)               ├─ HC-SR04 S1..S4 (GND)
            │   └─ Capacitor 470–1000 µF (+)          ├─ Capacitor (−)
            │                                         ├─ ECHO dividers (3.3 kΩ)
            │                                         ├─ Buzzer (−)
            │                                         └─ ESP32-H2 pin G  ◄── COMMON GROUND
            │
   ESP32-H2 (powered over USB)
     3V3 ──── PN532 VCC, OLED VCC
     G   ──── PN532 GND, OLED GND, GND rail
     12  ──── SDA (PN532 + OLED)
     22  ──── SCL (PN532 + OLED)
     10  ──── entry servo signal
     11  ──── exit servo signal
      4  ──[1 kΩ]── buzzer (+)
      5  ──── TRIG S1 and TRIG S3    (TRIG_A)
     24  ──── TRIG S2 and TRIG S4    (TRIG_B)
      0  ◄─[divider]── ECHO S1  (entry arrival)
      1  ◄─[divider]── ECHO S2  (entry passage)
     13  ◄─[divider]── ECHO S3  (exit arrival)
     14  ◄─[divider]── ECHO S4  (exit passage)
```

**Do not connect** the external supply's `+5V` to the board's `5V` pin while
the board is plugged in over USB: only the **grounds** are joined.

## 2. Wiring table by component

### PN532 (NFC, entry)

| PN532 | ESP32-H2 | Notes |
| --- | --- | --- |
| `VCC` | `3V3` | Not to 5 V |
| `GND` | `G` | |
| `SDA` | `12` | |
| `SCL` | `22` | |
| Switches | — | I2C mode: `SEL0 = ON`, `SEL1 = OFF` |

### I2C OLED display (0.96" SSD1306, if used)

It shares the bus with the PN532, so it uses no extra pins. Address `0x3C`,
different from the PN532's (`0x24`).

| OLED | ESP32-H2 |
| --- | --- |
| `VCC` | `3V3` |
| `GND` | `G` |
| `SDA` | `12` |
| `SCL` (labelled `SCK` on many displays) | `22` |

On 4-pin OLEDs (`GND`, `VCC`, `SCK`, `SDA`), `SCK` is the I2C clock, that is,
`SCL`. If the display has 6–7 pins (`D0`, `D1`, `RES`, `DC`, `CS`), it is SPI
and does not go on this bus.

If you choose a 16×2 LCD, get one with an I2C backpack (PCF8574) powered at
5 V. In that case, check that the backpack has no pull-ups to 5 V on SDA/SCL,
or remove them, because they would reach the H2 pins.

### Servos (barriers)

| Servo wire | Entry servo | Exit servo |
| --- | --- | --- |
| Signal (orange/yellow) | `10` | `11` |
| `+` (red) | external +5V rail | external +5V rail |
| `−` (brown) | GND rail | GND rail |

Place the 470–1000 µF capacitor between +5V and GND **close to the servos**,
respecting the polarity (the stripe is the `−`).

### HC-SR04 (four sensors)

| Sensor | Position | `VCC` | `GND` | `TRIG` | `ECHO` (through divider) |
| --- | --- | --- | --- | --- | --- |
| S1 | Arrival, entry | +5V | GND | `5` | `0` |
| S2 | Passage, entry | +5V | GND | `24` | `1` |
| S3 | Arrival, exit | +5V | GND | `5` | `13` |
| S4 | Passage, exit | +5V | GND | `24` | `14` |

The `TRIG` pins are wired directly (3.3 V is enough to fire them). S1 and S3
share a wire from pin `5`; S2 and S4 share one from pin `24`. Place S1/S2 and
S3/S4 pointing in different directions or more than ~50 cm apart.

Each `ECHO` has **its own** divider (you need 4 × 2.2 kΩ and 4 × 3.3 kΩ):

```text
ECHO ──[ 2.2 kΩ ]──●──[ 3.3 kΩ ]── GND
                   │
                   └── GPIO (0, 1, 13 or 14)       ≈ 3.0 V when high
```

### Buzzer

| Buzzer | Connection |
| --- | --- |
| `+` | pin `4` through 1 kΩ |
| `−` | GND |

## 3. Recommended assembly order

Assemble and test in blocks, using the example for each one, before moving on
to the next. That way, if something fails, you know what broke it.

1. **Grounds and power**: +5V and GND rails on the breadboard, capacitor, and
   the wire from the board's `G` to the GND rail.
2. **PN532 + OLED** on I2C → test with `examples/nfc-pn532`.
3. **Servos** → test with `examples/nfc-servos` (commands `e` and `s`).
4. **Buzzer** → `examples/buzzer`.
5. **S1 and S2** (entry lane) with their dividers.
6. **S3 and S4** (exit lane) with their dividers.

The `hc-sr04` and `ultrasonidos-led` examples still use the LOLIN S3 pins
(5/6, 7/8…): to test the sensors on the H2, change the pins to the ones in this
table or use the final firmware.

## 4. Materials

| Part | Quantity |
| --- | ---: |
| 2.2 kΩ resistor | 4 |
| 3.3 kΩ resistor | 4 |
| 1 kΩ resistor (buzzer) | 1 |
| Electrolytic capacitor 470–1000 µF, ≥ 10 V | 1 |
| 5 V supply ≥ 2 A (with connector or terminals for the breadboard) | 1 |
| Male-to-female wires (sensors on the 3D-printed parts) | ~20 |
| Male-to-male wires | ~20 |

To bring the sensors and servos to their place on the 3D-printed parts, extend
them with male-to-female wires and bundle them by lane (tape or cable ties).
Label each `ECHO` wire with its sensor (S1–S4): they are the easiest to mix up.

## 5. Free pins and extensions

- Only pin `23` (UART0 RX) is left, and only as an input.
- Red/green LEDs or other outputs: **PCF8574** expander on the I2C bus (12/22).
- **Wi-Fi:** the ESP32-H2 **has no Wi-Fi** (only Bluetooth LE and 802.15.4).
  The remote monitoring described in the README needs the LOLIN S3 (ESP32-S3)
  or has to be done over Bluetooth LE.

## 6. Checks before powering on

- [ ] All `GND` connected: board, supply, servos, sensors, PN532, OLED.
- [ ] No `ECHO` goes straight to the board: they all go through their divider.
- [ ] PN532 and OLED at `3V3`, not 5 V.
- [ ] The external +5V does **not** go to the board's `5V` pin.
- [ ] Capacitor with the correct polarity.
- [ ] No wires on pins 2, 3, 8, 9, 25, 26, 27.
- [ ] With a multimeter: no continuity between +5V and GND.

Then: first turn on the external supply (servos still), then plug in the USB
and open the Serial Monitor at 115200.
