# Minka-Aire remote for Flipper Zero

[![Flipper Zero](https://img.shields.io/badge/Flipper%20Zero-app-FF8200)](https://flipper.net/)
[![Firmware: stock | Unleashed](https://img.shields.io/badge/firmware-stock%20%7C%20Unleashed-FF8200)](#firmware)
[![Build](https://github.com/jon-eric/flipperzero-minka-aire/actions/workflows/build.yml/badge.svg)](https://github.com/jon-eric/flipperzero-minka-aire/actions/workflows/build.yml)
[![Latest release](https://img.shields.io/github/v/release/jon-eric/flipperzero-minka-aire)](https://github.com/jon-eric/flipperzero-minka-aire/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-yellow)](LICENSE)

Controls Minka-Aire ceiling fans and their lights from a Flipper Zero.

![The app's main screen](images/main-screen.png)

## Features

- **Lights:** toggle the lower and upper lights, and hold to dim or brighten them.
- **Fan:** off, low, medium and high, and reverse for fans that can do it by remote.
- **Rooms:** up to 16, each with its own name and remote settings.
- **Learning:** copies a room's settings from its original remote.
- **Both kinds of remote:** the older red LED ones, and the newer green LED ones.

## Supported remotes

|                     | Red LED                  | Green LED                                  |
| ------------------- | :----------------------: | :----------------------------------------: |
|                     | <img src="images/red-led-wall-control.png" alt="A red LED wall control" width="150"> | <img src="images/green-led-wall-control.png" alt="A green LED wall control" width="150"> |
| Wall control        | [WC210][wc210]           | [WCS212][wcs212], [WCS213][wcs213]         |
| Matching handheld   | [RC210][rc210]           | [RCS212][rcs212], [RCS213][rcs213]         |
| Often sold as       | "32 bit"                 | "256 bit"                                  |
| Frequency           | 303.875 MHz              | 304.25 MHz                                 |

[wc210]: https://www.minka.com/wc210.html
[rc210]: https://www.minka.com/rc210.html
[wcs212]: https://www.minka.com/wcs212.html
[rcs212]: https://www.minka.com/rcs212.html
[wcs213]: https://www.minka.com/wcs213.html
[rcs213]: https://www.minka.com/rcs213.html

## Firmware

Tested on Unleashed 0.97. Stock firmware only transmits on frequencies allowed in your region. In
the US and Canada, that rules out red LED remotes, but not green ones. The app respects this, and
shows a message instead of transmitting.

## Installing

Download `minka_aire_remote.fap` from the
[latest release](https://github.com/jon-eric/flipperzero-minka-aire/releases/latest), and copy it
to `apps/Sub-GHz` on the Flipper's SD card, for example with qFlipper. The same file works on stock
and Unleashed firmware. Open it from **Apps → Sub-GHz → Minka-Aire Remote**.

## Using it

On the main screen, up and down pick a row, left and right change its value, and OK acts on it:

- **Light:** tap to toggle, hold to dim or brighten.
- **Fan:** set the fan to the speed shown.
- **Room:** add, rename, or delete rooms, set up their remotes, and reverse their fans.

Changing a value never transmits. The fan doesn't report back, so the screen shows what you have
picked, not what the fan is doing.

To change which way a fan turns, open its room and choose **Reverse fan**. This only works if the
fan's own remote has a reverse button.

Rooms are saved on the SD card in `apps_data/minka_aire_remote/rooms.conf`.

### Setting up a room's remote

With a remote that works properly with the fan, open the room, choose **Learn from remote**, and
hold the remote's stop (fan off) button close to the Flipper. This sets the two things below.
Other buttons are ignored, because their signals can be ambiguous.

Without one, set them by hand:

- **Remote LED:** the kind of remote that the fan was made for.
- **Address:** has to match the fan.
  - Red LED: step through the 32 addresses, trying each one, until the fan responds.
  - Green LED: the remote's eight switches as a hexadecimal number, with 1 for on. For example, only
    switches 7 and 8 on is `00000011`, or `03`. On a wall control, the switches are behind the
    faceplate, so turn off the breaker first.

Fans for green LED remotes can also learn a new address. According to the WCS213 manual, you turn
the fan's power off and on, then hold stop for 3 seconds within a minute, before pressing anything
else. The light blinks twice to confirm. Fan off in the app should do the same.

## Troubleshooting

- **The fan doesn't respond:** check that it has power at the wall. Then check the room's Remote LED
  and Address, or set them again with **Learn from remote**.
- **"Can't transmit":** your firmware doesn't allow the remote's frequency in your region. See
  [Firmware](#firmware) above.
- **Learn from remote doesn't hear anything:** hold the remote right next to the Flipper, and keep
  holding stop until the Flipper goes back to the room's page.

## Building

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt), then run these from this
directory:

```
ufbt          # build to dist/
ufbt launch   # install over USB and run
```

The first time, uFBT downloads the SDK for Flipper's official firmware. The app it builds also runs
on Unleashed.

### Tests

The protocol code has no Flipper dependencies, so its tests run on a PC with any C compiler:

```
cc -std=c11 minka_protocol.c tests/test_protocol.c -o test_protocol && ./test_protocol
```

Pass it RAW `.sub` recordings of your own remote to also check that the encoder produces the same
waveforms. `tools/decode_sub.py` prints the button presses in a recording.

## Protocol

On-off keying, with the same frame layout as a Holtek HT12E encoder: a short high sync pulse, then
12 bits, most significant first.

| Part            | Low     | High   |
| --------------- | ------- | ------ |
| Sync            |         | 336 µs |
| `0`             | 336 µs  | 672 µs |
| `1`             | 672 µs  | 336 µs |
| Gap after frame | 11.8 ms |        |

The frame repeats for as long as a button is held. The two kinds of remote divide up the 12 bits
differently:

|               | Red LED             | Green LED         |
| ------------- | ------------------- | ----------------- |
| Address       | First 6 bits        | First 8 bits      |
| Lower light   | `111110`            | `0110`            |
| Upper light   | `110110`            | `1010`            |
| Fan off       | `111101`            | `0101`            |
| Fan low       | `110111`            | `1101`            |
| Fan medium    | `101111`            | `1011`            |
| Fan high      | `011111`            | `0111`            |
| Fan reverse   | `111011`            | `1110`            |
| After release | `111111`, 2-4 times | Nothing           |
| Short tap     | 5-9 frames          | 7 frames or more  |

**Red LED:** every address seen so far starts with `0`, so the app only offers those 32, but it can
learn any. The WC210 has four switches, on the side of the part inside the wall, and the fan's
receiver has four to match. How they map to the address isn't known yet.

In the buttons, `0` means pressed. The upper light pulls two lines low, and one of them is fan low.
If they don't release together, a real remote can send a stray fan low frame. The app never sends
it. The reverse code hasn't been checked against a recording. It comes from
[two](https://community.home-assistant.io/t/esphome-cc1101-success-with-minkaaire-ceiling-fan-303-875-mhz/1012700)
[posts](https://community.home-assistant.io/t/minka-aire-airecontrol-fan-light-remote-control/1027302)
about six-speed remotes, and is the only single line that the other buttons leave unused.

**Green LED:** the address is the eight switches in order, with `0` for on. The codes agree with
[labrfcat](https://github.com/idatum/labrfcat) and
[minka_control](https://github.com/netik/minka_control), which worked them out from a TR110A remote.
Reverse comes from a recording of an RCS212.

## License

[MIT](LICENSE)

This is an independent project, not affiliated with or endorsed by Minka Group.
