# Rabalux 550

[![Build](https://github.com/orbman7/rabalux-550/actions/workflows/build.yml/badge.svg)](https://github.com/orbman7/rabalux-550/actions/workflows/build.yml)

An unofficial **Flipper Zero** app that replaces the **Rabalux 550** remote, which comes with
the Rabalux Jocker 76023 lamp. It uses the Flipper's internal radio (433.92 MHz) and
needs no extra hardware, pairing or setup.

<img src="screenshots/ss0.png" width="128" alt="The remote">
<img src="screenshots/ss1.png" width="128" alt="Sending a button">

- Has all **21 buttons**, in the same places as on the original remote.
- Remembers the last selected button.
- Shows the estimated mode, brightness or speed, for example `Dim + 3/5?`.

The radio protocol is described in [docs/protocol.md](docs/protocol.md).

Tested with one Jocker 76023 and Unleashed firmware. Other lamps with the 550 remote will
probably work too; reports are welcome.

## Usage

Copy the `.fap` file from [Releases](https://github.com/orbman7/rabalux-550/releases) (for the
official firmware and Unleashed) to `apps/Sub-GHz/` on the SD card. For other firmware,
[build it yourself](#build-and-test).

Hold the Flipper upright, with the screen above the buttons.

| Control | Action |
| --- | --- |
| Arrows | Select a button |
| OK | Send it once; holding does nothing more. Quick presses are sent one after another, about two per second |
| Back | Open the menu; from there, close the app |

The estimate is counted from the buttons sent by the app, because the lamp never answers. The mode is
known after a color, or after Auto and then M+ or M-. Brightness and speed are known after reaching
their lowest or highest level. Another remote or a lost signal makes it wrong until then.

The lamp reacts to any remote of this type, so the app also controls other such lamps in reach.

## Build and test

Needs [ufbt](https://github.com/flipperdevices/flipperzero-ufbt) with the SDK that matches your
firmware's API version. Releases use the official SDK 1.5.1 (API 88.2).

```bash
ufbt          # build into dist/
ufbt launch   # build, install and start

# test on a PC
gcc -std=c11 -Wall -Wextra -Werror -O1 -I. -o /tmp/test_proto \
    rabalux_proto.c tests/test_proto.c && /tmp/test_proto
gcc -std=c11 -Wall -Wextra -Werror -O1 -I. -o /tmp/test_state \
    rabalux_proto.c rabalux_state.c tests/test_state.c && /tmp/test_state
```

## License

MIT, see [LICENSE](LICENSE). Rabalux is a trademark of its owner; this project is not affiliated
with it.
