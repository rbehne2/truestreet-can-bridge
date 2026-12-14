# True Street CAN Bridge

Open-source firmware that turns a **Waveshare ESP32-S3-RS485-CAN** board into a Bluetooth Low Energy
bridge for an ECU's CAN bus. It listens to the CAN bus and passes the messages to a phone app over
Bluetooth. It is built for the True Street / CellDyno app, but the Bluetooth protocol is simple and
documented ([docs/PROTOCOL.md](docs/PROTOCOL.md)), so you can use it with your own software.

- Listen-only in practice: the board never transmits a CAN message. (It acknowledges frames, which
  every normal CAN node must do so the ECU does not log bus errors.)
- Phone-configurable: CAN speed (1 Mbit/s to 125 kbit/s) and a "scan" mode that reports every
  11-bit CAN ID on the bus, useful for working out what an ECU broadcasts.
- Power-on default: Haltech Elite / Nexus broadcast IDs at 1 Mbit/s.

> **Safety and disclaimer.** You are connecting a device to a vehicle's CAN bus. Do it only if you
> understand what you are doing. Wire it to the same CAN bus as the ECU's other CAN devices (for
> example a dash), never splice into a bus you do not understand, and fuse the power feed. This
> software is provided "as is" with no warranty (see [LICENSE](LICENSE)). Do not look at your phone
> while driving. Any performance testing belongs on a closed course.

## What you need

- Waveshare ESP32-S3-RS485-CAN board
- A 12 V power feed that the board supports (check the Waveshare documentation for the allowed input
  voltage range) and a fuse
- CAN-H and CAN-L wires to the ECU's CAN bus, see [docs/WIRING.md](docs/WIRING.md)
- A USB-C cable and a computer with the Arduino IDE

## Build and upload

1. Install the **Arduino IDE** (arduino.cc).
2. Open **Tools > Board > Boards Manager**, search `esp32`, install **esp32 by Espressif Systems**.
3. Open `firmware/TrueStreetCanBridge/TrueStreetCanBridge.ino`.
4. Choose these settings:
   - Board: **ESP32S3 Dev Module**
   - USB CDC On Boot: **Enabled**
   - Partition Scheme: **Huge APP**
5. Plug the board in over USB and choose its port under **Tools > Port**.
6. If the upload does not start, hold the board's **BOOT** button while plugging in USB, then upload.
7. Click **Upload**. The message "Hard resetting via RTS pin..." at the end is normal.

The board now advertises over Bluetooth as **TrueStreet CAN**.

## CAN pins

The Waveshare board connects its CAN transceiver to **GPIO15 (TX)** and **GPIO16 (RX)**. If you use a
different board, change `CAN_TX_PIN` and `CAN_RX_PIN` at the top of the sketch.

## Supporting another ECU brand

The firmware itself is brand independent: the phone tells it which CAN IDs to forward. A brand needs a
decoder in the phone software (or yours). Use the scan mode to record what an ECU sends.

## Contributing

Pull requests that add documentation, wiring notes for other ECUs, or support for other boards are
welcome. Please do not add copyrighted ECU manufacturer documents to this repository; link to them
instead.

## Trademarks

Haltech, Holley, ECUMaster, AEM, MoTeC, Syvecs, Link, Hondata, OBDLink and other names are trademarks
of their owners. They are used here only to say what the hardware is compatible with. This project is
not affiliated with or endorsed by any of them.
