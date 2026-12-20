# DOOM for Flipper Zero

The real Doom engine on a stock Flipper Zero: all nine maps of Knee-Deep in the
Dead, in shades of gray on the 1-bit LCD, with the original sound effects and
music from the piezo speaker. It is an ordinary app (FAP) for the official
firmware, no custom firmware needed.

![E1M7, demo3: the LCD as the eye sees it, rendered by the simulator](docs/media/demo3.gif)

*Doom's own demo3 recording (E1M7) through this port, rendered by the PC
simulator the way the Flipper's screen looks to the eye (screen grabs from
qFlipper show single subframes, which look like noise). It uses one unit's
calibration (8 levels, gamma 0.8, 75 Hz). Flipper screens differ from unit to
unit, so on yours the grays can look lighter, darker or less even than here.*

## What it does

- **The actual engine.** [Doom8088](https://github.com/FrenkelS/Doom8088) (a
  16-bit DOS port of GBADoom/PrBoom), not a raycaster look-alike: BSP renderer,
  monsters, doors and lifts, all of E1's maps and secrets, five skill levels.
- **Gray on a 1-bit LCD.** The screen flashes up to 64 subframes per gray cycle
  (3 to 64 levels, your pick) in step with the LCD controller's own frame rate
  (75 Hz); a calibration screen finds that rate and the gamma for your unit. The
  subframes are built with the Cortex-M4's SIMD compares and sent by DMA, so the
  display leaves the CPU to the game. The image is dithered with outlines
  taken from the renderer, so walls and monsters stay readable at 128x64. How
  it works: [docs/grayscale.md](docs/grayscale.md), free for anyone to reuse.
- **Sound and music.** Doom's digitized effects through 8-bit PWM + DMA on the
  speaker; the music is Bobby Prince's MUS tracks rendered with the DMX OPL
  instrument bank and streamed from the SD card.
- **Doom's menu, in the engine.** New Game (level, skill), Load and Save Game,
  Options (messages, always run, volume, screen calibration), Read This!, Quit
  with Doom's quit messages, over Doom's demos playing live behind it. The text
  is drawn in a readable outlined font, and so are the game's messages.
- **Saved games.** Eight slots in `apps_data/flipper_doom/save.bin`, as in the
  GBA port: a save keeps the level, skill, weapons, ammo, health and armor, and
  loading starts that level with them.

## How it fits

A Flipper app runs from RAM, and Doom does not fit in what is left of it. So:

- **The engine runs from flash.** The 104 KB gap between the firmware and the
  radio stack is unused on stock firmware. The app writes the engine image there
  once (with Bluetooth off) and calls into it; the engine's globals are reached
  through its GOT in register r9, the firmware only through a function table.
- **The level lives on the SD card.** About 80 KB of heap is left for Doom's
  zone. Segs, nodes, line and sector data, the WAD directory, sprites and walls
  are read through a demand pager (512-byte pages, filling whatever zone memory
  the level leaves free), and the data structures were shrunk (a 2-byte line, an
  8-byte side, a 36-byte sector, static map things in a 64-byte form...).
- **Your WAD, converted on the Flipper.** At the first start the app turns
  your `doom1.wad` into `FZDOOM.WAD` (`port/conv`, a plugin loaded only for
  this): Doom8088's compact maps (as [jWadUtil](https://github.com/FrenkelS/jWadUtil)
  makes them), wall textures pre-composed at the screen's resolution, sprites at
  half size, each sector's line list, sound origin and blockmap cells, BSP nodes
  in 16 bytes, the sounds at 11 kHz, the light table and the menu graphics. The
  app itself holds none of id's data.

The full story with measurements, including what did not work, is in
[docs/PLAN.md](docs/PLAN.md).

## Performance

Measured on the device; it depends on the map: the bigger it is, the less memory is left for the page
cache and the more the SD card is read.

| | fps |
|---|---|
| E1M1, E1M8 | 20-30 |
| E1M2, E1M4, E1M5, E1M7 | 10-20 |
| E1M3, E1M6, E1M9 in fights | 4-10 |

