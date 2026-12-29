# Combined NFC + two servos test — ESP32-H2

An authorized card opens the **entry** barrier, which closes by itself after
3 s. An unauthorized card does not open it. The **exit** barrier opens with the
`s` command, which acts as the exit sensor while the HC-SR04 sensors are not
connected.

## Wiring

| Component | ESP32-H2 pin |
| --- | --- |
| PN532 `VCC` / `GND` | `3V3` / `G` |
| PN532 `SDA` / `SCL` | `12` / `22` (switches in I2C mode) |
| Entry servo (signal) | `10` |
| Exit servo (signal) | `11` |
| Servos `+` | 5 V (external supply, at least 2 A) |
| Servos `−` | Supply GND **and** board `G` |

With two servos, the USB `5V` pin may not be enough: if the board restarts when
the barriers move, switch them to an external supply and place a 470–1000 µF
capacitor next to them.

## Upload

Board **ESP32H2 Dev Module**, **USB CDC On Boot: Enabled**, library
**Adafruit PN532**. Serial Monitor at 115200 with **New Line**.

## Step-by-step test

1. On startup, check that "Servos in closed position" and "PN532 found" appear.
2. Type `e` and then `s`: each barrier opens, waits 3 s and closes.
3. Tap a card: `ACCESS DENIED` should appear.
4. Type `r` and tap the card: `Card REGISTERED` should appear.
5. Remove it and tap it again: `ACCESS GRANTED` should appear, and the entry
   barrier opens and closes by itself.
6. Tap another card: `ACCESS DENIED` should appear and the barrier does not move.
7. With the barrier open, tap the authorized card again: the barrier waits
   another 3 s before closing.

Cards registered with `r` are lost on restart. To keep them, copy the
`{{0x.., ...}, 4},` line from the monitor into `AUTHORIZED[]` and upload the
sketch again.

| Command | Action |
| --- | --- |
| `r` | Register the next card |
| `l` | List the authorized cards |
| `b` | Delete the cards registered with `r` |
| `e` / `s` | Open the entry / the exit manually |
| `?` | Help |
