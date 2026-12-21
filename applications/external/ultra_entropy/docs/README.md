## Hardware random numbers from your Flipper

Ultra Entropy collects noise from the physical sources inside a Flipper Zero, checks every source on the fly with the NIST SP 800-90B health tests, mixes them in a SHA-256 pool and gives you random data: as a byte stream over USB, as a file on the SD card, or as a key, password, diceware phrase, die roll or yes/no answer right on the screen.

## Sources

- **STM32WB55 hardware RNG**: the only source with entropy credit by default
- Mixed in as a safety net, with no credit until they are assessed on a real device: CPU cycle jitter, Sub-GHz radio noise (CC1101 demodulator edges and RSSI, receive only), ADC noise, IR receiver timings
- Optional boards, found automatically: a **Geiger counter** board with its pulse output on pin A7, and the official **Wi-Fi Developer Board** (ESP32-S2) running the firmware from the app's repository

The screen shows every source with its health state: ok, failed and waiting for a retry, disabled after three failures, or no board.

## Outputs

- **USB stream** on a second virtual COM port (the CLI and qFlipper keep working), ready for `rngd` on Linux
- **SD card file** of 1, 16 or 128 MB
- **Raw dump** of 1,000,000 samples of any single source, for the NIST `ea_non_iid` entropy assessment
- **Key**: 256-bit hex, 128-bit hex, 256-bit Base32 or Base64
- **Password**: 12, 16, 20, 24 or 32 printable ASCII characters
- **Diceware**: 4 to 8 words from the EFF large word list, or your own list in `apps_data/ultra_entropy/wordlist.txt`
- **Dice**: D2, D4, D6, D8, D10, D12, D20, D100
- **Yes / No**

Screen results use rejection sampling, so no character, word or face is favoured, and show how many bits of entropy they hold. Press OK for a new one; Back clears it from the screen and from memory.

## Modes

**TRNG**: bytes come straight from full-entropy 256-bit pool blocks. **DRBG**: HMAC_DRBG (SP 800-90A) reseeded from the pool, for higher speed. Self-tests with known answers run at every start, and output is blocked if they fail.

## Notes

The radio only listens. While the app is open, the CC1101 receiver and the ADC are on, which uses some battery; set Radio to Off to save it. The word list is the EFF large word list (CC BY 3.0 US).