On Ultra-Violence and Nightmare E1M6 does not fit in memory (more monsters).

## Roadmap

- [x] Doom8088 engine running from the internal flash gap, installed by the app
- [x] All nine maps of episode 1 fit in memory (demand paging from the SD card)
- [x] Gray levels on the 1-bit LCD with per-device calibration
- [x] Renderer-aware dithering: geometry edges, sprite outlines and halos
- [x] Original sound effects and music
- [x] Doom's menu in the engine, over the live demos
- [x] Level transitions and deaths without losing speed
- [x] Short button presses never lost on slow frames
- [ ] Faster big maps (E1M3, E1M6, E1M9): precomputed line-of-sight data instead of reading the map from the SD card
- [x] A cheaper gray display (SIMD subframe building, LCD transfer by DMA)
- [x] Saved games (level, skill and inventory, as in the GBA port)
- [ ] E1M6 on Ultra-Violence and Nightmare (does not fit in memory yet)
- [ ] Other firmware versions: find a free flash area instead of a fixed address
- [ ] A release build that takes the menu graphics from the player's own WAD
- [ ] Automap
- [ ] Saving in the middle of a level

## Install

You need a Flipper Zero on the official firmware **1.5.1** (or 1.5.1-rc) and your own Doom
1.9 IWAD (the shareware `doom1.wad` works).

**Only firmware 1.5.1 and 1.5.1-rc are supported.** The engine is written to a
fixed flash address, `0x080BD000`, just past the end of their code (both end at
`0x080BC4xx`). Another build
may end higher, and writing there would destroy it, so the app refuses to
install on any other version. If you know that your firmware ends below
`0x080BD000` (see its `.map` file), you can override the check by creating the
file `apps_data/flipper_doom/allow_any_firmware` on the SD card, at your own
risk. Better ways to find a free area (or a list of safe firmware versions)
are welcome as contributions.

1. Build (below) or take a release, then copy to the SD card:
   - `real_doom_full.fap` to `apps/Games/`
   - your `doom1.wad` (or `doom.wad`) to `apps_data/flipper_doom/`
   - optionally the music `D_*.PCM` to `apps_data/flipper_doom/music/`
2. Turn Bluetooth off, start Games > DOOM. The first start makes
   `FZDOOM.WAD` from your WAD (a progress bar; `convert.txt` says how long it
   took), then installs the engine into flash. Bluetooth can go back on after.
3. Calibrate the screen when asked (it remembers).

Controls: Up/Down walk, Left/Right turn, OK fires, Back uses (doors, switches).
Press Back twice quickly for the save menu, hold Back for the main menu (in the main
menu, to quit). In the menus OK picks and Back goes back.

Do not connect qFlipper or the CLI while playing: the game uses nearly all the
memory and the extra load can crash the Flipper.

### DOOM RAM: nothing written to flash

A second app, `real_doom.fap`, runs the game from RAM alone, on any firmware
that runs the app (built for 1.5.1): the engine is read from the SD card into the
heap at every start. To fit, it is the game alone: E1M1 at once, no menu,
intermission or music, sound effects only if the memory allows. Details and
measurements: [docs/ramonly.md](docs/ramonly.md).

1. Copy `real_doom.fap` to `apps/Games/` and your `doom1.wad` (or `doom.wad`) to
   `apps_data/flipper_doom/`.
2. Start Games > DOOM RAM. The first start makes `FZDOOM.WAD` from your WAD on
   the Flipper (a plugin with a progress bar, let go before the game).
3. With Bluetooth on, it asks to turn it off for the game (a phone app's
   session takes the memory the game needs); it comes back on when you quit.

Close qFlipper and the CLI before starting it (an open USB session takes
~8 KB). Hold Back to quit; press Back twice for the screenshot mode (a still
black-and-white dither instead of the flashing grays, for qFlipper's
screenshots). The first start asks to tune the screen (as the full app does,
`display.conf`, shared with it); then the start screen shows the controls: OK
plays, Left tunes the screen again, Back leaves. The volumes are the full
app's (`sound.conf`).

## Build

