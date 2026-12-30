# Flappy Tag

An original, native Flipper Zero arcade game built with the official Furi/GUI SDK. Tap OK to flap, dodge the pipes, beat your high score, and unlock/equip bird tags.

> **Source note:** This repository contains a clean-room implementation. The supplied `flappy_tag.fap` was a compiled ELF binary and did not include its original C source. This code is a new implementation of the game's general idea, not the recovered original source.

## Features

- Flappy-style arcade game with increasing difficulty
- Title, pause, game-over, high-score, and tag-selection screens
- Persistent high score and unlocked/equipped tags
- No third-party runtime libraries
- Native `.fap` build using uFBT

## Build

Install Python 3 and the official uFBT builder, then open this directory in PowerShell:

```powershell
python -m pip install --user ufbt
ufbt fap_flappy_tag
```

The build output is `%USERPROFILE%\.ufbt\build\flappy_tag.fap`. To place a copy in this repository:

```powershell
New-Item -ItemType Directory -Force dist | Out-Null
Copy-Item "$env:USERPROFILE\.ufbt\build\flappy_tag.fap" "dist\flappy_tag.fap" -Force
```

## Install on a Flipper Zero

Copy `dist\flappy_tag.fap` to `/ext/apps/Games/` on the Flipper's SD card with qFlipper, then open **Apps → Games → Flappy Tag**. For a connected device, `ufbt launch` builds, uploads, and starts the app.

## Controls

| Screen | Controls |
| --- | --- |
| Menu | Up/Down selects; OK opens |
| Playing | OK flaps; Back pauses |
| Paused | OK resumes; Back returns to menu |
| Tags | Up/Down selects; OK unlocks or equips; Back returns |
| Game over | OK retries; Back returns to menu |

## Screenshots

These unedited PNGs were saved from qFlipper's live screen stream while the supplied FAP was running on the connected Flipper Zero:

### Menu

![Flappy Tag menu on Flipper Zero](screenshots/menu.png)

### Nametags

![Flappy Tag nametag selector on Flipper Zero](screenshots/nametags.png)

### Game over

![Flappy Tag game-over screen on Flipper Zero](screenshots/game-over.png)

The uploaded FAP did not include its original source. The screenshots therefore document that supplied build; this clean-room source implementation may differ in appearance and behavior.

## License

The new source code in this repository is licensed under the MIT License; see [LICENSE](LICENSE).
