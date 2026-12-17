# VMZero

A Sega VMU (Dreamcast memory card) emulator for the Flipper Zero, adapted from [`psp/app/vmu_core.c`](https://github.com/pleft/PSP2DC/blob/main/psp/app/vmu_core.c), itself derived from [libevmu](https://github.com/gyrovorbis/libevmu).

## Screenshots

![The splash screen](screenshots/splash.png)

## Build and install

Uses [just](https://just.systems/), [`uv`](https://docs.astral.sh/uv/) and a Flipper Zero connected by USB.

```sh
uv sync       # installs ufbt, the SDK, and the build dependencies
just build    # build dist/vmzero.fap
just launch   # build, upload to the Flipper, and start it
```

`just build` on its own leaves the `.fap` in `dist/`; copy it to
`/ext/apps/Games/` to install it by hand.

## Playing

Put [`.VMS` games](https://archive.org/details/segavmu) in `/ext/apps_data/vmzero/` -- the app creates the folder on first
run. Launch **VMZero** from the Archive and choose _Select a game..._.

**Back** is the VMU's A, **OK** is its B. **Hold Back for five seconds** to leave a game
and return to the menu.

Sound volume can be adjusted from the main Flipper Zero
menu under **Settings -> LCD and Notifications -> Volume**