```sh
pip install ufbt pyelftools
./build.sh   # with wad/doom1.wad there, it also makes wad/FZDOOM.WAD on the PC
```

The build needs no WAD. GitHub Actions builds `real_doom_full.fap` on every push
(`.github/workflows/build.yml`, the build's artifact).

DOOM RAM: `bash port/flipper/build_blob_ram.sh` (the engine image,
`fap_ram/files/engine_ram.bin`), `python port/flipper/fap_ram/gen.py`, then
`ufbt` in `port/flipper/fap_ram`; CI builds it too, as its own artifact.

Releases: Actions > release > Run workflow, with a version such as `1.2.0`
(`.github/workflows/release.yml`). It cuts the branch `release/1.2.0` from
`main`, builds both apps from it and makes the GitHub release `v1.2.0` at that
commit with `real_doom_full-v1.2.0.fap` and `real_doom-v1.2.0.fap` (no WAD: the
player brings `doom1.wad`). It refuses a version whose branch or tag exists.

The converter runs on a PC too (`port/conv/host`), and `port/tools/convcmp.py`
compares its output with the older Python tools (`fztex.py` on jWadUtil's WAD)
lump by lump; `host/track.h` measures its heap, which the Flipper limits to
about 80 KB.

Optional parts:

- **Music:** build [libADLMIDI](https://github.com/Wohlstand/libADLMIDI) (in
  WSL here) and run `python port/tools/mkmusic.py wad/doom1.wad wad/music`.
- **Video like the one above:** in WSL, `port/sim/build.sh` with
  `EXTRA=-DSIGHT_MEMO_TICS=0` (the demo must play back in sync), then
  `FZ_NOHUD=1 FZ_PERIOD=8 FZ_GAMMA=0.8 FZ_DUMP1=demo.bin ./fzsim -nosound -timedemo demo3`
  (your calibration) and `python port/tools/lcdvideo.py demo.bin 8 out.mp4`.

The simulator (`port/sim`, 32-bit Linux build) runs the same engine with the
same memory limits (`FZ_ZONE_KB`), counts SD reads and was used to find most
of the problems before they reached the Flipper.

## Layout

| | |
|---|---|
| `port/engine` | Doom8088 with the Flipper changes (marked `flipper-doom`) |
| `port/platform` | video back end, dithering, HUD |
| `port/flipper` | the engine image (linker script, API) and the app (`fap/`); the RAM build (`fap_ram/`, `build_blob_ram.sh`) |
| `port/sim` | the PC simulator |
| `port/conv` | the WAD converter, run on the Flipper and on a PC |
| `port/tools` | the older Python WAD tools (the converter's reference), music, analysis |
| `tools` | experiments run on the device (flash access, SD speed, gray levels) |

## Credits

- id Software, for Doom and for releasing its source.
- Frenkel Smeijers, for [Doom8088](https://github.com/FrenkelS/Doom8088) and
  [jWadUtil](https://github.com/FrenkelS/jWadUtil), and the GBADoom and PrBoom
  authors before him.
- Vitaly Novichkov, for [libADLMIDI](https://github.com/Wohlstand/libADLMIDI).
- The idea of gray levels by flashing frames on an ST7567 comes from zephray's
  work on monochrome LCDs.
- apfxtech, for the subframes sent to the LCD by DMA and FixedMul as one SMULL
  (their [fork](https://github.com/apfxtech/flipper-doom)).
- rdefeo, for the SIMD subframe build of [second](https://github.com/rdefeo/second)
  (Second Reality on the Flipper), used here for the subframes.

## License

Copyright (C) 2026 HedgDifuse. This is the original repository of this port.

GPL-2.0-or-later, as Doom8088 (see [LICENSE](LICENSE)). The files written for
this port carry the notice above; in the files that come from Doom8088 the
changes made for this port are marked `flipper-doom`, and their original
copyright notices are kept. Forks and redistributions must keep these notices
(GPL-2.0, sections 1 and 2). Doom's game data is not part of
this repository: bring your own IWAD.

The gray-level technique, as described in [docs/grayscale.md](docs/grayscale.md),
is dedicated to the public domain (CC0): use it in any project.
