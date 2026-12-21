# Spool Reader for Bambu

Hold your Flipper Zero against a Bambu Lab filament spool and instantly see what's on it: **filament type and color name**, plus print and drying settings. No PC, no key files, no setup.

## What it shows

- Filament type and official color name, for example **PLA Matte / Apple Green**
- Color hex code and spool weight
- Nozzle temperature range and drying temperature and time
- More page: material and variant IDs, diameter, filament length, production date and tag UID

## How to use

1. Open the app
2. Hold the back of the Flipper against the RFID tag on the side of the spool, near the hub
3. The result appears in about a second. Press **OK** to scan the next spool, **Right** for more details

## How it works

Bambu Lab spools carry a MIFARE Classic 1K tag whose sector keys are derived from the tag's UID. The app derives the keys on the Flipper, reads the data blocks and looks the filament up in a built-in catalog of more than 340 Bambu Lab filament colors, generated from Bambu Studio's official color list. Colors that aren't in the catalog are still shown with their type and an approximate color name.

The app only reads tags. It never writes to or clones them.

## Credits

- Tag format and key derivation documented by the [Bambu Research Group RFID Tag Guide](https://github.com/Bambu-Research-Group/RFID-Tag-Guide)
- Color catalog from [Bambu Studio](https://github.com/bambulab/BambuStudio) (AGPL-3.0)
- Older colors verified against the [Bambu Lab RFID Library](https://github.com/queengooborg/Bambu-Lab-RFID-Library)

This is an unofficial community app and is not affiliated with or endorsed by Bambu Lab.
