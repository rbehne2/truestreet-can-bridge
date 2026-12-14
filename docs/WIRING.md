# Wiring

The adapter has three connections: power, CAN-H and CAN-L (plus ground).

| Adapter | Connect to |
|---|---|
| Power input (see the Waveshare documentation for the supported voltage range) | Switched 12 V (ignition on), **through a fuse** |
| GND | Chassis / ECU ground |
| CAN-H | The ECU bus CAN-H wire |
| CAN-L | The ECU bus CAN-L wire |

## Rules of thumb

- Join the same CAN bus the ECU's other devices use (for example the dash connector or the ECU's CAN
  plug). Take the pin-out from the ECU maker's wiring manual for your exact ECU.
- A CAN bus is terminated with a 120 ohm resistor at **each of its two ends**. The Waveshare board has
  a termination jumper. Leave it **off** unless the adapter is physically at one end of the bus and the
  bus is missing a terminator there. If in doubt, leave it off.
- Keep the stub wires short and twist CAN-H and CAN-L together.
- The CAN speed on the ECU and in the app must match. Many ECUs default to 1 Mbit/s, but some use
  500 kbit/s, and several let the tuner change it.
- Power the board only with the ignition on so it does not drain the battery.

## Checking it works

Open the Arduino Serial Monitor at 115200 baud. Then in the app:

- "CAN heard: yes" means frames are arriving.
- "CAN heard: no" means check power, CAN-H / CAN-L (swapped wires are a common mistake), ground,
  the CAN speed setting and that the ECU is switched on.
