# Mesh Detective

A receive-only [MeshCore](https://meshcore.co.uk/) monitor for a bare Flipper Zero. It listens
with the built-in CC1101 radio, so you need no extra hardware. **It never transmits.**

It is set to **EU/UK Narrow**: 869.618 MHz, BW 62.5 kHz, SF8.

## Screenshots
Taken on a Flipper Zero with made-up demo data.

| Start-up | Packets | Nodes |
|---|---|---|
| ![Start-up logo](screenshots/ss5.png) | ![Packets screen](screenshots/ss0.png) | ![Nodes screen](screenshots/ss1.png) |
| **Chat** | **Channels** | **Radio** |
| ![Chat screen](screenshots/ss2.png) | ![Channels screen](screenshots/ss3.png) | ![Radio screen](screenshots/ss4.png) |

## Features
- Live list of received packets with type, hop count and signal strength
- List of nodes heard: companions, repeaters, room servers and sensors
- Public channel and `#` channel messages
- Packet log and optional raw captures on the SD card

## Install
You need [ufbt](https://pypi.org/project/ufbt/) and a Flipper connected over USB, with qFlipper
closed.

    git clone https://github.com/d00binger/mesh-detective.git
    cd mesh-detective
    pip install ufbt
    ufbt launch

Tested on **official firmware 1.5.1** (API 88) and **Momentum 012** (API 87). A plain `ufbt`
builds for official firmware. Momentum 012 reports that build as too new, so for Momentum pick the
matching SDK first:

    ufbt update --hw-target f7 --url https://update.flipperzero.one/builds/firmware/1.4.3/flipper-z-f7-sdk-1.4.3.zip

## Screens
Left/Right switches screens, Up/Down scrolls, Back quits. A short animation plays at the start;
any key skips it.

| Screen | Shows |
|---|---|
| **Packets** | Time, type (`*` = advert with node name), hops, signal in dBm |
| **Nodes** | C companion, R repeater, S room server, s sensor; hops, signal, last heard |
| **Chat** | Channel messages, newest first. OK switches between all channels and each one. `x3` = heard three times |
| **Channels** | Channels being read and their message counts. OK opens one; holding OK removes a `#` channel |
| **Radio** | Counters. OK turns saving of raw captures on or off |

With hops above 0, the signal is that of the last repeater, not of the sender.

## `#` channels
Choose **Add # channel** and type the name without the `#`. The key is derived from the name, so
it must match exactly. Letters become lower case, and `_` becomes `-` because the Flipper
keyboard has no `-`. Hold Back to delete a letter, press Back to cancel. Up to 15 channels are
remembered.

For names the keyboard cannot type, such as ones with umlauts, edit
`SD/apps_data/meshdetective/channels.txt` while the app is closed, one name per line.

Only messages that arrive after a channel was added are shown. Up to 100 messages are kept until
the app closes; when full, the busiest channel loses its oldest one.

## Privacy
Everything received is logged to `SD/apps_data/meshdetective/packets.csv`, **including other
people's channel messages**. Think before you share that file, a capture or a screenshot, and
follow the laws where you live.

## Limits
- Direct messages and private channels are encrypted; only type, hops and signal are shown.
- Advert signatures are not checked, so a node name can be faked.
- SF7 is only counted, not decoded.
- One packet at a time, and a strong signal is needed.

## Development
The decoding code is plain C and can be tested on a computer:

    cc -O2 -I. test/test_decode_sub.c lora.c mesh.c crypto.c -lm -o decode_sub
    ./decode_sub cap_*.sub      # your own raw captures; put '#name' first for a # channel

    cc -O2 -I. test/test_channels.c mesh.c crypto.c -o tc && ./tc
    cc -O2 -I. test/test_detector.c detector.c -lm -o t && ./t
    cc -O2 -I. test/test_chat.c chat.c mesh.c crypto.c -o tm && ./tm
    cc -O2 -I. test/test_splash.c splash.c -lm -o ts && ./ts

| File | Does |
|---|---|
| `meshdetective.c` | Start-up, the receive loop, packet and node lists |
| `radio` | Drives the CC1101 and records pulses |
| `detector` | Finds preambles |
| `lora` | Turns pulses into bytes |
| `mesh`, `crypto` | Read MeshCore packets and decrypt channel messages |
| `chat`, `channels` | Stored messages and the channel list |
| `ui`, `keyboard`, `splash` | Screens, text entry, start-up animation |
| `sdlog` | `packets.csv` and raw captures |

The capture timer loses 1 µs per high/low pair; `lora.c` adds it back. Without that, long
packets fail their CRC.

This app is 100% vibecoded.

## License
[MIT](LICENSE)
