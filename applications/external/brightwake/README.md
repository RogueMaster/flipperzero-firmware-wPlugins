# Brightwake for Flipper Zero

A 3D space trading and combat game for the Flipper Zero: 64 star systems, markets, contracts, bounties, mining, docking, upgrades and three ships, on a 128x64 one-colour screen.

It is a single-player, cut-down version of [Brightwake](https://brightwake.duskengineering.services), a browser space game by Dusk Engineering, and shares its systems, prices and contracts. Online play and planet landings are not in this version.

![Title](screenshots/1_title.png)
![A fight](screenshots/2_fight.png)
![Close under a station](screenshots/3_station.png)
![Star map](screenshots/4_map.png)
![A raider in front of a ringed planet](screenshots/5_raider.png)

## Install

Build it yourself with [uFBT](https://github.com/flipperdevices/flipperzero-ufbt):

```
pip install ufbt
ufbt            # builds dist/brightwake.fap
ufbt launch     # installs to /ext/apps/Games and runs it on a connected Flipper
```

## Controls

| Button | In flight |
|---|---|
| D-pad | steer (Up lowers the nose; a setting swaps it) |
| OK | fire |
| Back + Up / Down | throttle |
| Back + OK | next target |
| Back + Right | missile |
| Back + Left | jump |
| Back | pause menu: jump, map, docking computer, contracts, pilot, settings, help, save and leave |

To dock, fly to the lit bay, slow to under 50 and go straight in.

The save is `/ext/apps_data/brightwake/save.bin`, with settings in `settings.bin` beside it.

## How it is built

Everything but the shell is plain C with no Flipper dependencies, so it runs and is tested on a computer.

- `galaxy.c`: the rules: systems, prices, news, contracts, routes, the yard, ranks and saves. Places, prices and contracts match the browser game and are tested against it.
- `flight.c`: flying, guns, missiles, asteroids, jumps, docking and the docking computer. It runs on elapsed time, so the frame rate does not change the flight.
- `traffic.c`: raiders, reavers, haulers and wardens, the law, bounties and loot.
- `screens.c`: what every page says and does. `ui.c` draws them in the Flipper's fonts.
- `view.c`: the 3D picture. Small models with hidden faces skipped, the rest sorted far to near and filled with a 4x4 dither by how they face the sun. Also the star map and the shipyard.
- `brightwake.c`: the Flipper shell: the main loop, input, sound, vibration and saves. Pictures are made in the app's own thread, and the draw callback only copies the finished one.
- `bot.h`: an autopilot that plays with the real buttons, for tests and timing builds only.
- `models.h` comes from `tools/gen_models.py`. `galaxy_data.h` and `test_vectors.h` come from `tools/gen_galaxy.mjs`, which reads the browser game's source and is here for reference: that source is not in this repository.

Checks and tools:

```
./test.sh                  # all the tests, with the address and undefined-behaviour sanitizers
tools/timing.sh 30         # a timing build flies a tour on a connected Flipper and prints its log
python3 tools/screen.py shot.png   # capture the Flipper's screen over USB (needs pyserial)
```

After regenerating a header, run `ufbt format` so `ufbt lint` stays clean. `tools/preview.sh` needs a host build of the Flipper's canvas, which is not included.

## Licence

MIT, see [LICENSE](LICENSE).
