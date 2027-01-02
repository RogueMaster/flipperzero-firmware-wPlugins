# The Rabalux 550 radio protocol

What is known about the radio link between the Rabalux 550 remote and its lamp. It is unofficial.
Everything was observed with one Rabalux Jocker 76023 lamp, its remote and a Flipper Zero in
December 2026, so other lamps with this remote may behave differently.

## Radio

| Property | Value |
| --- | --- |
| Frequency | 433.92 MHz |
| Modulation | OOK (the Flipper's AM650 preset works) |
| Coding | Princeton (PT2262 / EV1527 type), 24 bits, highest bit first |
| Short pulse (TE) | about 400 µs |
| Security | none: fixed code, no counter, no checksum |

The remote only sends and the lamp only receives. The red light on the remote is an indicator, not
infrared.

## Frame

Each bit is a high and a low pulse, and a sync gap ends the frame:

| Part | High | Low |
| --- | --- | --- |
| Bit 0 | 1 TE | 3 TE |
| Bit 1 | 3 TE | 1 TE |
| Sync | 1 TE | about 30 TE |

A frame takes about 51 ms. The remote repeats it while the button is held.

## Code

```
02 B3 | 01
address (16 bits) | button (8 bits)
```

The address of the remote tested here is `02B3`. Whether all 550 remotes share it is unknown.

The buttons are numbered from `01` to `15` (hexadecimal), row by row from left to right:

| | Left | Middle | Right |
| --- | --- | --- | --- |
| Row 1 | `01` On | `02` Music | `03` Off |
| Row 2 | `04` Dim - | `05` Mode + | `06` Dim + |
| Row 3 | `07` Speed + | `08` Auto | `09` Speed - |
| Row 4 | `0A` Pink | `0B` Mode - | `0C` Purple |
| Row 5 | `0D` Red | `0E` Green | `0F` Dark blue |
| Row 6 | `10` Orange | `11` Light green | `12` Blue |
| Row 7 | `13` White | `14` Yellow | `15` Light blue |

For example, Red is `02B30D`. As a Flipper `.sub` file:

```
Filetype: Flipper SubGhz Key File
Version: 1
Frequency: 433920000
Preset: FuriHalSubGhzPresetOok650Async
Protocol: Princeton
Bit: 24
Key: 00 00 00 00 00 02 B3 0D
TE: 400
```

## Behavior of the lamp

- **The address is ignored.** The lamp also obeyed the invented addresses `1234` and `A5C7`, so
  there is no pairing, and any remote of this type in reach can control it.
- **A long press does nothing extra.** Holding *Dim -* on the original remote dims by one step only.
- **Only On turns the lamp on**, no other button does.
- **On may need a long press.** A short press usually works, but sometimes not after the lamp was
  unused for a while. A longer one worked reliably, and the lamp's instructions say "Long press for
  2 seconds to activate". Perhaps the lamp listens only now and then to save its batteries.
- **The lamp remembers its state.** When turned on, it seems to continue in the last mode, with the
  same speed and brightness. *Mode +* then continues from that mode.
- **There are 5 levels of brightness and 6 of speed.** Both stop at the lowest and the highest level,
  and stay the same when the mode changes. The speed was counted by eye, and changes near both ends
  are hard to see.
- **No hidden functions were found.** All 235 button codes that the remote does not use (`00` and
  `16` to `FF`) were sent with the address `02B3`, once on a solid color and once in the rotating
  rainbow mode. None of them had a visible effect.
- Presses of the original remote were 0.4 to 1.5 seconds long. The app sends On for 2.5 seconds and
  the other buttons for 0.5 seconds, about ten frames, or 4 frames if the next press is waiting.
- **A signal needs at least 2 frames and a pause after it.** Tested with 6 quick presses of *Mode +* in
  each run, the first two rows nearby and across a room, the others only nearby:

  | Frames | Pause | Runs in which all 6 arrived |
  | --- | --- | --- |
  | 4 | 300 ms | 9 of 9 |
  | 2 | 300 ms | 8 of 8 |
  | 2 | 500 ms | 2 of 2 |
  | 1 | 500 ms | 1 of 2 |
  | 4 | 200 ms | 1 of 2 |
  | 4 | 100 ms | 0 of 2 |
  | 4 | 50 ms or none | 0 of 2 |

  So 4 frames (0.2 seconds) and a pause of 300 ms are a good choice. The pause
  is presumably needed between different buttons too.

## Modes

*Mode +* steps through 19 modes and then starts again. *Mode -* goes the other way. The lamp's
instructions do not name the modes, so these are only descriptions of what was seen:

| Mode | Look |
| --- | --- |
| 1 | Red |
| 2 | Green |
| 3 | Dark blue |
| 4 | Orange |
| 5 | Light green |
| 6 | Blue |
| 7 | White |
| 8 | Yellow |
| 9 | Light blue |
| 10 | Pink |
| 11 | Purple |
| 12 | Full rainbow, rotating |
| 13 | 4 to 5 stroboscopic lines, rotating, in two colors that slowly change |
| 14 | Two rainbows with a dark stripe, rotating |
| 15 | Fast stroboscopic striped star, slowly rotating |
| 16 | One color, slowly blending into other random colors |
| 17 | One color, switching to other colors without blending |
| 18 | One color, replaced by the next one line by line, clockwise |
| 19 | White lines, a random mix of rotating, still and blinking |

- **The solid colors follow the button codes**: Red `0D` to Light blue `15`, then Pink `0A` and
  Purple `0C`.
- **A color button selects the mode with that color**, so *Mode +* and *Mode -* continue from there.
- **From Auto**, *Mode +* starts at mode 1 and *Mode -* at mode 19.
- **Auto** starts with the rotating rainbow and then changes modes at irregular intervals. Moving
  modes usually stay longer than solid colors, which last only a few seconds.

## Possibly compatible lamps (unconfirmed)

These lamps are sold with a remote that has the same 21 buttons in the same places. None of them was
tested, and the same look does not mean the same signal: some are advertised with an **infrared**
remote, which this app cannot replace.

| Lamp | Remote, according to sellers |
| --- | --- |
| [Trade One 30825](https://tradeone.jp/infomovie_20240228_1/) 3D Hexagon RGB Mirror Light | not stated |
| [Biogenik Infinity Mirror Light](https://www.ebgames.ca/shop/789946-biogenik-infinity-mirror-light-105107) | infrared |
| [KF-LT0801A](https://ledlights.io/products/rgb-3d-hexagonal-mirror-tunnel-light-led-desktop-ambient-lamp-compute-game-music-rhythm-sync-pickup-lights-room-decoration-1), also sold as Kafullee | infrared, 38 kHz |

## Open questions

- Do other 550 remotes use the same address?
- Do other lamps with this remote ignore the address too?
- After how long does the lamp need the long press of On?
