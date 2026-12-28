# RadioSol418 (Flipper Zero App)

**`RadioSol418`** is an independent Flipper Zero Sub-GHz application for decoding, scanning, and transmitting **418 MHz OOK Lutron RadioRA Classic** (~1997–late 2000s) wireless lighting messages.

> **Disclaimer:** `RadioSol418` is an independent tool and is not affiliated with Lutron. Lutron and RadioRA are trademarks of Lutron Electronics Co., Inc. Use **only** on lighting systems you own or are authorized to test. Active scans, raw TX, and status spoofing can toggle lights/outlets or disrupt controllers.

## Features

- **House-grouped Remote** for Dimmers, Relay Switches, Master Controls, and Repeaters with live 418 MHz status updates (including 200-chip repeater 32-dimmer status bitmaps)
- **Direct Dimmer / Switch control:** ON, OFF, `0–100%` Dim scrubber, Timed Fade & Delay, and arbitrary-level Status Spoofing
- **Master Controls & Repeaters:** Arbitrary or saved Master Keypad control (`ON`, `OFF`, hold-to-ramp `Raise`/`Lower`, `LED ON`/`OFF`), plus Repeater `Flash ON`/`OFF`
- **House Actions & Special Modes:** All Lights ON/OFF, Security Solid ON/OFF, Security Flash ON/OFF, Repeater Flash ON/OFF, Program-Mode Lock/Unlock, Spoof All 32, and live **House Details**
- **Discovery & Scanners:** Passive & active Switch Discovery, passive Master & Repeater Discovery (with silent ping), and House Scanner (`0x00–0xFF`)
- **Live RX Decode & RX Raw:** Grouped readable/named packet labels or ungrouped raw frames, 25% dim stepping, replay, Save to Remote, and custom-named `.sub` export
- **TX Raw & Export Remotes:** Craft arbitrary 10-byte frames, or generate a configurable `/ext/subghz/radiosol418/gen/` `.sub` tree (custom `1–99%` dim slots + optional Master keypad export) for stock Flipper Sub-GHz apps

## Screenshots

| Remote | Dimmer Level | Timed Fade / Delay |
| :---: | :---: | :---: |
| ![Remote](./docs/screenshots/02-remote.png) | ![Dim Picker](./docs/screenshots/06-dim-picker.png) | ![Timed Fade / Delay](./docs/screenshots/07-timed-picker.png) |

| House Actions | Special Modes | Discover Switches |
| :---: | :---: | :---: |
| ![House Actions](./docs/screenshots/03-house-actions.png) | ![Special Modes](./docs/screenshots/04-special-modes.png) | ![Discover Switches](./docs/screenshots/05-scan-switches.png) |

| RX Decode | Scan Houses | Export Remotes |
| :---: | :---: | :---: |
| ![RX Decode](./docs/screenshots/08-rx-decode.png) | ![Scan Houses](./docs/screenshots/09-scan-houses.png) | ![Export Remotes](./docs/screenshots/12-export-remotes.png) |

## Documentation

- [docs/app-guide.md](./docs/app-guide.md) — Menus, controls, scanners, and SD card storage formats
- [docs/protocol.md](./docs/protocol.md) — Physical layer, CC1101 TX/RX presets, Manchester framing, nibble-swapped fields, 32-device addressing, Fletcher checksum, and the `0x79` repeater status bit map
- [docs/opcodes.md](./docs/opcodes.md) — Complete table of known `Pay[0]` opcodes, hardware quirks, and open gaps

## Building & Installing

Requires [`ufbt`](https://pypi.org/project/ufbt/) configured for your Flipper Zero firmware SDK:

```sh
ufbt          # build -> dist/radiosol418.fap
ufbt launch   # build, upload to /ext/apps/Sub-GHz/radiosol418.fap, and launch
```

Run host C unit tests (ASan/UBSan):

```sh
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I tests/test_support -I src tests/test_radiosol.c src/radiora_capture.c src/radiora_protocol.c src/radiora_storage.c \
  -o /tmp/test_radiosol && /tmp/test_radiosol
```

Regenerate documentation screenshots from a connected Flipper Zero (read-only, uses temporary `Demo House` `0xAA` config and restores your saved configs afterward):

```sh
python3 tools/capture_screenshots.py
```

## License

Copyright © 2026 Jmaxxz.

Licensed under the GNU Affero General Public License v3.0 (`AGPL-3.0-only`) — see [LICENSE](./LICENSE).

### Text & Data Mining / AI Training Opt-Out

Pursuant to Article 4(3) of the EU Digital Single Market Copyright Directive (Directive (EU) 2019/790) and applicable laws, the author expressly reserves all rights with respect to automated text and data mining (TDM) and machine-learning / LLM training on this repository without prior written permission.

<!-- TDM-RESERVATION: 1 -->
<!-- RADIOSOL418-CANARY-42158784-0c50-4789-bc1a-7a46ba57b4bc-f707aa672406de42 -->
