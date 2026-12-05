# Simu Remote Reader

A receive-only [Flipper Zero](https://flipper.net/) app for **Simu Hz** roller-shutter remotes.

It listens at 433.42 MHz and shows which key was pressed, plus the remote id. It does not transmit, so it cannot move a shutter or change a rolling code.

The screen is 128×64, one bit. The remote is drawn in pixel art: up arrow, black My bar, down arrow.

![Simu Remote Reader waiting for a key](screenshots/ss0.png)

## What you see

| On screen | Radio command | What the motor does |
| --- | --- | --- |
| `UP` | nibble `0x2` | Raises the shutter |
| `DOWN` | nibble `0x4` | Lowers the shutter |
| `MY` | nibble `0x1` | Stops a moving shutter, or goes to the saved favorite position |
| `PROG` | nibble `0x8` | Programming key, on the back of the remote |

`MY` is one frame, not two. The motor chooses from its own state:

- Shutter moving: the press stops it.
- Shutter already stopped: a short press runs it to the intermediate position saved earlier.
- To save that position: stop the shutter where you want it, then hold the middle key for about 5 seconds, until the shutter jogs.

That behavior is in the Simu Hz 1-channel transmitter guide and in the Simu roller-shutter catalog (“press STOP to move the shutter to the saved favorite position”).

Under the command, the app shows the remote id, three bytes that stay the same for one remote (for example `1A2B3C`). A second press of the same key, sent immediately by the remote, is hidden.

## Install

Built for official firmware **1.5.1** (API **88.2**). Another firmware build will refuse the file.

1. Copy `dist/simu_hz_monitor.fap` to `apps/Sub-GHz/` on the Flipper SD card (qFlipper, or the mobile app).
2. On the Flipper: **Apps → Sub-GHz → Simu Remote Reader**.
3. Hold the remote about 30–50 cm away, antenna out.
4. Press Back to leave.

## Build

Requires [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and a matching official SDK.

```sh
pip install ufbt
ufbt update --channel=release
ufbt
```

The package is written to `dist/simu_hz_monitor.fap`. `ufbt launch` installs it on a Flipper plugged in over USB.

## Frame

Simu Hz, 80-bit “new style”, OOK at **433.42 MHz**:

- Symbol time about 640 µs.
- Sync mark about 4800 µs high, then one low symbol.
- 80 Manchester bits, MSB first. A 1 is low-then-high. A 0 is high-then-low.
- Bytes are XOR-chained. Plain byte 0 is cipher byte 0. Each later plain byte is `cipher[i] XOR cipher[i - 1]`.
- The high nibble of plain byte 1 is the key. The low nibble is a checksum over the first 7 plain bytes.
- Plain bytes 4, 5 and 6 are the remote id.

The app only checks that checksum so it can ignore noise. It does not store or send the rolling counter.

## Layout

```
application.fam        app manifest (name, category, icon)
simu_hz_monitor.c       radio, decoder, 128×64 pixel-art screen
simu_hz_monitor.png     10×10 menu icon
dist/                   built .fap
```

## License

GPL-3.0-only. See [LICENSE](LICENSE).
