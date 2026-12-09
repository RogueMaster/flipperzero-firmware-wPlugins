## Main changes
- Current API: 88.31
- Apps: Build tag (**8dec2026**) - **Check out more Apps updates and fixes by following** [this link](https://github.com/xMasterX/all-the-plugins/commits/dev)
- GUI: Add reusable `WheelInput` big-digit numeric picker module to firmware API
- SubGHz: Add manual frequency entry in Read Config (Debug) and frequency/modulation editing in Signal Settings
- NFC: Stop Opal, Myki and ITSO parsers crashing on a DESFire file that was not read (#1255) (by @Endika | PR #1255)
- SubGHz: Fix Signal Settings plugin failing to load ("Settings plugin is missing or outdated") by exporting `subghz_save_to_file` in the SubGHz app API
- NFC: **Fix "Lost the tag!" during MIFARE Classic reads when the card only recovers after being lifted** (by @mishamyte | PR #1257)
- NFC: **Fix "Don't move" lasting ~8 s on MIFARE Classic reads, and Bip cards never reaching their parser's read** (by @mishamyte | PR #1258)
- NFC: **Speed up MIFARE Classic reads when a key is wrong: a rejected key is tried once per sector, not on every block** (by @mishamyte | PR #1261 | Closes #1259)
## Other changes
- None yet.
