# I2C Screens

[![Build](https://github.com/rox4H/flipperzero-i2c/actions/workflows/build.yml/badge.svg)](https://github.com/rox4H/flipperzero-i2c/actions/workflows/build.yml)
![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)

A native Flipper Zero application for discovering, testing and controlling I2C character LCDs and OLED displays, without an Arduino or a computer during use.

**Version 0.1.0 — initial public release candidate.** On-device observations include the main menu, display tests, backpack mapping, glyph editor and a 100/100 successful ACK diagnostic at 0x27 on a 16x2 LCD. These observations do not establish that all display functions or other driver profiles have been hardware-tested.

## Features

- Scan the I2C bus, choose a device address, configure the driver and geometry.
- Confirm the selected display before initialization.
- Test text, full pixels, checkerboards, lines, borders, character maps, blank screen, blinking and scrolling.
- Adjust display power, backlight, cursor, contrast and inversion where supported by the hardware.
- Measure ACK or write transaction success over 100, 1,000 or 10,000 attempts.
- Edit custom text and draw 5x8 glyphs directly on Flipper Zero.
- Navigate with a persistent menu, visible connection state and progress bar.
- Restore a defined idle state on disconnect or exit.

## Supported driver implementations

| Driver | Typical 7-bit address | Geometry | Hardware status |
| --- | --- | --- | --- |
| HD44780 + PCF8574 / PCF8574A | 0x20–0x27 / 0x38–0x3F | 8x1, 8x2, 16x1, 16x2, 16x4, 20x2, 20x4, 40x2 | 16x2 at 0x27: UI and ACK observed; full acceptance pending |
| HD44780 + MCP23008 | 0x20–0x27 | Same character geometries | Experimental |
| ST7032 | 0x3E | 8x1, 8x2, 16x1, 16x2 | Experimental |
| SSD1306 | 0x3C / 0x3D | 128x32, 128x64 | Experimental |
| SH1106 | 0x3C / 0x3D | 128x32, 128x64 | Experimental |

PCF8574 and MCP23008 backpacks allow custom pin mapping and backlight polarity. Some modules have unusual DDRAM layouts (especially split 16x1 modules), OLED offsets, or power settings and may need a different profile. An I2C address alone does not identify a controller. Confirm the actual hardware before writing.

## Wiring

Disconnect power while wiring.

| Display | Flipper Zero |
| --- | --- |
| SDA | C1 (pin 15) |
| SCL | C0 (pin 16) |
| GND | pin 18 or another GND |
| VCC | 3.3 V (pin 9), only for modules rated for 3.3 V |

**Use 3.3 V I2C signals.** The external bus needs suitable pull-ups. A 5 V display with pull-ups to 5 V requires an appropriate bidirectional I2C level shifter and compatible supply. Do not connect 5 V SDA/SCL directly. Use a known display on an isolated bus. Many HD44780 displays require 5 V supply and physical contrast adjustment even if their I2C backpack responds at 3.3 V.

See the [official GPIO documentation](https://docs.flipper.net/zero/gpio-and-modules).

### Backpack pin mapping

The four external Flipper Zero connections above remain fixed. Backpack mapping configures only the expander outputs connected to the HD44780 controller and its backlight circuit. The usual PCF8574 configuration is already selected by default. Change it only for a known non-standard module, while disconnected in the app.

See the [backpack pin mapping guide](docs/pin-mapping.md).

## Screenshots

Real device captures supplied for the release; 512x256 PNGs, losslessly encoded with identical RGBA pixels.

| Main menu | Display tests |
| --- | --- |
| ![Main menu](screenshots/main.png) | ![Display tests](screenshots/tests.png) |

| ACK diagnostics | Write diagnostics |
| --- | --- |
| ![ACK diagnostic](screenshots/diagnostics.png) | ![Write diagnostic](screenshots/diagnostics-write.png) |

| Glyph editor | Backpack mapping |
| --- | --- |
| ![Glyph editor](screenshots/glyph-editor.png) | ![Backpack mapping](screenshots/pin-mapping.png) |

See the [screenshot guide](screenshots/README.md).

## Installation

The official catalog submission is not yet complete. Until then, build locally or download the FAP artifact from a successful [GitHub Actions build](https://github.com/rox4H/flipperzero-i2c/actions). The binary must match the Flipper firmware API.

### Windows PowerShell

```powershell
git clone https://github.com/rox4H/flipperzero-i2c.git
cd flipperzero-i2c
py -m pip install ufbt==0.2.6
py -m ufbt
py -m ufbt launch
```

For updates:

```powershell
git pull
py -m ufbt launch
```

### Linux and macOS

```sh
python3 -m pip install ufbt==0.2.6
ufbt
ufbt launch
```

Match the SDK to the device firmware. Close qFlipper, browser serial sessions and other GPIO apps before launching. Alternatively, copy the built file from `dist/i2c_screens.fap` to `apps/GPIO/` on the microSD using qFlipper.

The app ID is `i2c_screens`. The FAP metadata stores major and minor version numbers (0.1); the source release version is 0.1.0.

## Quick start

1. Open Apps > GPIO > I2C Screens.
2. Select Scan I2C bus, then select the responding address.
3. In Display setup, use Up/Down to select a setting and Left/Right to change it. Configure driver, address, dimensions, and pin mapping if needed.
4. Return to the main menu, choose Connect display, verify the profile and press OK.
5. Open Display tests. Left/Right cycles through supported tests; OK repeats the current test or steps the scroll pattern. Up/Down changes character map pages.
6. Back returns to the previous menu. Back on the main menu disconnects, restores the idle display state, and exits.

The default profile is PCF8574, 0x27, 16x2. The header shows the selected address and connection status. ACK confirms bus communication, not optical pixel health.

## Controls

| Screen | Controls |
| --- | --- |
| Display tests | Left/Right previous/next, OK retry, Back menu |
| Display controls | Up/Down select, Left/Right or OK apply; unsupported controls are hidden |
| I2C diagnostics | Left/Right mode, Up/Down sample count, OK start/stop, Back menu |
| Custom text | Left/Right select cell, Up/Down character, OK send, hold OK clear |
| Glyph editor | Arrows move, OK toggle pixel, hold OK send |
| Restore failure | OK retry, Left menu, Back exit without restore |

On exit, the app attempts a blank screen, default configured contrast where supported, normal display power, backlight on and cursor/blink off. This is a defined idle state, not a backup of data displayed before connecting.

## Diagnostics and limitations

- The scanner checks non-reserved 7-bit addresses 0x08–0x77.
- Bus speed is controlled by firmware. This app does not set it.
- ACK and write counters test transport, not DDRAM/CGRAM readback or optical output.
- Write diagnostics require an initialized display. Normal display writes stop after a communication failure; recover/disconnect and reconnect.
- Contrast on typical HD44780 backpacks is adjusted manually.
- Glyphs are displayed using LCD CGRAM slot 0 or as a repeated OLED tile. No storage/export or memory readback yet.
- No arbitrary writes, automatic controller identification or universal hardware support.

## Development

- `i2c_screens.c`: native UI, input handling and GPIO/I2C transport.
- `screen.c`, `screen.h`: display drivers.
- `tests/host_test.c`: mock-bus driver regression tests.
- `application.fam`: FAP metadata and build configuration.
- `docs/`: changelog, catalog description, pin mapping guide and release checklist.

Run the portable driver tests:

```sh
cc -std=c11 -Wall -Wextra -Werror -I. screen.c tests/host_test.c -o /tmp/i2c_screens_test
/tmp/i2c_screens_test
```

GitHub Actions runs the host tests and builds the FAP with uFBT. See [Contributing](CONTRIBUTING.md) and [release checklist](docs/release.md). Report bugs with controller, geometry, firmware version and reproduction steps.

## Catalog submission

See the [release checklist](docs/release.md) for the original screenshot requirements and the manifest generator. The catalog submission is not yet published.

## License

MIT. This is an independent community project, not an official Flipper Devices product.
