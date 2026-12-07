# Value Block Editor for Flipper Zero

View and edit MIFARE Classic 1K **value blocks** and **numeric fields** on Flipper Zero, either on a real card or in a `.nfc` dump.

![Main menu](.catalog/screens/main.png) ![Card](.catalog/screens/card.png)
![Value](.catalog/screens/value.png) ![Field setup](.catalog/screens/field_setup.png)

## Features

- **Value blocks.** Lists every block that has the standard value-block format (value, ~value, value, address bytes). You can increment and decrement it with a configurable step (1 / 10 / 100 / 1000 / custom), set an exact value, reset it to 0 or undo. Values stay in 0..2147483647, and the address byte is kept.
- **Card mode.**
  - Reads the card using keys from a file you pick. That can be a MIFARE Classic Tool `.keys` file, any text dictionary (one 12-hex key per line, `#` comments), or a `.nfc` dump of the card.
  - Sectors without a known key are shown as locked and cannot be edited.
  - Changes are queued and shown on a review screen before anything is written.
- **Safe writes.**
  - The card must have the same UID as the one that was read. This is checked again before every block.
  - INC/DEC is used when the access bits allow it, otherwise a plain block write.
  - Every block is read back and compared.
  - An interrupted write can be resumed, and it never applies an INC/DEC twice.
- **Dump mode.** Opens an official Flipper `.nfc` dump and saves the result as `<name>_vbe.nfc`, without touching the original. Write it to a card later with the stock NFC app.
- **Advanced mode.** Any field defined by sector, block, offset, length (1, 2, 3, 4 or 8 bytes), byte order (LE/BE) and sign (signed/unsigned), shown as a decimal number. Field definitions can be saved as named layouts.
- **Never writes sector trailers** (keys and access bits) and never writes block 0. Editing sector 0 asks for confirmation first.
- Optional sounds (Settings → Sound). They follow the system volume and silent mode.

## Install

- **From a release:** copy `value_block_editor.fap` to `SD Card/apps/NFC/` with qFlipper.
- **Build it yourself:** see [Build](#build).

The `.fap` must be built for the same API version as the firmware on your Flipper. If the app reports an API mismatch, rebuild it against your firmware's SDK.

## Usage

### Key files
Copy your key file to the SD card, for example `SD Card/nfc/assets/mycard.keys`. The format is the same as MIFARE Classic Tool's:

```
# comments start with #
FFFFFFFFFFFF
A0A1A2A3A4A5
```

You can also add keys with the stock app (NFC → Extra Actions → MIFARE Classic Keys) and pick `nfc/assets/mf_classic_dict_user.nfc`. If you pick a `.nfc` dump, the keys found in it are used. When the dump has a different UID from the card, the app warns you but still uses the keys. The key file is only ever read, never modified.

### Card mode
1. **Read card → Keys:** pick the key file. It is remembered for next time.
2. **Start reading** and hold the card to the Flipper's back.
3. Pick a value block and use ◀ ▶ to change it, ▲ ▼ to change the step, and OK for the menu (Set value, Reset to 0, Undo, Block info).
4. **Write to card:** check the review screen. Each change shows the method that will be used (`INC`, `DEC`, `WR`, or `NO` when the access bits forbid it). Then tap the same card.

### Dump mode
**Open dump** → pick a `.nfc` file → edit → **Save dump**. The result is saved as `<name>_vbe.nfc` in the same folder.

### Advanced mode
**Advanced → New field:** choose sector, block (0 to 2), offset, length, byte order and sign. The bytes of the field are highlighted in the block's hex dump. Save the definition as a layout to reuse it on any card or dump. **Layouts** in the main menu lets you manage them without a card.

## Supported cards

MIFARE Classic **1K** only. Mini and 4K are rejected.

## Build

With [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```sh
ufbt            # builds dist/value_block_editor.fap
ufbt launch     # builds, installs and runs it on a connected Flipper
```

Or inside a firmware tree, by placing this folder in `applications_user/value_block_editor`:

```sh
./fbt fap_value_block_editor
```

### Host tests
Unit tests for the number encoding, the key file parser and the INC/DEC/WR planner. The planner is checked against the firmware's own access-bit function. No Flipper is needed:

```sh
FW=/path/to/flipperzero-firmware tests/run_tests.sh
```

`tests/make_test_dump.py` generates `tests/VBE_Test_1K.nfc`, a sample dump with value blocks for trying the app without a card.

## Disclaimer

Only use this app on cards you own or are authorized to modify. Writing to a card can make it unusable. Test on a spare card first.

## License

GPL-3.0. See [LICENSE](LICENSE).
