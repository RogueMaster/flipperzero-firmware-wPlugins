# ITF Barcode for Flipper Zero

Generates Interleaved 2 of 5 (ITF) barcodes of up to 14 digits on the Flipper Zero screen, ready to be read by a scanner.

| Keypad | Barcode | Odd digit count |
|:---:|:---:|:---:|
| ![Keypad](screenshots/keypad.png) | ![Barcode](screenshots/barcode.png) | ![Odd digit count warning](screenshots/odd_digits.png) |

## Features

- On-screen keypad. Leading zeros are kept.
- The barcode appears automatically at 14 digits, or earlier with **Generar**.
- ITF needs an even number of digits. With an odd count, the app offers to prepend a 0.
- Bars are drawn on whole pixels, with a quiet zone of at least 10 narrow bars on each side.
- The backlight stays on while the barcode is shown.

The app interface is in Spanish.

## Controls

| Screen | Button | Action |
|---|---|---|
| Keypad | Arrows / OK | Move / press the selected key |
| Keypad | Back | Exit |
| Keypad | Hold Back | Clear all digits |
| Barcode | Back | Return to the keypad, keeping the number |

## Build and install

You need [ufbt](https://pypi.org/project/ufbt/) with an SDK that matches the firmware on your Flipper. Connect it over USB, close qFlipper and run:

```bash
ufbt launch
```

This builds the app, copies it to `apps/Tools` on the SD card and starts it. The compiled file is `dist/itf_barcode.fap`.

Tested on Unleashed `unlshd-099e` (API 88.44). `41731101435503` was read correctly from the screen with a phone scanner app. Other firmware has not been tested.

## Scanning tips

- Enable **ITF / Interleaved 2 of 5** in your scanner app; some have it off by default.
- With 6 digits or more, narrow bars are 1 pixel wide. If the scanner struggles, try different distances.

## Tests

The encoder (`itf_encoder.c`) does not depend on the Flipper SDK, so it can be tested on a PC:

```bash
gcc -Wall -Wextra -I. tests/test_itf_encoder.c itf_encoder.c -o tests/test_itf_encoder
./tests/test_itf_encoder
```

## License

[MIT](LICENSE)
