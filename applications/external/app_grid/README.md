# <img src="docs/icon.svg" width="28" height="28" alt=""> App Grid

**English** · [简体中文](README.zh-CN.md)

**Tired of searching for apps?**

[**Live demo**](https://grid.liuu.org/?lang=en) · [**Download .fap**](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid.fap) · [Install](#install) · [Build](#build) · [MIT](LICENSE)

## Pick a layout

Click a preview to try one of the five layouts. Your pinned apps come first, followed by the five you used most recently.

| Preview | Layout |
| --- | --- |
| <a href="https://grid.liuu.org/?lang=en#icons"><img src="docs/icons.png" width="192" alt="Clock selected in the top row of pinned apps"></a> | **Icons** · 5 × 2<br>Large icons. Each section starts on a new row. |
| <a href="https://grid.liuu.org/?lang=en#compact"><img src="docs/small.png" width="192" alt="A compact grid of 36 icons"></a> | **Compact** · 9 × 4<br>Scan up to 36 icons at once. Folders share rows. |
| <a href="https://grid.liuu.org/?lang=en#list"><img src="docs/list.png" width="192" alt="Four pinned apps listed by name, with Clock highlighted"></a> | **List** · 4 rows<br>Read app names when the icons look alike. |
| <a href="https://grid.liuu.org/?lang=en#cover"><img src="docs/cover.png" width="192" alt="A large Clock icon with two smaller icons on each side"></a> | **Cover** · One app in focus<br>Flip left or right through oversized icons. |
| <a href="https://grid.liuu.org/?lang=en#shelf"><img src="docs/shelf.png" width="192" alt="Tools enlarged between the Sub-GHz and USB rows"></a> | **Shelf** · One row per section<br>See nearby folders above and below the active row. |

Hold **Back** to switch layouts. App Grid remembers your choice and returns you to the same spot when you close an app.

## Install

Copy `app_grid.fap` to `SD/apps/Tools/` with [qFlipper](https://flipperzero.one/update) or [Flipper Lab](https://lab.flipper.net). Open **Apps → Tools → App Grid**.

The download targets Unleashed `unlshd-092`. For other firmware, [build with its SDK](#build).

## Controls

| Button | Action |
| --- | --- |
| D-pad | Move the selection |
| OK | Launch |
| Hold OK | Pin or unpin (up to 10) |
| Back | Exit App Grid |
| Hold Back | Switch layouts |

To jump between sections, hold **↑ / ↓** in Icons or Compact, tap **← / →** in List, or tap **↑ / ↓** in Cover or Shelf.

<details>
<summary>App folders and cache</summary>

App Grid looks up to three folders deep under `SD/apps/` and lists up to 500 apps across 32 top-level folders, subject to available memory. A file in `Games/Arcade/` appears under **Games**. Loose files directly in `SD/apps/` are skipped.

After the first scan, App Grid shows the cached list while it checks file paths and sizes in the background. If a replacement has the same path and size, its old icon or name can stick around. Close App Grid and remove just `SD/apps_data/app_grid/index.bin` to refresh the list. Your pins, recents and layout are saved in `state.bin`.

</details>

## Build

Set up [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) for your firmware and start in this app directory.

```sh
ufbt
```

The build creates `dist/app_grid.fap`. To install and run it over USB, use `ufbt launch` from this directory.

<details>
<summary>Build targets and desktop preview</summary>

Version 1.5 builds with the official 1.5.1 SDK (API 88.2) and the Unleashed `unlshd-092` SDK (API 88.4). These are build checks. Hardware compatibility can vary.

In the [upstream checkout](https://github.com/Kookiejarz/flipper-app-grid/tree/8ae62fc23d473cfb12720a93aea733e1e33c6bd5), with an SDK already in `~/.ufbt`, run `./build_fap.sh` from the repository root.

`bash sim/build.sh` tests navigation and renders [the full preview sheet](docs/preview.png) using [the app's UI code](grid.c). It needs the canvas simulator in `../radio_fishing/sim` and the firmware's u8g2 library (set `U8G2` to its directory).

</details>
