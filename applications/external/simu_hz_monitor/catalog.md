# Simu Remote Reader

A receive-only app for Simu Hz roller-shutter remotes.

It listens at 433.42 MHz and shows which key was pressed, plus the remote id. It does not transmit, so it cannot move a shutter or change a rolling code.

## What you see

- **UP** raises the shutter.
- **DOWN** lowers the shutter.
- **MY** stops a moving shutter, or sends it to the saved favorite position.
- **PROG** is the programming key on the back of the remote.

MY is one radio frame, not two. The motor chooses from its own state:

- Shutter moving: the press stops it.
- Shutter already stopped: a short press runs it to the intermediate position saved earlier.
- To save that position: stop the shutter where you want it, then hold the middle key for about 5 seconds, until the shutter jogs.

Under the command, the app shows the remote id. Those three bytes stay the same for one remote. A second press of the same key, sent immediately by the remote, is hidden.

## Use

1. Open **Apps**, then **Sub-GHz**, then **Simu Remote Reader**.
2. Hold the remote about 30 to 50 cm away, with the antenna out.
3. Press Back to leave.

The screen is 128 by 64, one bit. The remote is drawn in pixel art: up arrow, black My bar, down arrow.

## Frame

Simu Hz, 80-bit new style, on-off keying at 433.42 MHz:

- Symbol time about 640 microseconds.
- Sync mark about 4800 microseconds high, then one low symbol.
- 80 Manchester bits, most significant bit first. A 1 is low then high. A 0 is high then low.
- Bytes are XOR-chained. Plain byte 0 is cipher byte 0. Each later plain byte is the cipher byte XOR the previous cipher byte.
- The high nibble of plain byte 1 is the key. The low nibble is a checksum over the first 7 plain bytes.
- Plain bytes 4, 5 and 6 are the remote id.

The app only checks that checksum so it can ignore noise. It does not store or send the rolling counter.

## License

GPL-3.0-only. See the LICENSE file in the repository.
