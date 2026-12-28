# Original Flipper Zero artwork

- `DolphinDone_80x58.png` is used on Welcome.
- `DolphinWait_59x54.png` is used on Unlocking.

Both original images come from the [Flipper Zero Firmware 1.5.1 repository](https://github.com/flipperdevices/flipperzero-firmware/tree/1.5.1/assets/icons/Dolphin) and are distributed under the upstream GPL-3.0 license provided here. The packed 1-bit asset preserves thin strokes when scaled for the display. The firmware extracts it from the FAP at launch.

The packed asset is included in the project. To regenerate it from the PNGs, install Pillow and run `python tools/pack_dolphin_art.py` from the project root.
