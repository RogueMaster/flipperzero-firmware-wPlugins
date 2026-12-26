# Build and setup

Back to [[Claude Viewer]]

## Run the helper

```
cd ~/Desktop/Stuff/claude-viewer
python3 helper.py
```

- `r` updates now, `q` quits.
- `--once` sends one update and stops.
- `--plain` prints simple lines for logs.
- `--wireless` uses Bluetooth without asking (helper 1.2).
- It does not start by itself after a restart.

Close qFlipper and Flipper Lab first. Only one program can use the USB port.

## Build the app

`ufbt launch` in the project folder builds the app, installs it on the Flipper and starts it.

`ufbt` is not installed on this computer. The build on 2026-12-25 used a temporary copy that a restart may clear. To install it properly:

```
uv tool install ufbt
```

## Run the tests

```
python3 tests/test_helper.py
cc -fsanitize=address,undefined tests/test_usage.c usage.c -o /tmp/t && /tmp/t
```

Both print `ok` when they pass. `python3 -m unittest` finds no tests here, so run the file directly.

## This computer

- Arch Linux
- qFlipper 1.3.3, installed from the `extra` repo with `pacman`
- The user is already in the `uucp` group, which gives access to the USB port on Arch. Many other systems use `dialout`.

## The Flipper

- Name: Esmer
- Firmware: official 1.5.1, API 88.2
- The app was built with the 1.5.1 SDK. A firmware update may make a new build necessary.
