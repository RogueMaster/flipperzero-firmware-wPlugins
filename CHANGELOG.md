## Main changes
- Current API: 88.35
- Apps: Build tag (**12dec2026**) - **Check out more Apps updates and fixes by following** [this link](https://github.com/xMasterX/all-the-plugins/commits/dev)
- GUI: Add reusable `WheelInput` big-digit numeric picker module to firmware API
- SubGHz: Add manual frequency entry in Read Config (Debug) and frequency/modulation editing in Signal Settings
- SubGHz: Add **PPA** and **PPA Static** protocols with Add Manually support (28-bit static / 56-bit dynamic)
- SubGHz: Add Manually: add **KL: Pecinin**, **KL: Rosh** and **KL: Rossi** (moved to Gate Openers in the supported systems list)
- SubGHz: Add Manually: **Security+2.0** no longer reports success when the key could not be created
- SubGHz: Add Manually: key generators no longer crash if the protocol transmitter can't be created, and no longer leave a freed transmitter behind (by @kwaadrat | PR #1251 | Fixes #1160)
- NFC: Stop Opal, Myki and ITSO parsers crashing on a DESFire file that was not read (#1255) (by @Endika | PR #1255)
- NFC: Stop the SmartRider parser crashing on a concession type it has no name for (by @Endika | PR #1256)
- NFC: Stop the NDEF parser crashing on a SLIX card with no data to read (by @Endika | PR #1260)
- SubGHz: Fix Signal Settings plugin failing to load ("Settings plugin is missing or outdated") by exporting `subghz_save_to_file` in the SubGHz app API
- NFC: **Fix "Lost the tag!" during MIFARE Classic reads when the card only recovers after being lifted** (by @mishamyte | PR #1257)
- NFC: **Fix "Don't move" lasting ~8 s on MIFARE Classic reads, and Bip cards never reaching their parser's read** (by @mishamyte | PR #1258)
- NFC: **Speed up MIFARE Classic reads when a key is wrong: a rejected key is tried once per sector, not on every block** (by @mishamyte | PR #1261 | Closes #1259)
- Desktop: **Free 12 KB of flash by loading the level-up animations from the SD card** (by @mishamyte | PR #1263 | Closes #1262)
- NFC: **Fix MIFARE Classic emulation reads failing on the first try: encrypted replies are no longer cut short** (by @mishamyte | PR #1269 | Fixes #1267)
- NFC: **Save emulation sessions as Proxmark3 `.trace` files, including the reader frames the card leaves unanswered (HALT or REQA to a halted card, 40(7) probes)** (NFC > Debug > Emu Trace, while Debug is on) (by @mishamyte | PR #1266, #1274, #1277 | Closes #1265, #1273, #1276)
- NFC: **Fix card emulation not being heard by some readers on some Flippers: softer load modulation** (by @mishamyte | PR #1272 | Fixes #1270)
- NFC: **Fix FeliCa emulation leaving the NFC chip on factory defaults until reboot** (by @mishamyte | PR #1272 | Fixes #1271)
- BLE: Export GATT client procedures to apps (by @jgalea | PR #1228)
- CLI: **Fix the USB link taking nothing more until a replug when a host sends data while DTR is low** (by @mishamyte | PR #1284)
- NFC: **MIFARE Classic emulation saves MFKey nonces for the plain auths a reader makes with keys the dump lacks** (to .mfkey32.log when emulation stops; MFKey needs two tries per key); a companion app can ask over RPC (DataExchange "mfc_emulation_log") for an emulation's nonces, and how many of the reader's auths each sector key passed, failed or failed nested, in .mfc_emulation.log instead (by @mishamyte | PR #1285)
- NFC: **A companion app can follow a MIFARE Classic emulation's reader auths as they happen, and read the UID, ATQA and SAK of a card held to the Flipper, over RPC** (DataExchange "mfc_emulation_live" and "read_uid") (by @mishamyte | PR #1285)
## Other changes
- NFC: **RPC exit answers once emulation has saved its files (the shadow and .mfc_emulation.log), so a companion app can read them right after** (by @mishamyte | PR #1285)
<br><br>
