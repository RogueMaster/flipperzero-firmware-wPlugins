# Developing WiFi Hunter

## Layout

- `wifi_hunter.c`: the Flipper app (screens, UART link to the board, sound/LED, SD log).
- `core/`: plain C with no Flipper headers: Marauder output parsers (`marauder.c`), signal maths (`signal.c`), list handling (`watch.c`), maker/kind guesses (`classify.c`, `makers_gen.c`), attack watch (`guard.c`). Tested on the host.
- `files/oui.bin`: maker table copied to the SD card with the app (`fap_file_assets`).
- `tests/`: host unit tests and `replay.c` (feeds a raw board capture through every parser).
- `tools/gen_oui.py`: builds the maker table, see below.
- `design/prototype.html`: the 1-bit screen prototype used to design the UI.

## Build and test

```
make test     # host unit tests with ASan/UBSan, no Flipper needed
make fap      # builds dist/wifi_hunter.fap with uFBT
make lint     # Flipper code style (clang-format), as the app catalog checks it
make check    # all three, run before every release
```

uFBT lives in a project-local virtualenv:

```
python3 -m venv .venv && .venv/bin/pip install ufbt
UFBT_HOME=$PWD/.ufbt .venv/bin/ufbt update
UFBT_HOME=$PWD/.ufbt .venv/bin/ufbt launch    # install and start on a connected Flipper
```

## Capturing Marauder output

The parsers in `core/marauder.c` are tested against lines captured from a real board. To capture more, put the Flipper in GPIO → USB-UART Bridge (115200 baud) with the WiFi Dev Board plugged in, and use any serial terminal on the Flipper's port, for example:

```
screen /dev/ttyACM0 115200
```

Type Marauder commands (`scanall`, `stopscan`, `list -a`, `sniffbeacon`, ...) and save what comes back. Only one program can own the serial port: close the WiFi Hunter app while the bridge is in use. Raw captures contain neighbours' network names and addresses: keep them out of git (`captures/` is ignored) and replace names and addresses before copying a line into a test. `tests/replay.c` feeds a whole capture through every parser, a quick check after a Marauder update.

Known Marauder v1.21.1 quirks the app works around: `scanap` returns nothing (use `scanall`), `info -a` on an empty list reboots the board, and channel hopping (`settings -s ChanHop enable`) is off by default, so the app turns it on while watching and restores it on exit.

## Maker table: tools/gen_oui.py

Rebuilds `files/oui.bin` and `core/makers_gen.c` from the IEEE address list:

```
curl -o tools/data/oui.csv https://standards-oui.ieee.org/oui/oui.csv
tools/gen_oui.py
```

Only makers listed in its `RULES` are kept, so the file stays under 16 KB.
