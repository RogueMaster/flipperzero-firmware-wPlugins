# Spool Reader for Bambu (Flipper Zero)

Hold your Flipper Zero against a Bambu Lab filament spool and it shows the filament type and color name, plus nozzle temperatures, drying settings, weight, length and production date. Everything happens on the Flipper: no PC, no key dictionary.

Unofficial community app, not affiliated with or endorsed by Bambu Lab.

## Screenshots

**Start screen**, waiting for a spool:

![Start screen](screenshots/ss4.png)

**Summary** after scanning a PLA Basic Bambu Green spool:

![PLA Basic Bambu Green summary](screenshots/ss0.png)

**Details page** for the same spool (press Right):

![Details page](screenshots/ss1.png)

**Summaries for other spools**, PETG Translucent Teal and PLA Silk+ Gold:

![PETG Translucent Teal summary](screenshots/ss2.png)

![PLA Silk+ Gold summary](screenshots/ss3.png)

## Using it

Open **Apps > NFC > Spool Reader for Bambu**, hold the back of the Flipper against the tag on the side of the spool (near the hub), and the result appears in about a second.

- **OK**: scan another spool
- **Right / Left**: details page / back to summary
- **Back**: exit

## How it works

1. Reads the tag's 4-byte UID (MIFARE Classic 1K).
2. Derives the 16 sector keys on the Flipper: HKDF-SHA256 with the UID as input, as documented by the [RFID Tag Guide](https://github.com/Bambu-Research-Group/RFID-Tag-Guide) (`bambu_kdf.c`).
3. Reads blocks 1, 2, 4, 5, 6, 12, 14 and 16 (layout per the guide's BambuLabRfid.md).
4. Looks up material ID + color code (e.g. `GFA00` + `A0`) in `filament_db.h`, falling back to material + RGBA, then to the tag's own type text and a nearest-color name.

The app only reads tags; it never writes or clones them.

## Building

Requires [uFBT](https://pypi.org/project/ufbt/):

```
pip install ufbt
ufbt            # build dist/bambu_spool.fap
ufbt launch     # install and run on a USB-connected Flipper (close qFlipper first)
```

## Updating the filament catalog

`filament_db.h` is generated from Bambu Studio's `filaments_color_codes.json` plus `data/extra_filaments.json` (older colors no longer in Bambu's list, taken from real tag dumps):

```
python tools/build_filament_db.py --download   # fetch the latest list and regenerate
python tools/build_filament_db.py --validate DIR   # check against Flipper .nfc dumps
```

## Credits and license

- Tag format and key derivation: [Bambu Research Group RFID Tag Guide](https://github.com/Bambu-Research-Group/RFID-Tag-Guide)
- Color catalog: [Bambu Studio](https://github.com/bambulab/BambuStudio), AGPL-3.0
- Older colors and validation data: [Bambu Lab RFID Library](https://github.com/queengooborg/Bambu-Lab-RFID-Library), GPL-3.0

Licensed under the GNU Affero General Public License v3.0, see [LICENSE](LICENSE).
