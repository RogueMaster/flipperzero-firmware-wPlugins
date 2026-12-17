# Underclock

A turn-based roguelike for **Flipper Zero**. Pilot a repair bot through a scrapyard that changes every run. The whole 10 × 7 room fits on the screen. You can watch a mortar pick its target, lure another bot into the blast and slip through the hole it leaves in a wall.

![The Furnace exposes its tail while blocking a laser. Three turns remain to strike.](screenshots/furnace.png)

## Play

Open **Apps → Games → Underclock**. Press **OK**, choose **Standard** and try **Bolt**. On your first run you'll see a short guide before the first turn. You can take as long as you like between actions.

| Button | On the board |
| --- | --- |
| D-pad | Move one tile. Bump a bot to attack or a cracked wall to break it. |
| Tap OK | Wait one turn. |
| Hold OK | Preview your tool for free. Press a direction for Bolt or Blink. Tap OK for Blast. |
| Back | Cancel the preview, or pause to open the guide, check your score or end the run. |

**Dots give you two turns. Brackets mean the hit lands after your next action.** Step clear or stop the attacker. A solid laser hurts, but a bot in its path can give you cover.

![The courier is heading to the alarm and a Ram has marked the player's row.](screenshots/courier.png)

Reach the lift to spend scrap. An open lift lets you leave without scrapping every last bot. For a locked lift, hunt the key carrier or take down the boss.

| Mode | One cycle | Repairs |
| --- | --- | --- |
| Standard | Four rooms and a boss. Catch the courier in room four. | Up to 2 HP |
| Overclock | Two crowded rooms and a boss. Both rooms have key carriers. | 1 HP |
| Gauntlet | One boss. Pick a core and shop between fights. | 1 HP |

Win six boss fights to finish. Keep your score or take your build into **Overtime**. Each mode has its own record. Ending a run is permanent, and closing the app ends the run.

## Learn the patterns

Press **Right** on the title screen for the illustrated guide. From pause it opens on the current boss, workshop or danger when applicable. **Left/Right** changes pages and **Up/Down** jumps six at a time.

- [Field guide](FIELD_GUIDE.md) covers enemies, upgrades, scoring and boss spoilers.
- [Furnace replay](furnace.gif) shows a 27-turn clear using only movement and melee. Watch the wall break on turn six. The replay uses the game renderer with captions and button labels added.
- [Playtest gallery](playtest.png) shows the chain reactions and rematches during development.

Press **Left** on the title screen to view records and adjust sound or vibration. Select with **Left/Right** and toggle with **OK**. Both respect the device settings.

## Build and install

Version 0.9 was tested on official firmware 1.5.1, API 88.2. No external hardware is required. With [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) installed, run these commands from this directory for the tested firmware.

```sh
export UFBT_HOME="$HOME/.cache/underclock/ufbt"
ufbt update --branch 1.5.1
ufbt
```

For another firmware version, select its matching SDK. Copy `dist/underclock.fap` to `apps/Games/` on the microSD card using qFlipper. Alternatively, close qFlipper and run `ufbt launch` with the device connected over USB.

## Test

Run `sh tests/check.sh` with a C11 compiler. The combat tests include the exact moves in the Furnace replay. The room tests check safe openings and paths to the lift for every combination of intact and broken walls. Use `sh tests/check.sh 1024` to check 55,296 rooms across all three modes and six cycles. Run `ufbt lint` to check source formatting.

[Release notes](changelog.md) · [MIT licence](LICENSE)
