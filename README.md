# BLUSA — Smart Parking System

A working scale model of an automated car park, built around an **ESP32-H2**.
Members open the entry barrier with an NFC card, the exit barrier opens by
itself, and a web page shows the free spaces and manages the member cards.

Embedded Systems seminar project, 2026/2027.

[![A toy bus enters the model car park and the web page goes from 4 to 3 free spaces](docs/images/car-entering.gif)](docs/video/demo.mp4)

*A car entering, sped up. [Watch the full video](docs/video/demo.mp4), with the
entry and the exit (33 s, no sound).*

## What it does

- **Entry with NFC card.** When a car arrives, the display asks for the card.
  Only members can enter.
- **Automatic exit.** The exit barrier opens when a car approaches.
- **Safe closing.** Each barrier closes once its second sensor has seen the car
  pass, and goes back up if a car appears underneath.
- **Space counter.** The model has 4 spaces. When it is full, the entry stays
  closed and the exit keeps working.
- **Web page.** Shows the free spaces and the state of the barriers, and adds or
  removes member cards.
- **Persistent memory.** Members and occupied spaces are kept when the board is
  powered off.

## How it works

Each lane has two ultrasonic sensors: one detects the car arriving and the
other detects it passing under the barrier.

```mermaid
flowchart LR
    subgraph Entry
        A[S1 detects a car] --> B{Free spaces?}
        B -- No --> F[PARKING FULL]
        B -- Yes --> C[TAP YOUR CARD]
        C --> D{Member?}
        D -- No --> G[ACCESS DENIED]
        G --> C
        D -- Yes --> E[Barrier opens]
        E --> H[S2 sees it pass]
        H --> I[Barrier closes<br/>one space less]
    end
    subgraph Exit
        J[S3 detects a car] --> K[Barrier opens]
        K --> L[S4 sees it pass]
        L --> M[Barrier closes<br/>one space more]
    end
```

## Hardware

| Component | Quantity | Purpose |
| --- | ---: | --- |
| ESP32-H2 development board | 1 | Controller |
| PN532 NFC reader (I2C mode) | 1 | Reads the member cards |
| NFC cards, ISO 14443A (MIFARE, NTAG) | As needed | Member identification |
| HC-SR04 ultrasonic sensor | 4 | Arrival and passage, two per lane |
| Servo motor (SG90 or similar) | 2 | Entry and exit barriers |
| SH1106 128×64 OLED display (I2C) | 1 | Messages for the driver |
| USB data cable | 1 | Power and connection to the web page |

Everything is powered from the board's USB connection: the servos, the display and
the NFC reader from the `3V3` pin, and the ultrasonic sensors from the `5V` pin.

### Pins

| Signal | ESP32-H2 pin |
| --- | ---: |
| I2C `SDA` / `SCL` (PN532 and OLED) | 12 / 22 |
| `TRIG` of S1 (entry arrival) and S3 (exit arrival) | 5 |
| `TRIG` of S2 (entry passage) and S4 (exit passage) | 24 |
| `ECHO` of S1 / S2 / S3 / S4 | 0 / 1 / 13 / 14 |
| Entry servo / exit servo | 10 / 11 |

> [!WARNING]
> In this model `ECHO` is wired straight to the board. The ESP32-H2 inputs are
> rated for 3.3 V, and an HC-SR04 powered at 5 V can output up to 5 V on `ECHO`,
> which may damage them. Power the PN532 and the OLED at 3.3 V, and connect all
> the grounds together.

Full diagram, assembly order and checklist: [wiring guide](BLUSA-Component-Tests/CONEXIONES-ESP32-H2.md).
Reasons behind the pin choice: [pin assignment](BLUSA-Component-Tests/PINES-ESP32-H2.md).

## Getting started

### 1. Load the program

1. In Arduino IDE, install **esp32 by Espressif Systems** (3.x) from the Boards
   Manager.
2. Install these libraries with their dependencies: **Adafruit PN532**,
   **Adafruit SH110X** and **Adafruit GFX**.
3. Open [`sistema-completo.ino`](BLUSA-Component-Tests/examples/sistema-completo/sistema-completo.ino).
4. In **Tools**, select the board **ESP32H2 Dev Module** and set
   **USB CDC On Boot: Enabled**.
