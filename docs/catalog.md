# Real DOOM

The real Doom engine (a port of Doom8088) on the Flipper Zero, run from RAM: E1M1 of the shareware episode, in grays on the 1-bit screen.

## You need your own doom1.wad

The app comes with **no game data**. Put your own **doom1.wad** (the shareware Doom 1.9 IWAD; **doom.wad** works too) in **apps_data/flipper_doom/** on the SD card. On the first start the app converts it on the Flipper into its own **FZDOOM.WAD** (about a minute, with a progress bar). Without it, the app says where to put it.

## Before you start

- Close qFlipper and the mobile app's connection: the game needs nearly all the memory.
- With Bluetooth on, the app asks to turn it off for the game; it comes back on when you quit.
- The first start asks you to tune the screen (four short steps, each says what to look for).
- Then the start screen shows the controls: **OK** plays, **Left** tunes the screen again, **Back** leaves.

## Controls

- **Up / Down**: walk
- **Left / Right**: turn
- **OK**: fire
- **Back**: use (doors, switches)
- **Hold Back**: quit
- **Back twice**: screenshot mode on or off (black and white, no flashing grays: for qFlipper's screenshots)

## What it is

- E1M1 at once, no menu, intermission or music; sound effects when the memory allows.
- The grays come from flashing the screen's pixels: the picture may shimmer slightly.
- About 8-11 frames a second; the SD card's speed matters.

Source code, the full DOOM app (engine in flash, the whole episode) and how it works: [github.com/HedgDifuse/flipper-doom](https://github.com/HedgDifuse/flipper-doom)
