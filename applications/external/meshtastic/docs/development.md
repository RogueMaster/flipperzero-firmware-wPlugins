# Developing Meshtastic for Flipper Zero

## Build

The app builds with [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) against the
release firmware's SDK:

```sh
ufbt                 # build
ufbt launch          # build, install and start it on a Flipper over USB
ufbt format          # the firmware's clang-format style (ufbt lint checks it)
```

`cdefines=["MT_DEV=1"]` in `application.fam` makes a development build: the Flipper CLI gets
`mesh prof [reset]` (where the time goes: the UART interrupt, the receive path, decoding,
the node store and each screen's drawing) and `mesh mem` (where the heap goes: each part at
start, the node table, emoji names, messages and the threads' stacks). Release builds use
`MT_DEV=0`.

The protobuf code (`lib/meshtastic_pb/`) is generated from
[meshtastic/protobufs](https://github.com/meshtastic/protobufs) by `tools/gen_protos.sh`, and
linked against the nanopb 0.4.8 runtime the firmware exports to apps, so the generator must be
nanopb 0.4.8 too.

## Plugins and memory

A Flipper app's code is loaded into the same heap it allocates from, and the Flipper stops
when `malloc` cannot be served. So the screens used now and then (badge, band scan, keyer,
location tags, joining and sharing, adding a contact, polls, desk clock, phrase sets, huddle,
crowd gauge, map, channels, traceroute) are plugins (`plugins/`, `mt_plugin.h`): packed into
the app, unpacked to `apps_assets/meshtastic/plugins`, and loaded only while open.

- Plugins call the helpers the app itself uses (`mt_model`, `mt_text`, `mt_view_chirpy`,
  `mt_view_header` and a few more) through the app's symbol table, `app_api_table_i.h`, and
  are built without their own copies. A function only plugins use stays in them: one in the
  table would stay in the app the whole time. `ufbt` warns "Symbols not resolved using
  firmware's API" for each plugin; that is expected, and a symbol the plugin needs but the
  table lacks is in that list.
- `mt_app_plugin_fits` checks before loading that the plugin's measured peak (in
  `meshtastic_app.c`) is free, and shows "Not enough memory" instead of opening it. NFC
  plugins are the largest, about 25 KB with the firmware's NFC stack; a USB or Bluetooth RPC
  session (qFlipper, the phone app, `tools/screenshots.py`) takes several KB of its own.

## Without hardware

`tools/emu.sh` runs the app on an emulated Flipper Zero with a simulated radio on pins 13/14,
so nothing has to be wired:

```sh
tools/emu.sh up        # boot the Flipper (headless) and start the radio
tools/emu.sh launch    # ufbt launch, to the emulated Flipper
tools/emu.sh screen    # the LCD as text (shot: a PNG; gui: a window with buttons)
tools/emu.sh cli "mesh nodes" free  # CLI commands, over one USB connection
tools/emu.sh log       # the firmware log
tools/emu.sh down
```

- The Flipper is [FlipperZeroEmu](https://github.com/KaraZajac/FlipperZeroEmu): QEMU running
  the stock firmware, with USART1 as a pty (`devices/mesh/usart.tty`). The firmware must be
  the release ufbt's SDK is for (`ufbt status`).
- The radio is [meshtastic-mcp](https://github.com/meshtastic/meshtastic-mcp)'s replay engine
  on that pty (`meshtastic-mcp replay --serial <tty>`): a synthetic mesh, or a capture the
  app wrote (Settings > Capture), in PROTO mode. `REPLAY_ARGS` picks the source and pacing,
  e.g. `REPLAY_ARGS="defcon --nodes 300 --rate 5" tools/emu.sh up`.

The same replay engine drives a real Flipper through a USB serial adapter on pins 13/14
(`--serial /dev/cu.usbmodem... --serial-baud 115200`).

Setup, once, on macOS:

```sh
git clone https://github.com/KaraZajac/FlipperZeroEmu ~/FlipperEmu && cd ~/FlipperEmu
brew install ninja pkgconf glib pixman coreutils gnu-sed gpatch dtc libslirp dosfstools mtools
scripts/setup_qemu.sh                                  # about 6 minutes
python3 -m venv .venv && .venv/bin/pip install PySide6 Pillow numpy
.venv/bin/python scripts/fetch_firmware.py --version 1.5.1
```

`FLIPPEREMU_HOME` and `MESHTASTIC_MCP_HOME` say where the two checkouts are (defaults
`~/FlipperEmu` and `~/Source/meshtastic-mcp`). The script's header has the rest.

To try the NFC contact reader there, hold a virtual tag to the emulated Flipper while the
app's Add contact screen is up (`nfc none` takes it away again), or read the Share screen's
tag with `tools/emu.sh fe nfc --reader ntag`:

    tools/emu.sh fe nfc ntag215 04A1B2C3D4E581 'https://meshtastic.org/v/#<contact>'

## Screenshots

`tools/screenshots.py` takes the catalog's screenshots (`screenshots/catalog/`) on a real
Flipper: it starts the app, presses the buttons in `tools/screenshots.txt`, and saves frames
of the Flipper's screen stream as qFlipper does (512x256, orange and black). Run it with the
replay engine feeding the radio port, and with qFlipper closed (needs pyserial):

```sh
tools/screenshots.py --port /dev/cu.usbmodemflip_<name>
```

The gallery in the README (`screenshots/*.png`) is taken from the emulator
(`tools/screen_png.py`).

## A video of the features

`tools/demo.sh` records a tour of the app as a captioned GIF, the same each run, in about
five minutes:

```sh
tools/demo.sh                 # .emu/demo/features.gif
tools/demo.sh --keep out.gif  # and leave the demo Flipper running afterwards
```

It runs on an emulated Flipper of its own (`demo`), reset and with the app's data removed
each time. Its radio (`tools/demo_radio.py`) is a fixed synthetic mesh that plays its last
quarter hour and then goes quiet, so the lists hold still, and it sends the scripted messages
(a direct message, a bell, a tripwire) when the tour needs them. The tour is the `scenes`
function in the script.

## Tests

`tests/run_tests.sh` builds the host-testable parts (text, links, contacts, channels, geo
and Mercator, RTTTL, weather decoders, Morse, SHA-256, the node store, the model, the map
reader and renderer) on your computer with address and UB sanitizers; with `NANOPB` set, the
framer and protobuf round trip too:

```sh
NANOPB=<flipperzero-firmware>/lib/nanopb tests/run_tests.sh
```

## Map files

`tools/mapslim.py` turns a [Protomaps](https://protomaps.com) extract into the map the app
reads: an uncompressed PMTiles archive (the Flipper has no gzip) whose vector tiles keep only
water, roads, rail and place names, with coordinates snapped to the screen's pixels. The
app reads it a few hundred bytes at a time (`mt_pmtiles.c`) and draws on a thread of its own
(`mt_map.c`): 100 to 300 ms for a screen of new tiles, about 30 ms for tiles looked up
lately. `tests/fixtures/vla_z6-10.pmtiles` is a small one for the tests (OpenStreetMap data,
ODbL).

## Art

The Meshtastic logo and Chirpy are trademarks; their artwork is in
[meshtastic/design](https://github.com/meshtastic/design) (see the
[guidelines](https://meshtastic.org/docs/legal/licensing-and-trademark/)), and the pictures
in `images/` are made from it by scripts, not drawn:

- `images/logo_16x10.png`, in every screen's header: the mark fitted to the pixel grid by
  `tools/gen_logo.py`.
- `images/chirpy_*` and `mt_chirpy_parts.h`: `chirpy/chirpy.png` scaled and mapped to one bit
  by `tools/gen_chirpy.py`, in parts the app animates.
- `images/chirpy_small_34x46.png`, the home screen's: the same, whole, at a height of 48 with
  two rows out of the legs (`tools/gen_chirpy.py --height 48 --shorten 0,2`).

The emoji (`assets/emoji.bin`) are made from the Noto Emoji font (SIL Open Font License 1.1)
by `tools/gen_emoji.py`, and the small font for short names from X11's public-domain
misc-fixed by `tools/gen_font.py`.

## Layout

The app's sources are in `src/`; the plugins' entry points in `plugins/`.

| File | What it does |
| --- | --- |
| `meshtastic_app.c` | The app: screens, menus, settings, notifications, plugins |
| `mt_serial.c`, `mt_frame.c` | The USART (by DMA) and 5 V; `0x94 0xC3` framing |
| `mt_proto.c` | The protocol worker: handshake, heartbeat, decoding into the model, sending |
| `mt_model.c` | Nodes, messages and radio stats the screens read (64 nodes, 24 messages) |
| `mt_store.c`, `mt_store_file.c` | The node store on the SD card (4096 nodes) |
| `mt_capture.c` | The packet capture file (`.mtcap`) |
| `mt_settings.c` | The settings, and their file |
| `mt_text.c`, `mt_emoji.c`, `mt_view_text.c` | Text the fonts can draw, ages, emoji |
| `mt_link.c`, `mt_contact.c`, `mt_channels.c` | Meshtastic contact and channel links, to and from tags |
| `mt_nfc.c` | Reads a tag, writes one, or is one |
| `mt_geo.c`, `mt_pmtiles.c`, `mt_map.c`, `mt_view_map.c` | Distances, the map file and its drawing |
| `mt_wx.c`, `mt_wx_radio.c` | 433 MHz weather sensors (decoders ported from Flipper's Weather Station app) |
| `mt_rtttl.c`, `mt_morse.c`, `mt_sha256.c`, `mt_qr.c` | Ringtones, Morse, key fingerprints, QR codes |
| `mt_view_*.c` | The screens |
| `app_api_table.cpp`, `app_api_table_i.h` | The app's functions for its plugins |
| `tools/` | Generators, the emulator and demo scripts, the screenshot tour, `mapslim.py` |
| `tests/` | Host tests and their fixtures |
