# Complete system wiring — BLUSA on ESP32-H2

Assembly guide for the whole system (both lanes) on the model. It uses the pin
assignment in [PINES-ESP32-H2.md](PINES-ESP32-H2.md), already tested part by
part with the sketches in `examples/`.

> Assemble **with the USB disconnected**. Connect it only at the end, after
> checking the wiring (section 6).

## 1. General diagram

```text
   ESP32-H2 (powered over USB)
     5V  ──── HC-SR04 S1..S4 (VCC)
     3V3 ──── both servos (+), PN532 VCC, OLED VCC
     G   ──── GND rail: servos (−), HC-SR04, PN532 and OLED (GND)
     12  ──── SDA (PN532 + OLED)
     22  ──── SCL (PN532 + OLED)
     10  ──── entry servo signal
     11  ──── exit servo signal
      5  ──── TRIG S1 and TRIG S3    (TRIG_A)
     24  ──── TRIG S2 and TRIG S4    (TRIG_B)
      0  ◄─── ECHO S1  (entry arrival)
      1  ◄─── ECHO S2  (entry passage)
     13  ◄─── ECHO S3  (exit arrival)
     14  ◄─── ECHO S4  (exit passage)
```

The servos share the `3V3` pin with the PN532 and the OLED. If the board restarts
or the reader stops when a barrier moves, the servos are making that voltage
drop: try powering them from the `5V` pin.

## 2. Wiring table by component

### PN532 (NFC, entry)

| PN532 | ESP32-H2 | Notes |
| --- | --- | --- |
| `VCC` | `3V3` | Not to 5 V |
| `GND` | `G` | |
| `SDA` | `12` | |
| `SCL` | `22` | |
| Switches | — | I2C mode: `SEL0 = ON`, `SEL1 = OFF` |

### I2C OLED display (SH1106, 128×64)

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
| `+` (red) | `3V3` | `3V3` |
| `−` (brown) | GND rail | GND rail |

### HC-SR04 (four sensors)

| Sensor | Position | `VCC` | `GND` | `TRIG` | `ECHO` |
| --- | --- | --- | --- | --- | --- |
| S1 | Arrival, entry | +5V | GND | `5` | `0` |
| S2 | Passage, entry | +5V | GND | `24` | `1` |
| S3 | Arrival, exit | +5V | GND | `5` | `13` |
| S4 | Passage, exit | +5V | GND | `24` | `14` |

The `TRIG` pins are wired directly (3.3 V is enough to fire them). S1 and S3
share a wire from pin `5`; S2 and S4 share one from pin `24`. Place S1/S2 and
S3/S4 pointing in different directions or more than ~50 cm apart.

Each `ECHO` goes straight to its own pin. Note that an HC-SR04 powered at 5 V can
output up to 5 V on `ECHO`, and the ESP32-H2 inputs are rated for 3.3 V.

## 3. Recommended assembly order

Assemble and test in blocks, using the example for each one, before moving on
to the next. That way, if something fails, you know what broke it.

1. **Grounds and power**: 5V, 3V3 and GND rails on the breadboard, wired to
   the board's `5V`, `3V3` and `G` pins.
2. **PN532 + OLED** on I2C → test with `examples/nfc-pn532`.
3. **Servos** → test with `examples/nfc-servos` (commands `e` and `s`).
4. **S1 and S2** (entry lane).
5. **S3 and S4** (exit lane).

The `hc-sr04` and `ultrasonidos-led` examples still use the LOLIN S3 pins
(5/6, 7/8…): to test the sensors on the H2, change the pins to the ones in this
table or use the final firmware.

## 4. Materials

| Part | Quantity |
| --- | ---: |
| USB data cable | 1 |
| Male-to-female wires (sensors on the 3D-printed parts) | ~20 |
| Male-to-male wires | ~20 |

To bring the sensors and servos to their place on the 3D-printed parts, extend
them with male-to-female wires and bundle them by lane (tape or cable ties).
Label each `ECHO` wire with its sensor (S1–S4): they are the easiest to mix up.

## 5. Free pins and extensions

- Pin `4` is free. Pin `23` (UART0 RX) is also free, but only as an input.
- For more outputs: **PCF8574** expander on the I2C bus (12/22).
- **Wi-Fi:** the ESP32-H2 **has no Wi-Fi** (only Bluetooth LE and 802.15.4).
  Remote monitoring would need the LOLIN S3 (ESP32-S3) or Bluetooth LE.

## 6. Checks before powering on

- [ ] All `GND` connected: board, servos, sensors, PN532, OLED.
- [ ] Each `ECHO` goes to its own pin.
- [ ] PN532, OLED and servos at `3V3`; HC-SR04 at `5V`.
- [ ] No wires on pins 2, 3, 8, 9, 25, 26, 27.
- [ ] With a multimeter: no continuity between 5V and GND, or between 3V3 and GND.

Then plug in the USB and open the Serial Monitor at 115200.