5. Press **Upload**. The display shows `Welcome` and the free spaces.

The first time it runs, the program registers one sample member. Remove it from
the web page if that card is not yours, or change `FIRST_MEMBER` before
uploading.

### 2. Open the web page

The page needs no installation, server or internet connection.

1. Connect the board to the computer by USB and close the Arduino Serial Monitor:
   only one program can use the port.
2. Download the repository and open
   [`web/index.html`](BLUSA-Component-Tests/web/index.html) in **Chrome or Edge**.
   Safari and Firefox are not supported, and neither are phones.
3. Press **Connect** and choose the board.

| To… | Do this |
| --- | --- |
| Add a member | Type the name, press **Read card**, tap the card and press **Add member** |
| Remove a member | Press **Remove** and then **Confirm removal** |
| Correct the counter | Use the **−** and **+** buttons if cars were moved by hand |

The car park keeps working without the computer as long as the board has power.

## Settings

They are at the top of `sistema-completo.ino`:

| Constant | Value | Meaning |
| --- | ---: | --- |
| `CAPACITY` | 4 | Number of parking spaces |
| `ENTRY_ARRIVAL_CM` | 15 | Distance at which S1 detects a car |
| `EXIT_ARRIVAL_CM` | 7 | Distance at which S3 detects a car |
| `PASSAGE_CM` | 8 | Distance at which S2 and S4 detect a car |
| `ENTRY_ANGLE_CLOSED`, `EXIT_ANGLE_CLOSED` | 0 | Servo angle with the barrier down |
| `ANGLE_OPEN` | 90 | Servo angle with the barrier up |

## Troubleshooting

| Problem | What to check |
| --- | --- |
| `ERROR NFC READER` on the display | PN532 wires and switches in I2C mode. It recovers by itself when it responds again |
| A barrier opens with no car | Something is in front of the arrival sensor, such as a cable. Move it or lower the distance |
| A barrier stays open | The passage sensor has not seen the car. Barriers do not close on a timer: send `c` from the Serial Monitor (115200) |
| The page does not connect | Close the Serial Monitor and any other tab with the page open |
| The board restarts or the NFC reader stops when a barrier moves | The servos share the `3V3` pin with the reader and can make its voltage drop. Try powering them from the `5V` pin |

## Repository structure

| Path | Contents |
| --- | --- |
| [`BLUSA-Component-Tests/examples/sistema-completo`](BLUSA-Component-Tests/examples/sistema-completo) | Program for the complete system |
| [`BLUSA-Component-Tests/web`](BLUSA-Component-Tests/web) | Web page |
| [`BLUSA-Component-Tests/examples`](BLUSA-Component-Tests/examples) | Separate tests for each component |
| [`docs`](docs) | Photos of the build and demo video |
| [`Blusa_report.pdf`](Blusa_report.pdf) | Seminar report |

Some of the component tests were written for the LOLIN S3 (ESP32-S3), the board
used at the start of the project. Each sketch states its board and pins.

## Test status

| Test | Result |
| --- | --- |
| Entry with a member card, passage and closing | Verified on the model |
| Same card used again after leaving | Verified on the model |
| Automatic exit and closing | Verified on the model |
| Counter after each entry and exit | Verified on the model |
| Card not registered, car park full | Verified on the model |
| Adding and removing members | Verified on the model |

## Making of

| Soldering the NFC module | 3D printing the parts |
| :---: | :---: |
| <img src="docs/images/soldering-nfc-module.jpg" alt="Soldering iron next to the red PN532 NFC module with its pin headers" height="420"> | <img src="docs/images/3d-printing-parts.jpg" alt="3D printer making a long white part with a hole at one end" height="420"> |
| Pin headers on the PN532 reader | One of the printed parts of the model |

## Limitations

- **No remote access.** The ESP32-H2 has no Wi-Fi, so the page works over USB, on
  the computer the board is connected to.
- **The counter does not know which space is occupied**, only how many are.
- **Card security is basic.** Members are identified by the card number (UID),
  which can be cloned.

This is a demonstration model. Ultrasonic sensors alone are not enough to
guarantee the safety of people or vehicles at a real barrier.
