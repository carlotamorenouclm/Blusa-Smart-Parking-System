# Pin assignment — BLUSA on ESP32-H2

Proposal for the complete system, with both lanes. The entry lane is built
first and the exit lane uses the pins reserved below.

In Arduino IDE: Board **ESP32H2 Dev Module**, **USB CDC On Boot: Enabled**.

## Table

| GPIO | Function | Lane | Notes |
| ---: | --- | --- | --- |
| 12 | I2C `SDA` | — | PN532 (and the display, if I2C, on the same bus) |
| 22 | I2C `SCL` | — | PN532 (and the display) |
| 10 | Entry barrier servo | Entry | Already tested |
| 4 | Buzzer (with 1 kΩ) | — | Same pin as on the LOLIN S3 |
| 5 | `TRIG_A`: S1 (entry arrival) **and** S3 (exit arrival) | Both | One wire to both `TRIG` pins |
| 24 | `TRIG_B`: S2 (entry passage) **and** S4 (exit passage) | Both | This is UART0 TX: it sends harmless pulses at boot |
| 0 | `ECHO` S1 (entry arrival) | Entry | With 2.2 kΩ / 3.3 kΩ divider |
| 1 | `ECHO` S2 (entry passage) | Entry | With divider |
| 13 | `ECHO` S3 (exit arrival) | Exit | With divider |
| 14 | `ECHO` S4 (exit passage) | Exit | With divider |
| 11 | Exit barrier servo | Exit | |
| 23 | Free | — | This is UART0 RX: use it only as an input |

**Do not use:** 2, 3, 8, 9 and 25 (boot pins / RGB LED) or 26 and 27 (USB).

## Why the `TRIG` pins are shared

Leaving out the boot and USB pins, the H2 only has about 11 free GPIOs. One
`TRIG` and one `ECHO` per sensor would require 13 pins (8 for sensors, 2 for
servos, 1 for the buzzer and 2 for I2C), and they do not fit.

That is why a single pin fires two sensors, one from each lane, and each
sensor keeps its own `ECHO`. The program reads the `ECHO` pins one at a time.
To stop one lane from hearing the other one's echo, the sensors of different
lanes must point in separate directions or be more than about 50 cm apart.

If another pin is ever needed (for example, for the red and green LEDs), a
PCF8574 I2C expander can be added to the bus on pins 12 and 22.

## Power supply

- HC-SR04: `VCC` to 5 V, `ECHO` **always** through the divider.
- Servos: 5 V with a 470–1000 µF capacitor. With both servos, use an external
  5 V supply rated for at least 2 A.
- PN532: at 3.3 V.
- All `GND` connected together.

> Check the silkscreen of your board to make sure pins 0, 1, 13, 14, 23 and 24
> are available on the headers. Some H2 boards do not expose all of them.
