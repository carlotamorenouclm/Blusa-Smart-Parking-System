# Test of four HC-SR04 sensors and two LEDs — LOLIN S3

## Assembly

Disconnect the USB cables while you build the circuit. Start with S1 and the
two LEDs; when that works, add S2, S3 and S4. Read the name of each pin on the
sensor itself: if you turn it around, the order you see is reversed.

| Sensor | `VCC` | `GND` | `TRIG` direct | `ECHO` through its own divider |
| --- | --- | --- | --- | --- |
| S1 | `5V` | `GND` | GPIO5 | GPIO6 |
| S2 | `5V` | `GND` | GPIO7 | GPIO8 |
| S3 | `5V` | `GND` | GPIO9 | GPIO10 |
| S4 | `5V` | `GND` | GPIO11 | GPIO12 |

The GPIOs are the numbers printed on the LOLIN S3, not the breadboard numbers.
On the board in the photo, the `5V` and `GND` pins are next to the OTG
connector, at the end on the side of pin `12`. You can distribute `5V` and
`GND` along two breadboard rails. In the photo the rails have a break halfway
along: if you use both halves, join `+` to `+` and `−` to `−` with two jumpers.
Plug the four pins of each sensor into four isolated groups or use
female-to-male wires; a single rail would join all four pins.

Each `ECHO` needs this divider to lower the 5 V pulse to about 3 V:

```text
Sensor ECHO ──[ 2.2 kΩ ]──●──[ 3.3 kΩ ]── common GND
                          │
                          └── GPIO from the ECHO column
```

Do not connect `ECHO` directly to the GPIO. The four sensors need four 2.2 kΩ
resistors and four 3.3 kΩ resistors. Each divider has its own `●` point; they
all share `GND`.

```text
GPIO15 ──[ 330 Ω ]── red LED long leg    | short leg ── GND
GPIO16 ──[ 330 Ω ]── green LED long leg  | short leg ── GND
```

Each LED uses its own resistor. If the legs have been cut, the flat side of the
package identifies the cathode, which goes to `GND`.

## Upload and test

1. In VS Code, open the `ultrasonidos-led` folder, which has its own
   `platformio.ini`. Connect a USB data cable to the LOLIN S3's `OTG` port.
2. In PlatformIO → Project Tasks → `lolin_s3` → General, press **Upload**.
   This loads the test onto the board.
3. Open **Monitor** at **115200 baud**. On startup, the red LED lights up for
   one second and then the green one for another second. Press `RST` to see it
   again.
4. Place a flat piece of cardboard in front of each sensor, first at about
   40 cm and then at 10–15 cm. Check that the distance of that sensor changes
   in the monitor. If you have only connected S1, it is normal for S2–S4 to
   show `no echo`.

While measuring, red means that some sensor gives a valid distance of 25 cm or
less. Green means that there is at least one valid measurement and all the
valid ones are above 25 cm. If there are no valid measurements, both turn off.
If a connected sensor keeps showing `no echo` with the cardboard in front of
it, check its power, `GND`, `TRIG` and the midpoint of the `ECHO` divider.
