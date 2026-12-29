# PN532 NFC reader test — ESP32-H2 / LOLIN S3 (Arduino IDE)

> **Current board: ESP32-H2 (ESP32-H2-MINI-1).** The sketch detects the board
> by itself. Wiring, with the USB disconnected:
>
> | PN532 | ESP32-H2 pin |
> | --- | --- |
> | `VCC` | `3V3` (not 5V) |
> | `GND` | `G` |
> | `SDA` | `12` |
> | `SCL` | `22` |
>
> In Arduino IDE: Board **ESP32H2 Dev Module**, USB connected to the board's
> **UART** port, Serial Monitor at 115200. Avoid pins 2, 3, 8, 9 and 25
> (boot / RGB LED) and 26, 27 (USB). If the upload fails: hold `BOOT`, press
> `RESET`, release `BOOT`.
>
> Note: the ESP32-H2 **has no Wi-Fi** (only Bluetooth LE and 802.15.4/Thread/Zigbee).
>
> The sections below describe the previous LOLIN S3.

Checks that the PN532 responds over I2C and shows the UID of each card.
If the `AUTHORIZED[]` list is filled in, it also reports whether access is
granted or denied.

## 1. Set the PN532 to I2C mode

With the module unpowered, look at the two switches (or jumpers) next to the
`I2C / SPI / HSU` silkscreen:

| Mode | SW1 / channel 1 | SW2 / channel 2 |
| --- | --- | --- |
| **I2C** | **ON (H)** | **OFF (L)** |

If your board has a different table printed on it, follow the board's.

## 2. Wiring

With the USB disconnected, use a 4-wire cable on the white **I2C** connector in
the middle of the LOLIN S3 (between the `RST` and `IO0` buttons):

| Wire | LOLIN S3 connector | PN532 |
| --- | --- | --- |
| Red | `3.3V` | `VCC` |
| Black | `GND` | `GND` |
| Blue | GPIO42 (`SDA`) | `SDA` |
| Yellow | GPIO41 (`SCL`) | `SCL` |

Power the PN532 at **3.3 V**, not 5 V: some modules have pull-up resistors to
`VCC`, and at 5 V they would put 5 V on the ESP32-S3 GPIOs.
GPIO41/42 do not clash with the pins already used by the buzzer (4), the
HC-SR04 sensors (5–12) or the LEDs (15, 16). `IRQ` and `RSTO` are not needed.

Since it is not confirmed which pin each wire reaches, the sketch first tries
`SDA=42, SCL=41` and, if the PN532 does not respond, `SDA=41, SCL=42`. The
monitor shows which order worked and warns if the wires are swapped.

## 3. Set up Arduino IDE (first time only)

1. **File → Preferences → Additional boards manager URLs**, add:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools → Board → Boards Manager**: install **esp32 by Espressif Systems**.
3. **Tools → Manage Libraries**: install **Adafruit PN532**
   and accept **Install all** (includes Adafruit BusIO).

## 4. Upload and test

1. Open `nfc-pn532.ino` (Arduino IDE requires the folder to have the same name).
2. **Tools**:
   - Board: **LOLIN S3**
   - **USB CDC On Boot: Enabled** (otherwise the monitor shows nothing on the OTG port)
   - Port: the board's port
3. Connect the USB to the **OTG** port and press **Upload**.
   If the upload fails: hold `IO0` (BOOT), press `RST`, release `IO0` and upload again.
4. Open the **Serial Monitor at 115200 baud** and press `RST`.

Expected output:

```text
Trying SDA=GPIO42, SCL=GPIO41...
    Device at 0x24  <- PN532
PN532 found with SDA=GPIO42, SCL=GPIO41.
Chip PN532, firmware 1.6
Tap an NFC card on the reader...
UID (4 bytes): DE AD BE EF   ->  {{0xDE, 0xAD, 0xBE, 0xEF}, 4},
```

To test authorization, copy the `{{...}, 4},` part of a card into
`AUTHORIZED[]`, upload again, and check that this card gives `ACCESS GRANTED`
and another one gives `ACCESS DENIED`.

## Troubleshooting

| Symptom | Likely cause |
| --- | --- |
| Empty monitor | `USB CDC On Boot` disabled or a baud rate other than 115200 |
| The scan finds nothing with either order | Switches not in I2C mode, `GND` or `VCC` missing, cable not fully seated in the connector |
| 0x24 shows up but "the PN532 does not return the firmware" | Press `RST`; try unplugging and replugging the USB |
| Does not read cards | Hold the card less than 2–3 cm away, centred over the antenna; card is not ISO14443A (e.g. 125 kHz) |
