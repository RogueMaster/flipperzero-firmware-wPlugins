## Main changes
- Current API: 88.41
- Apps: Build tag (**24dec2026p2**) - **Check out more Apps updates and fixes by following** [this link](https://github.com/xMasterX/all-the-plugins/commits/dev)
- iButton: **Fix some RW1990.1 blanks never getting written: Write ID stayed on "Writing ID" when the blank reset mid-write** (by @mishamyte | PR #1314, #1325 | Fixes #1143)
- Main Menu: **Add optional Snowfall holiday style plugin with falling snow, twinkling garland, tree, gifts and app icons** (Settings > Main Menu > Style) (by @ANTONiO-eagle | PR #1315)
- iButton: **Erase TM01x blanks locked as Cyfral or Metakom (Extra Actions > Erase TM01x)** (by @mishamyte | PR #1316, #1318, #1319, #1320)
- iButton: **Write DS1990 keys onto Arctic Bear blanks** (by @mishamyte | PR #1317)
- iButton: **Write Cyfral and Metakom keys onto RW057CM blanks, and Cyfral keys onto RW057C+ and RW23 blanks** (by @mishamyte | PR #1321, #1331)
- iButton: **Write generic Dallas keys (unknown family codes) onto TM01x blanks** (by @mishamyte | PR #1322)
- iButton: **Rework blank type handling, take only the memory a key needs, stop DS1996 reads and Write Copy from freezing the system, and never show the previous key as a new read** (by @mishamyte | PR #1325 | Closes #1324)
- iButton: **Read Dallas keys that do not answer Search ROM** (by @mishamyte | PR #1328 | Fixes #1327)
- Desktop: **Add three dolphin animations: door reader and Miata at the gate (levels 2-3), bolt thrown in the Zone (level 3)** (by @mishamyte | PR #1329)
- NFC: **Fix EMV tags shorter than expected being read past their end** (by @Endika & @mishamyte | PR #1334)
- NFC: **Fix endless EMV reads, an empty card shown when the first command fails, and transaction fields running together** (by @mishamyte | PR #1336 | Fixes #1335)
- NFC: **Fix crashes on empty card replies and on saving some DESFire cards, DESFire cards opening with missing data after losing contact, and bank cards opening without a number when lost at the start of a read** (by @mishamyte | PR #1340 | Fixes #1337, #1338 & #1339)
- NFC: **Fix `nfc dump` in the CLI rebooting on bank cards and Texkom keys, and read the contents of DESFire record files** (by @mishamyte | PR #1347 | Fixes #1345 & #1346)
- NFC: **Fix `nfc dump` in the CLI always failing on ISO15693 tags other than SLIX and showing no error when the file cannot be saved, small card files shown as saved when the SD card is full, and the app getting stuck after a failed save** (by @mishamyte | PR #1350 | Fixes #1348 & #1349)
- Desktop: **Keep the built-in TV animation out of the draw while the SD card has animations for the current mood and level, so it is no longer mixed into custom playlists** (by @mishamyte | PR #1351 | Fixes #1264)
- SubGHz: **Free 8 KB of RAM when Bin RAW is switched off in Read (unless old signals are deleted automatically), vibrate when Bin RAW is on but there is no memory to capture** (by @mishamyte | PR #1352 | Fixes #1323)
- SubGHz: **Fix a possible crash when leaving Frequency Analyzer right after saving a frequency** (by @jtpydk5gyh-alt | PR #1342)
- NFC: **Answer readers up to 19 us sooner in emulation, by dropping a chip read on every NFC event whose result was never used** (by @mishamyte | PR #1356 | Fixes #1279)
- HID: **Vibrate once when USB Keyboard & Mouse or Bluetooth Remote fails to send a report** (by @jtpydk5gyh-alt | PR #1344)
- HID: **Fix keys and mouse buttons staying pressed after Push To Talk and BadUSB, Push To Talk showing the wrong mute state, and wrong Bluetooth HID Information** (by @mishamyte | PR #1360 | Fixes #1357)
- NFC: **Fix supported card parsers missing when another file, such as `.DS_Store`, is in their folder** (by @mishamyte | PR #1360 | Fixes #1358)
- Apps: **`Remote Analyzer` - add option to save decoded keys as `.sub` files**
## Other changes
- System: **Expand random name generator with more words and themed pairs**
- System: **Report a plugin folder that cannot be opened as an error, and skip plugins without an entry point instead of crashing on them** (by @jtpydk5gyh-alt | PR #1341)
<br><br>
