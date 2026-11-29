# Contributing

This document covers development, building, and testing Cobalt Dungeon Zero.

## Project Layout

The application lives in `applications_user/cobalt_dungeon_zero` within a Flipper Zero firmware checkout. Source files are in `src/`, with the gameplay model split into focused modules behind `screen_gameplay_game_internal.h`. Screen-specific code lives in separate `src/screen_*.c` files behind `screens.h`.

## Building

Use a current official Flipper Zero firmware checkout with the application folder in `applications_user/cobalt_dungeon_zero/`:

```sh
git clone git@github.com:tlhunter/cobalt-dungeon-lite.git /path/to/flipperzero-firmware/applications_user/cobalt_dungeon_zero 
cd /path/to/flipperzero-firmware
./fbt fap_cobalt_dungeon_zero
```

The resulting FAP can be found under `build/f7-firmware-DC/.extapps/` or `dist/`. Install it via qFlipper or the firmware's FAP deploy workflow.

To launch directly on a connected device:

```sh
sudo ./fbt launch APPSRC=applications_user/cobalt_dungeon_zero
```

## Host Tests

Pure game rules and high-score serialization are testable without hardware. From the app repository root:

```sh
tests/run.sh
```

## Sprites

Gameplay sprites live in `sprites.png`, a 32x24 RGBA sheet with twelve 8x8 frames in a 4x3 grid. Splash artwork lives in `splash.png`. Dark opaque pixels become set bits in the generated XBM arrays. After editing either PNG, regenerate `src/sprites.h` and `src/screen_splash.h` with:

```sh
python3 tools/sprites.py
```

The converter only writes headers; it never modifies the source PNGs.

## Architecture Notes

- Screen lifecycle is managed by `ScreenOps` with enter, draw, input, and tick callbacks. Per-screen state is static in each screen module.
- Input throttling (200ms) is applied during gameplay to prevent repeated presses.
- Timing is centralized in `app_clock.c` and injected through screen callbacks. `game_deps_furi_init()` installs hardware random and tick functions; host tests call `game_set_deps()` instead.
- The gameplay renderer converts tile coordinates to screen pixels with a half-tile offset. Border walls are intentionally clipped at the edges.
- FAP builds define `FAP_VERSION` as a string macro from `fap_version` in `application.fam`. It is displayed on the splash screen.
- High scores are stored at `/ext/apps_data/cobalt_dungeon_zero/highscores.bin` using a versioned binary format.

## Catalog Submission

`manifest.yml` follows the Flipper Apps Catalog format. Before submitting:

1. Increment `fap_version` in `application.fam` if the gameplay changed.
2. Update `CHANGELOG.md` with the new version and changes.
3. Commit and push all changes to the public repository.
4. Set `commit_sha` in `manifest.yml` to the new commit hash.
5. Replace the placeholder in `screenshots/` with real qFlipper captures (128x64 PNG, unmodified).

The manifest is submitted as a pull request to `flipperdevices/flipper-application-catalog` under `applications/Games/cobalt_dungeon_zero/`.
