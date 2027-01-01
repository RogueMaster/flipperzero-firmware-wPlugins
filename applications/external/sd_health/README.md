# SD Card Health

**A Flipper Zero app that checks your SD card.** It finds fake-capacity cards,
shows what is using your space, finds broken or outdated apps, tests read
and write speed, and tidies the card with **Card Doctor**.

Created by **[NoFussIT](https://nofussit.co.za)**.

![Menu](screenshots/2_menu.png)

## Features

| Check | What it does | Writes to the card? |
|---|---|---|
| **Full check** | Runs the checks below in a row and gives the card a **health score out of 100** with a grade from A to F. Which checks it runs is set in **Settings > Full check setup** | See each check |
| **Card info** | Maker, product name, serial, date, size, format, plus warning signs of a fake card. Also shows the firmware version and free RAM | No |
| **Space usage** | Biggest folders and files, space lost to cluster size, and what size card to buy as a replacement | No |
| **Browse space** | Open any folder and see how much space each item inside uses, biggest first | No |
| **App check** | Checks every `.fap` app: corrupt, outdated ("update app" prompt), or needs newer firmware | No |
| **Fake capacity test** | Finds the card's real size. **Quick** tests about 95 spots, **Deep** about 380. Every spot is backed up and restored | Briefly (restored and verified) |
| **Read scan** | Reads 1,024 spots across the card and times each one | No |
| **Speed test** | Writes, reads back and deletes a 4 MB test file, then times random 4 KB reads | Temporary file only |
| **Card Doctor** | Finds crowded folders, twin folders, broken links, files in the wrong app folder, PC-only files, old firmware updates and leftover `.git` folders | No |
| **Fix twin folders** | Moves twin folders that Card Doctor proved are exact copies into the Doctor bin | Moves folders (undo any time) |
| **Doctor bin** | Puts the moved copies back, or deletes them for good | Only when you choose |

Every result gets a summary screen and the LED flashes green, yellow or red. Press **Details**
for the full report. Results are saved to `apps_data/sd_health/report.txt`.

### Card Doctor

Card Doctor walks every folder on the card (about 6 minutes for 40,000 files) and reports:

- **Crowded folders**: 700 items or more. On some cards a folder breaks once the Flipper
  grows it past about 900 items: later files can't be read and new ones fail. Keep each
  folder under 800 by splitting it into subfolders.
- **Unreadable folders**: folders that give a read error part-way through.
- **Twin folders**: the same folder saved twice under names that differ only by spaces,
  underscores, dashes or case (for example `Key Finder` and `KeyFinder`). Each pair is
  compared file by file with MD5. Folders in `apps` and `apps_data` are skipped, because
  apps choose those names.
- **Broken links**: Sub-GHz remote maps, Sub-GHz playlists, infrared remote maps and
  favourites that point at files that no longer exist.
- **In the wrong app**: for example `.ir` files inside `subghz`.
- **PC-only files**: PDFs, pictures, archives and programs the Flipper can't use.
- **Old firmware updates**: leftover update packages in `/update`.
- **Leftover `.git` folders** from downloaded packs.

**Fix twin folders** only touches pairs where every file in one folder is a byte-for-byte copy
of a file in the other. It checks each pair again just before moving it, keeps the name
without spaces, and moves the copy into the hidden `.doctor_bin` folder. Nothing is
deleted. **Doctor bin** puts everything back or empties the bin, after asking first.
Card Doctor never deletes, moves or changes anything by itself. Hidden folders (`.name`) are
not checked.

### Card history

Every result is saved against the card's serial number in `apps_data/sd_health/history.txt`.
**Card history** shows when the card was first tested and how its score, write, read and random
read speeds have changed, so you can spot a card that is wearing out. It uses the Flipper's
clock, so set the date in the Flipper's settings first.

### Sharing results with a phone

| Method | What the phone needs | What it gets |
|---|---|---|
| **Share by QR code** | Any camera app | A short summary (score, each check's result, speeds) |
| **Share by NFC** | NFC switched on (most Android phones, iPhone XS and newer) | The full summary as an NFC text record. Hold the phone to the back of the Flipper |
| **Bluetooth** | The official Flipper mobile app | Any file: open `apps_data/sd_health/summary.txt` (or `report.txt`) in the app's file manager and share it |

Each share also writes the latest summary to `apps_data/sd_health/summary.txt`. While NFC
sharing is on, the Flipper emulates an NTAG216 tag holding one NDEF text record. The tag is
read-only to the phone and stops when you press Back.

### Settings

Vibration, LED on result and splash screen, plus **Full check setup**, which switches each check
in Full check on or off.

**The fake capacity test is off in Full check by default**, because it writes to the card.
Full check shows a warning every time it starts without it, the result screen says
"Fake test was off", and the details list every skipped check. A fake card can still score
well without the fake test, so turn it on (Quick or Deep) when you want a complete check.
The fake test can always be run on its own from the menu.

Settings are saved to `apps_data/sd_health/settings.txt`.

## How the fake capacity test works

Fake cards claim to be bigger than they are (for example "64 GB" when they really hold 16 GB).
Data written past the real size is lost or overwrites older files, so apps and files turn up
corrupt.

The test goes below the filesystem:

1. It unmounts the SD card so nothing else touches it.
2. It picks 48 spots spread evenly across the card and copies each one (512 bytes) into RAM.
3. It writes a unique marker into each spot, then reads them all back. A spot that lost its
   marker, or whose marker turned up at a lower address (wrap-around), is past the real size.
4. It writes the original data back and checks it.
5. If any spots failed, a second round narrows down where the real storage ends.

Quick mode uses 48 spots per round. Deep mode uses 192 per round for a more exact real size,
processed 48 at a time so it needs no more memory than Quick.
6. It remounts the card.

No files are moved or created. **Keep the card in and the Flipper powered until it finishes.**

## Screenshots

| | |
|---|---|
| ![Score](screenshots/4_result.png) | ![Browse](screenshots/7_browse.png) |
| ![History](screenshots/8_history.png) | ![QR](screenshots/9_qr.png) |
| ![NFC](screenshots/10_nfc.png) | ![Settings](screenshots/11_settings.png) |
| ![Full check setup](screenshots/12_full_setup.png) | ![Full check warning](screenshots/13_full_warning.png) |
| ![Progress](screenshots/3_progress.png) | ![Confirm](screenshots/5_confirm.png) |
| ![Splash](screenshots/1_splash.png) | ![About](screenshots/6_about.png) |
| ![Card Doctor](screenshots/14_doctor_menu.png) | ![Card Doctor running](screenshots/15_doctor_progress.png) |
| ![Card Doctor result](screenshots/16_doctor_result.png) | ![Fix twin folders](screenshots/17_doctor_fix.png) |
| ![Doctor bin](screenshots/18_doctor_bin.png) | |

## Compatibility

* Flipper Zero (f7 hardware). This is the only Flipper Zero hardware, so every Flipper Zero is covered.
* Built with standard SDK calls only, all checked against the **official firmware** SDK. Works on
  official, Momentum, Unleashed, RogueMaster and other forks.
* A `.fap` must match the firmware's API version. Ready-made builds are in `release/`:
  * `sd_health_ofw_api88.2.fap`: official firmware 1.5.x (API 88.x)
  * `sd_health_momentum_api87.1.fap`: Momentum dev (API 87.x)
* For any other firmware, build it against that firmware's SDK (below).

## Building

```sh
uv tool install ufbt          # or: pip install ufbt
ufbt update --channel=release # official firmware SDK
# Momentum: ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=dev
ufbt                          # builds dist/sd_health.fap
ufbt launch                   # builds, installs and runs on a connected Flipper
```

## Credits

Made by **NoFussIT**, https://nofussit.co.za

Licensed under the MIT licence (see `LICENSE`).

QR codes are made with [QR Code generator library](https://github.com/nayuki/QR-Code-generator)
by Project Nayuki (MIT licence), included in `lib/qrcodegen`.
