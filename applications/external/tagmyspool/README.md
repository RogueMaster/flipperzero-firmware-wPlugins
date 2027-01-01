# TagMySpool for Flipper Zero

Use your Flipper Zero as a Bluetooth NFC reader and writer for the TagMySpool phone app. It lets the phone app read and write every filament tag format it supports, including Creality CFS tags (MIFARE Classic 1K), which iPhones cannot access on their own.

## How to use

1. Install this app on the Flipper and turn on Bluetooth in Settings.
2. Close the Flipper mobile app. The Flipper talks to one phone app at a time.
3. In TagMySpool, open Settings, then External NFC Reader, and scan.
4. Connect to your Flipper and enter the code it shows.
5. Read or write a tag in TagMySpool and hold the tag against the back of the Flipper.

You do not need to open this app yourself. TagMySpool starts it when it connects.

## Good to know

- Works with the official firmware.
- Tag data comes from the phone. Nothing is stored on the Flipper.
- Supported tags: MIFARE Classic 1K, NTAG213, NTAG215, NTAG216 and ISO 15693 (ICODE SLIX, SLIX2).

## Build from source

Install [uFBT](https://pypi.org/project/ufbt/), then run `ufbt` in this folder. The app is written to `dist/tagmyspool.fap`. Build it with the SDK that matches your firmware version.
