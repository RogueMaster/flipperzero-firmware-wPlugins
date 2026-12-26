# How it works

Back to [[Claude Viewer]]

The Flipper has no internet, so the work is split in two:

1. `helper.py` runs on the computer and asks Claude Code for `/usage`. This costs no tokens.
2. It writes the numbers to a file on the Flipper's SD card, over USB or, from helper 1.2, Bluetooth.
3. The app reads that file and draws the screen.

## Files in the repo

| File | Job |
|---|---|
| `claude_viewer.c` | The app: screen, buttons, buzzes |
| `usage.c`, `usage.h` | Read the numbers file and format times |
| `helper.py` | The computer side |
| `application.fam` | App name, version and category |
| `tests/` | Tests for the helper and for `usage.c` |
| `docs/description.md` | Longer description of the app |
| `docs/index.html` | The website, published by GitHub Pages from `main` |

## Files on the Flipper

| Path | Job |
|---|---|
| `/ext/apps/Tools/claude_viewer.fap` | The app |
| `/ext/apps_data/claude_viewer/usage.txt` | The latest numbers |
| `/ext/apps_data/claude_viewer/refresh` | Exists while the app is asking for an update |
| `/ext/apps_data/claude_viewer/never_dim` | Exists while never dim is on (app 1.1) |

## The numbers file

Example with made-up values:

```
plan max
updated 1798226400
spent 7.00 EUR
limit 5-hour 37 1798234200
limit Week 9 1798804800
end
```

- A `limit` line holds the name, the percentage and the reset time. A reset time of 0 means not started.
- Up to three limits fit on the screen.
- Times are converted to the Flipper's clock, because that clock has no time zone.
- The helper writes a new file and then swaps it in, so the app never reads half a file.

## Timing

| What | When |
|---|---|
| Helper gets new numbers | Every 5 minutes, or 1 minute after a Claude Code problem |
| Helper looks for an update request | Every 3 seconds |
| App reads the file | Every 3 seconds, or every second while updating |
| App gives up on an update | After 20 seconds, with "No answer." |
| App shows how old the numbers are | From 11 minutes, which is two missed updates |

Plugging the Flipper in also triggers a send.

## Buttons

- **Up**, held for 3 seconds: update now
- **Down**: turn never dim on or off (app 1.1)
- **Left**: show or close the about page (app 1.2)
- **OK**: show or close the page about getting the helper
- **Back**: close the open page, or the app

## Bluetooth

New in helper 1.2. It works with older versions of the app too, because the app only reads the file.

- At the start the helper asks: USB or Bluetooth. Enter means USB.
- `--wireless` chooses Bluetooth without asking. `--once` and `--plain` never ask, and use USB without it.
- When Bluetooth is chosen, a plugged-in cable is not used.
- It uses the Flipper's own Bluetooth serial service, the same one as its phone app. The messages are protobuf.
- It needs the package `bleak`, which goes into its own folder: `~/.claude-viewer-helper`.
- On Linux, the helper asks to pair in the settings first. If that fails, it can pair by itself, with `p` or `--pair`. It talks to BlueZ over D-Bus. macOS never shows this.
- On Windows, the helper always pairs by itself, and again with `--pair`. If a program connects to a Flipper that is not paired, Windows shows a message to set it up, and that pairing fails as soon as the program disconnects.
- On Windows, the helper does not look for the Flipper, but goes straight to the paired one. Windows connects to it by itself, and a connected Flipper cannot be found.
- Windows lets only one program use the Flipper's serial service. A dropped connection stays reserved until the helper releases it.
- The connection stays open, because it is slow to make.
- With more than one Flipper nearby, it uses the strongest signal.

## Differences between systems

- macOS and Linux use the USB port without extra packages.
- Windows needs `pyserial`, which the helper offers to install. Its USB and keyboard code is separate, so it needs its own test. See [[Testing]].
- macOS stops programs that use Bluetooth if the app that started them never declared it. The Claude app is one of those, so start the helper in the Terminal app of macOS.

## Known limits

- Claude Code calls the data experimental. A change there may need a new helper.
- The remaining credit balance is not reported, so it is not shown.
- On a Pro plan, weekly limits for single models are left out.
- The free plan does not work.

## Privacy

The helper never sees the Claude login. Only the plan name, percentages, times and credits spent go to the Flipper.
