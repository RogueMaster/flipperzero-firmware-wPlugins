# Value Block Editor for Flipper Zero

A numeric editor for MIFARE Classic 1K cards on your Flipper Zero. It shows numbers stored on the card as plain decimals and lets you change them, on the card itself or in a saved `.nfc` dump.

It is not tied to any card or system. It understands the standard MIFARE Classic **value block** format, which many different cards use for counters and values. For cards that store their numbers some other way, **Advanced mode** lets you define any field yourself: sector, block, offset, size, byte order and sign.

> Only use it on cards you own or are authorized to modify. See [Disclaimer](#disclaimer).

![Main menu](.catalog/screens/main.png) ![Card](.catalog/screens/card.png)
![Value](.catalog/screens/value.png) ![Field setup](.catalog/screens/field_setup.png)

## Why

The MIFARE Classic standard defines *value blocks*: a 16-byte format that stores a number three times, plus a small address byte. Cards from many different systems use it for their counters and values. I had several such cards of my own, and changing a value meant one of two things:
- opening the card in MIFARE Classic Tool on Android, converting the whole block to a number and back by hand, and writing it;
- keeping backups of the card and restoring them.

Both were slow and easy to get wrong. This app does the same job on the Flipper. You see the values as plain numbers, change them, check what will be written, and the app writes and verifies it for you.

## What it does

- **Reads the card with your own keys.** Use a MIFARE Classic Tool `.keys` file, any text key list, or a `.nfc` dump of the card. There is no brute force: sectors without a known key are shown as locked and left alone.
- **Lists the value blocks as numbers.** You can raise or lower each one with a step you choose (1, 10, 100, 1000 or custom), set an exact value, reset it to 0, or undo.
- **Lets you review before writing.** Changes are queued, and a review screen shows each one (`2000 > 2100`) and how it will be written. The card's own increment/decrement commands are used when its access rules allow them, otherwise a normal block write.
- **Writes carefully.**
  - It only writes to the same card, checking the UID before every block.
  - It reads every block back to confirm.
  - If the card is pulled away mid-write, you can tap it again to finish, and nothing is applied twice.
- **Works on dumps too.** Open a `.nfc` file, edit it and save a copy (`<name>_vbe.nfc`). The original is left untouched, and you can write the copy later with the stock NFC app.
- **Edits any numeric field (Advanced mode).** For cards that don't use value blocks, pick any sector, block, offset and size (1, 2, 3, 4 or 8 bytes), byte order and sign, and the bytes are shown and edited as a decimal number. Save the definition as a named layout to reuse it.
- **Stays away from what can brick a card.** It never writes sector trailers (keys and access bits) or block 0, and it asks before editing sector 0.
- Optional sounds, which follow the Flipper's volume and silent mode.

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
Use this for any number that isn't stored as a standard value block. **Advanced → New field:** choose sector, block (0 to 2), offset, length, byte order and sign. The bytes of the field are highlighted in the block's hex dump. Save the definition as a layout to reuse it on any card or dump. **Layouts** in the main menu lets you manage them without a card.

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
