# SD Card Health

Check your Flipper's SD card. Find fake cards, see what uses your space, find broken apps, test speed, tidy up with Card Doctor and share the results with your phone.

Made by NoFussIT (https://nofussit.co.za).

## Checks

- **Full check**: runs the checks in a row and gives the card a health score out of 100 with a grade from A to F. Choose which checks it runs in Settings, Full check setup. The fake capacity test is off by default because it writes to the card, and Full check warns you while it is off.
- **Card info**: maker, product name, serial number, date, size and format, plus warning signs of a fake card. Also shows firmware version and free RAM.
- **Space usage**: biggest folders and files, space lost to cluster size, and the best size for a replacement card.
- **Browse space**: open any folder to see how much space each item inside it uses, biggest first.
- **App check**: finds apps that are corrupt, outdated (they ask for an update), or need newer firmware.
- **Fake capacity test**: finds the card's real size. Quick mode tests about 95 small spots across the card, Deep mode about 380. Each spot is backed up, marked, read back, then restored and checked.
- **Read scan**: reads 1024 spots across the whole card and times each one. Read-only.
- **Speed test**: writes, reads back and deletes a 4 MB test file, then times random 4 KB reads.
- **Card Doctor**: finds crowded folders (which can break on some cards past about 900 items), unreadable folders, twin folders saved twice under slightly different names, broken links in remote maps, playlists and favourites, files in the wrong app folder, PC-only files, old firmware updates and leftover .git folders. Read-only.
- **Fix twin folders**: moves twin folders that are proven byte-for-byte copies into a Doctor bin. Nothing is deleted.
- **Doctor bin**: put the moved copies back, or delete them for good.

## History and sharing

- **Card history**: every result is remembered per card, with score and speed trends, so you can spot a card that is wearing out.
- **Share by QR code**: shows a short summary for any phone camera to scan.
- **Share by NFC**: the Flipper acts as an NFC tag holding the summary. Hold a phone to its back to read it.
- The full summary is also saved to apps_data/sd_health/summary.txt, which the Flipper mobile app can share over Bluetooth.

Each result opens on a summary screen and the LED flashes green, yellow or red. Press Details for the full report. Results are saved to apps_data/sd_health/report.txt. Vibration, LED and the splash screen can be changed in Settings.

## About the fake capacity test

Fake cards claim to be bigger than they are. Files stored past the real size get lost or overwrite older files, so apps and files turn up corrupt.

The test unmounts the card while it runs, so nothing else can touch it. No files are moved or created. Only the tested spots are touched, and each one is restored and checked. **Keep the card in and the Flipper powered until it finishes.**

## Source

https://github.com/NoFussIT/sd_health
