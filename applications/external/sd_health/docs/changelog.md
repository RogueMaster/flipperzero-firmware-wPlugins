## v1.1
- New: Card Doctor looks for crowded folders, unreadable folders, twin folders, broken links in remote maps, playlists and favourites, files in the wrong app folder, PC-only files, old firmware updates and leftover .git folders
- New: Fix twin folders moves exact copies (checked with MD5) into a Doctor bin
- New: Doctor bin puts moved copies back or deletes them for good
- New: Card Doctor can run as part of Full check (on by default, read-only)

## v1.0
- First public release
- New: Full check now ends with a health score out of 100 and a grade from A to F
- New: Browse space opens any folder to show how much space each item inside it uses
- New: Card history remembers every result per card and shows score and speed trends
- New: Share by QR code shows a short summary for any phone camera to scan
- New: Share by NFC turns the Flipper into an NFC tag holding the summary for a phone to tap
- New: summary.txt in apps_data/sd_health for the Flipper mobile app to share over Bluetooth
- New: Deep mode for the fake capacity test (about 380 spots instead of about 95)
- New: random 4 KB read speed in the speed test
- New: Settings for vibration, LED and splash screen
- New: Full check setup page to choose which checks Full check runs. The fake capacity test is off by default because it writes to the card, and Full check warns while it is off
- New: the LED flashes green, yellow or red on each result
- Clear saved data now also clears card history

## v0.2 (pre-release)
- New look: splash screen, icon menu, animated progress and result summary screens
- New: Space usage with biggest folders and files and a replacement card suggestion
- New: App check finds corrupt, outdated and too-new apps
- New: firmware and memory info on the Card info screen
- New: Clear saved reports and an About screen

## v0.1 (pre-release)
- First test build: card info, fake capacity test, read scan, speed test and saved reports
