# RadioSol418

**RadioSol418** is an independent Flipper Zero Sub-GHz protocol decoder, passive discovery tool, and remote for **418 MHz OOK Lutron RadioRA Classic** wireless lighting systems.

## Decoding & Monitoring

- **Live 418 MHz RX Decode:** Decodes Manchester-framed RadioRA Classic packets with Fletcher checksum validation, grouping repeated transmissions into readable, named events (dimmer levels, ON/OFF status, timed fades/delays, Master keypad presses, Raise/Lower, LED control, Security modes, and Program Lock/Unlock)
- **Live RX Raw:** View every individual frame on 418 MHz, including 3-byte link claims, repeater TDMA relay slots, and 200-chip 32-dimmer repeater status bitmaps
- **Passive Discovery & Live Status:** Passively discover Switches, Master Controls, and Repeaters with live house status tracking, packet counts, and RSSI
- **Sub-GHz Export:** Export captured packets or generate organized .sub remote trees on the SD card

## Remote & Transmit

Where 418 MHz transmission is allowed by your region, RadioSol418 also provides a house-grouped Remote (direct dimmer/switch ON/OFF, 0-100% dim scrubber, timed fade/delay, status spoofing), Master Control keypad commands, Repeater Flash, active House/Switch scanning, and Raw Packet TX.

## Disclaimer

RadioSol418 is an independent project and is not affiliated with Lutron. Lutron and RadioRA are trademarks of Lutron Electronics Co., Inc. Use only on lighting systems you own or are authorized to test.
