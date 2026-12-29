# Paxton Scribe

Reads Paxton Net2 and Switch2 fobs and cards with a Flipper Zero, shows the number and saves the
whole fob to the SD card. No extra hardware needed.

Made for the [Unleashed firmware](https://github.com/DarkFlippers/unleashed-firmware).

Not made or approved by Paxton. Use it only with fobs you own or may test.

> **Status:** tested on a Flipper with a fob simulated by a Proxmark3, not yet with a real fob.
> If you have one, please open an issue and say whether it worked.

| Start | Waiting for a fob |
|:---:|:---:|
| ![Start screen: Read, Saved and About](screenshots/start.png) | ![Read screen: hold the fob flat on the back of the Flipper](screenshots/read.png) |
| **The fob** | **Its memory** |
| ![Net2 card 69278870, UID CE129911, as EM4100 0004211C96; Back, Save, More](screenshots/fob.png) | ![Fob memory: UID, password, key and settings, one row for each page](screenshots/memory.png) |

The fob in the pictures is an example from the Proxmark3 project, not somebody's key.

## Install

Take the `.fap` from the latest run under [Actions](https://github.com/DarkFlippers/flipper-paxton-scribe/actions)
(GitHub asks you to log in for it) or [build it yourself](#build), and copy it to `apps/RFID` on the SD
card.

## Read

1. Open **Apps → RFID → Paxton Scribe** and choose **Read**.
2. Hold the fob flat on the back of the Flipper. The bar shows how much of it is heard.
3. The number appears, with the UID and, if the fob has one, its EM4100 ID.

From there **OK** saves the fob and **Right** opens More, with the export and all 8 memory pages.

| On the screen | What it means |
|---|---|
| **Hold the fob** | Nothing read yet. |
| **Hold still** | The fob answers. Keep it where it is, a read takes about a second. |
| **Weak signal** | Only some of the memory is heard. Slide the fob a little. |
| **Part missing** | One part of the memory does not come through. Slide the fob a little. |
| **Nothing read** | 10 seconds without a page. Slide the fob a little or turn it over. If that does not help, it is probably not a Paxton fob. |
| **Not a Paxton fob** | A 125 kHz tag that sends its number by itself, such as EM4100. Read it with the 125 kHz RFID app. |
| **No number found** | The fob was read, but its pages hold no Paxton number. They can still be saved. |

A Hitag 2 tag with another password ends at **Nothing read**: the Flipper does not hear the one
short answer such a tag gives.

## Saved fobs

Saved fobs are in `apps_data/paxton_scribe` on the SD card, as `.paxton` files. They are plain text
with the number and the 8 pages.

## Export as EM4100

This makes a key for the 125 kHz RFID app, where it can be emulated or written to a blank tag. It
holds **one number and nothing else**, so it is not a copy of the fob:

- Net2: the number on the screen.
- Switch2 user token: a second number stored in the token, not the one on the screen.
- Other Switch2 tokens have no such number, so there is no export.

The key works only on a reader that also accepts EM4100, and that can be switched off on a Paxton
reader.

The app does not emulate a Paxton fob.

## How it works

A Paxton fob is a Hitag 2 tag in password mode, and all of them have the same password. The app logs
in with it and reads the 8 pages.

The Flipper's receiver smooths the fast replies so much that only a change from 1 to 0 is always
visible. So every page is read twice, as it is and inverted. The first read shows the changes to 0,
the second the changes to 1, and the two have to alternate. A page counts once two readings in a row
agree on it.

## Build

Put this folder in `applications_user` of the Unleashed firmware and run `./fbt fap_paxton_scribe`.

Or use `ufbt` with the Unleashed SDK:

```
ufbt update --index-url=https://up.unleashedflip.com/directory.json --channel=dev
ufbt
```

`sh test/run.sh` tests the reading, the numbers and the files on a PC. It needs only `gcc`.

## Thanks

- [flipper-hitag2](https://github.com/ilionel/flipper-hitag2) by ilionel, for the idea to play the
  whole exchange from a script
- [Proxmark3](https://github.com/RfidResearchGroup/proxmark3), for the password, the number format
  and the simulated fob
- Screens made with [Ink](https://github.com/DarkFlippers/flipper-ink)
