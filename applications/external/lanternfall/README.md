# Duskwick for Flipper Zero

A lantern-lit action RPG for the Flipper Zero: a procedural island of five countries joined by roads, six dungeons with a boss in each, a story with choices and three endings, fishing, crafting and pets, a full day and night with lantern light, storms, auto-attack and an idle mode that plays on by itself.

It is a single-player demake of [Duskwick](https://duskwick.duskengineering.services), a browser pixel-art MMORPG by Dusk Engineering, and shares its village names and townsfolk.

Both games were called Lanternfall until this version. The app id, the file names and the save folder still are, so updates and saves carry over.

![Title](screenshots/1_title.png)
![Fighting the Bone Warden](screenshots/3_boss.png)
![Talking to Elder Maren](screenshots/4_story.png)
![Night in a village](screenshots/2_night_village.png)

## Install

Build it yourself with [uFBT](https://github.com/flipperdevices/flipperzero-ufbt):

```
pip install ufbt
ufbt            # builds dist/lanternfall.fap
ufbt launch     # installs to /ext/apps/Games and runs it on a connected Flipper
```

## Controls

| Button | In play |
|---|---|
| D-pad | walk (hold to keep walking) |
| OK | attack, talk, trade, read a notice board, drink at a well, use a workbench, chop, mine, pick, fish |
| Walk into it | enter a dungeon, open a chest or the gate |
| Hold OK | eat bread |
| Back | pause menu: Resume, Go idle, Bag, Hero, Journal, Map, Settings, Save & quit |
| Hold Back | save and quit |

Settings: auto-attack, idle range (Near or Roam), sound, vibration, LED, backlight, screen shake, lightning flash, weather, story pointer. A Controls page is in Settings too. The save is `/ext/apps_data/lanternfall/save.bin` and settings are in `settings.bin` beside it. A save made by 1.0 opens in 1.1.

## How it is built

The game logic has no Flipper dependencies, so it runs and is tested on a computer. `game.h` describes all of it.

- `world.c`: the island and its dungeons, a pure function of the seed: terrain, regions, roads and bridges, villages, dungeon rooms.
- `game.c`: movement, combat, creatures, bosses, dungeons, gathering, fishing, pets.
- `idle.c`: auto-attack and idle, with a breadth-first path search over a small cache of nearby ground.
- `menu.c`: menus, shop, workbench, notice board, settings and saves.
- `tale.c`: the story, read a passage at a time from `assets/tales.bin` on the SD card so it takes no memory. `tales.txt` is the source and `tools/gen_tales.py` compiles and checks it.
- `render.c`: draws the 128x64 1-bit frame (tiles, props, actors, particles, rain, lantern light with a dithered night pass, HUD, title, map).
- `ui.c`: menus and dialogue in Flipper fonts.
- `lanternfall.c`: the Flipper shell. 20 fps loop, input, sound, vibration and LED, saves. The frame is drawn as runs of black pixels from a snapshot, because `canvas_draw_xbm` costs about 28 ms a frame on the device.
- `sprites.txt`: all the art as ASCII, turned into `sprites.h` by `tools/gen_sprites.py`.

Checks and tools:

```
./test.sh                           # all the tests, with the address and undefined-behaviour sanitizers
tools/preview.sh /tmp/prev          # every kind of screen as PNGs
cc -O2 -I. tools/worldmap.c world.c -o /tmp/lfmap && /tmp/lfmap 1234 | python3 tools/worldmap.py /tmp/map.png   # a colour map of an island
python3 tools/screen.py shot.png    # capture the Flipper's screen over USB (needs pyserial)
```

After regenerating `sprites.h`, run `ufbt format` so `ufbt lint` stays clean.

## Licence

MIT, see [LICENSE](LICENSE).
