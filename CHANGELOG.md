## Main changes
- Current API: 88.33
- Apps: Build tag (**11dec2026p2**) - **Check out more Apps updates and fixes by following** [this link](https://github.com/xMasterX/all-the-plugins/commits/dev)
- GUI: Add reusable `WheelInput` big-digit numeric picker module to firmware API
- SubGHz: Add manual frequency entry in Read Config (Debug) and frequency/modulation editing in Signal Settings
- SubGHz: Add **PPA** and **PPA Static** protocols with Add Manually support (28-bit static / 56-bit dynamic)
- NFC: Stop Opal, Myki and ITSO parsers crashing on a DESFire file that was not read (#1255) (by @Endika | PR #1255)
- SubGHz: Fix Signal Settings plugin failing to load ("Settings plugin is missing or outdated") by exporting `subghz_save_to_file` in the SubGHz app API
- NFC: **Fix "Lost the tag!" during MIFARE Classic reads when the card only recovers after being lifted** (by @mishamyte | PR #1257)
- NFC: **Fix "Don't move" lasting ~8 s on MIFARE Classic reads, and Bip cards never reaching their parser's read** (by @mishamyte | PR #1258)
- NFC: **Speed up MIFARE Classic reads when a key is wrong: a rejected key is tried once per sector, not on every block** (by @mishamyte | PR #1261 | Closes #1259)
- Desktop: **Free 12 KB of flash by loading the level-up animations from the SD card** (by @mishamyte | PR #1263 | Closes #1262)
- NFC: **Fix MIFARE Classic emulation reads failing on the first try: encrypted replies are no longer cut short** (by @mishamyte | PR #1269 | Fixes #1267)
- NFC: **Save emulation sessions as Proxmark3 `.trace` files, including the reader frames the card leaves unanswered (HALT or REQA to a halted card, 40(7) probes)** (NFC > Debug > Emu Trace, while Debug is on) (by @mishamyte | PR #1266, #1274, #1277 | Closes #1265, #1273, #1276)
- NFC: **Fix card emulation not being heard by some readers on some Flippers: softer load modulation** (by @mishamyte | PR #1272 | Fixes #1270)
- NFC: **Fix FeliCa emulation leaving the NFC chip on factory defaults until reboot** (by @mishamyte | PR #1272 | Fixes #1271)
## Other changes
- None yet.
