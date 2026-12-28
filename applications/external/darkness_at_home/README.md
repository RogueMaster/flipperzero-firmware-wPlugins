# Darkness at Home

A text horror adventure for Flipper Zero.

You wake in the cellar of a dark house with a flickering flashlight.
Explore seven rooms, search for the brass key and escape through the
front door before your sanity breaks. Your battery drains as you move,
random scares wear you down, and something tall is hunting you in the
dark. Restore the lights with a spare fuse to keep it away, read the
diary, and — if you dare — find the doll in the attic and burn it in
the kitchen stove for the secret ending.

Four endings: escape, madness, caught, and a secret ending. Item
locations and scare events are randomized every run.

## How to play

1. Press **OK** on the title screen to wake up (**Down** shows help).
2. Move between rooms and search them: key, fuse, batteries, pills.
3. Watch **battery** and **sanity** — darkness drains sanity.
4. Unlock the front door with the brass key to escape.
5. Optional: install the fuse in the cellar, take the doll from the
   attic and burn it in the kitchen stove.

## Controls

- **Up / Down**: move in menus
- **OK**: select / confirm
- **Back**: go back / exit

## Build

Install [uFBT](https://pypi.org/project/ufbt/) and run:

```sh
pip install ufbt
ufbt
```

The compiled `darkness_at_home.fap` appears in `dist/`. Copy it to
`apps/Games/` on the Flipper SD card, or deploy directly with
`ufbt launch` while the Flipper is connected via USB.

## Apps Catalog

This repository is prepared for a future proposal to the official
Flipper Apps Catalog (`manifest.yml` included). Screenshots for the
catalog listing will be taken from the real device with qFlipper
before any submission.

## License

MIT — see [LICENSE](LICENSE).
