A receive-only **MeshCore** monitor for a bare Flipper Zero. It listens with the built-in radio, so no extra hardware is needed. **It never transmits.**

It is set to **EU/UK Narrow**: 869.618 MHz, BW 62.5 kHz, SF8.

## Features
- Live list of received packets with type, hop count and signal strength
- List of nodes heard: companions, repeaters, room servers and sensors
- Public channel and hashtag channel messages
- Packet log and optional raw captures on the SD card

## Controls
- **Left/Right**: switch screens
- **Up/Down**: scroll
- **OK**: open a channel, switch chat view, or turn saving of raw captures on or off
- **Back**: quit

## Privacy
Everything received is logged to the SD card, **including other people's channel messages**. Think before you share logs or screenshots, and follow the laws where you live.

## Limits
- Direct messages and private channels are encrypted
- Node names can be faked, as signatures are not checked
- SF7 is only counted, not decoded
- A strong signal is needed
