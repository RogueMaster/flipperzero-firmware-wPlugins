# RadioSol418

**RadioSol418** is an independent Flipper Zero Sub-GHz protocol decoder, passive discovery tool, and (where permitted by region) remote for **418 MHz OOK Lutron RadioRA Classic** wireless lighting systems.

- **Source repository:** https://github.com/jmaxxz/RadioSol418
- **License:** GNU AGPL-3.0-only
- **Category:** Sub-GHz

## Decoding & Monitoring Features

- **Live 418 MHz RX Decode:** Decodes Manchester-framed RadioRA Classic packets with checksum verification, grouping repeated transmissions and repeater relays into readable, named events (dimmer levels, ON/OFF status, timed fades/delays, Master keypad presses, Raise/Lower, LED control, Security modes, and Program Lock/Unlock)
- **Live RX Raw:** Inspect every individual frame on the air, including 3-byte link claims (`0x09`/`0x29`), repeater TDMA relay slots, and 200-chip 32-dimmer repeater status bitmaps (`0x79`)
- **Passive Discovery & Live House Details:** Passively discover active Switches, Master Controls, and Repeaters without transmitting, with live per-house packet counts, RSSI, and ON/OFF state tracking
- **`.sub` Export:** Save decoded captures or export organized `.sub` remote trees to the SD card

## Transmit & Remote Features

Where 418 MHz transmission is permitted by your region, RadioSol418 also includes a house-grouped Remote for direct dimmer/switch control (`0-100%` dim scrubber, timed fade/delay, status spoofing), Master Control keypad commands, Repeater Flash, active House/Switch scanning, and Raw Packet TX.
