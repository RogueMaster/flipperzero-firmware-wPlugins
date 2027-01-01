# Pocket Angler

A small fishing game for the **Flipper Zero**, written in C. It ships as one
`.fap` file and runs on the official firmware.

<p align="center">
  <img src="docs/screenshots/title.png" width="176" alt="Title screen">
  <img src="docs/screenshots/dock.png" width="176" alt="The dock: Cast, Gear, Shop, Log">
  <img src="docs/screenshots/gameplay.png" width="176" alt="A lure in the water, fish underneath">
  <img src="docs/screenshots/result.png" width="176" alt="A legendary trinket card">
</p>

You sit in a boat on the surface and watch the water column below. A few fish
swim around at the depths they like, each with its own species and size. Cast
a lure into a band where something lives, let it swing down on its line, and
wait for a fish to notice. It comes over, nibbles once or twice, then commits.
Strike on the bite and the fight begins: hold **OK** to reel, let go when the
fish thrashes, and keep the tension somewhere between slack and snap. Lose a
fish and the lure is still out there, so you reel it all the way back to the
rod before you can cast again.

The water is three screens wide and scrolls with the boat. A reed bed, a rock
pile and a marker buoy pull the odds toward different fish; the driftwood log
is there to look at. Coins buy a better rod, line, bait and two extra lures.
Fish sometimes drop trinkets, each with a small passive effect, and the seabed
hides snags you can hook and haul up for a payout, with the occasional sunken
crate. A trip is six casts. The dock keeps a log of every species, trinket,
snag and trophy you have found.

**Modes:** Open Water is playable. Deep Sea and River appear on the mode
screen as placeholders.

## Controls

- **OK**: hold and release to cast; strike on a bite; hold to reel
- **Down**: hold to let line out and sink the lure deeper; tap for a quick jig; give line while a fish runs
- **Left / Right**: row the boat, or switch between the dock tabs (Cast, Gear, Shop, Log)
- **Back**: pause menu during a trip (resume, sound, haptics, quit to dock); exits from the title

Gear equips a trinket and picks a lure or bait. Shop sells upgrades and the
two one-time lures. Log holds the species and collection pages.

## Install

Download `pocket_angler.fap` from
[Releases](https://github.com/gbetsan/pocket-angler/releases) and copy it to
`/ext/apps/Games/` on the Flipper's SD card (qFlipper works fine). It shows up
under Applications → Games.

Built against official firmware 1.5.1 (API 88.2).

## Build

For device builds you need `ufbt`, either in `.venv/` or on your `PATH`. The
emulator needs `clang`, `make` and Node 18 or newer.

```bash
make build     # ufbt build, writes dist/pocket_angler.fap
make launch    # flash to a connected Flipper
make dev       # browser emulator at http://127.0.0.1:5173/
make smoke     # headless 60-frame render check
make sprites   # regenerate the sprite headers from the ASCII art
```

The emulator in `emu/` compiles `src/` against a small SDK shim carrying the
firmware's u8g2 fonts, streams the 1024-byte framebuffer to a browser page and
rebuilds when you save a source file. Keyboard: arrows or WASD, Enter/Space/Z
for OK, Esc/Backspace/X for Back. More in `emu/README.md`.

`tools/` holds the host test harnesses, device mocks and sprite generators.
None of it is compiled into the `.fap`.

## Layout

```
application.fam   app manifest (appid pocket_angler)
src/main.c        Flipper glue: viewport, input queue, storage, sound, backlight
src/game/         simulation and save data, no Flipper calls
src/render/       drawing, takes a canvas and the game state
emu/              host emulator and browser dev loop
tools/            test harnesses, device mocks, sprite generators
docs/             design notes and research
```

`src/game` and `src/render` only touch `Canvas` and `InputKey`, which is why
the same code runs on the device and in the emulator.

## Design notes

The long version of the mechanics (line physics, bite timers, drop rates, the
save format) is in [docs/design-notes.md](docs/design-notes.md). The rest of
`docs/` has display constraints, UI research and the emulator write-up.
`CLAUDE.md` covers the source layout rules; `prs/` is a folder of working
notes from development and is not documentation.

## Contributing

Issues and pull requests are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) lists
what to run before sending a change: the emulator sim and smoke test,
`make build`, and the harnesses in `tools/`.

## Credits

- [*Cast n Chill*](https://store.steampowered.com/app/3483740/) (Wombat Brawler),
  the cozy fishing game whose cast-and-reel loop inspired this one. Pocket
  Angler is an unaffiliated fan project; its code and art are original.
- [u8g2](https://github.com/olikraus/u8g2) by olikraus. The emulator vendors
  the firmware's copy under `emu/shim/u8g2/` (BSD-2-Clause).
- The Flipper Zero firmware and `ufbt` teams.

## License

[MIT](LICENSE) © 2026 Greg Betsan. The vendored u8g2 files under
`emu/shim/u8g2/` keep their BSD-2-Clause headers.
