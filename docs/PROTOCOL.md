# Bluetooth protocol (version 2)

The adapter is a Bluetooth Low Energy peripheral named `TrueStreet CAN` that advertises one service.

| | UUID |
|---|---|
| Service | `7a0c1f10-5b3e-4d6a-9c11-0e5a7b2d4c01` |
| DATA characteristic (notify) | `7a0c1f11-5b3e-4d6a-9c11-0e5a7b2d4c01` |
| CONFIG characteristic (write, with response) | `7a0c1f12-5b3e-4d6a-9c11-0e5a7b2d4c01` |

## DATA: notifications

Each notification contains 1 or 2 **records** of 10 bytes:

```
byte 0-1   CAN ID, big endian (11-bit IDs only)
byte 2-9   the 8 data bytes of the CAN frame (zero padded if the frame was shorter)
```

Record ID `0x0001` is a **heartbeat** from the adapter, sent about twice a second:

```
data[0]  1 if CAN frames were heard in the last second, else 0
data[1]  CAN speed code (see 01 below)
data[2]  number of 29-bit (extended) frames heard in the last second, maximum 255
data[3]  1 if scan mode is on
```

Extended 29-bit frames are counted but not forwarded.

## CONFIG: commands

Write one command per write, with response. Defaults at power-on: Haltech ID list, 1 Mbit/s.

| Bytes | Meaning |
|---|---|
| `01 cc` | CAN speed: 0 = 1 Mbit/s, 1 = 800 kbit/s, 2 = 500 kbit/s, 3 = 250 kbit/s, 4 = 125 kbit/s |
| `02` | Clear the forward list and turn scan mode off |
| `03 hi lo t` | Forward CAN ID `hi:lo`, at most once every `t * 10` milliseconds (up to 64 IDs) |
| `04` | Scan mode: forward every 11-bit ID, each at most 4 times a second |
| `05` | Reset to the Haltech list at 1 Mbit/s |

Example, 500 kbit/s and forward ID 0x201 every 20 ms: write `02`, then `01 02`, then `03 02 01 02`.

Note that the CONFIG characteristic is not password protected: anyone in Bluetooth range can change
what the adapter forwards. It can never transmit onto the CAN bus.

## Haltech defaults

The power-on list covers the Haltech Elite / Nexus "Broadcast CAN Protocol" IDs 0x360, 0x362, 0x370,
0x372, 0x3E0, 0x470 and 0x471. Get the protocol document from Haltech.
