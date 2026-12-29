# <img src="docs/icon.svg" width="28" alt=""> App Grid

**English** · [简体中文](README.zh-CN.md)

**Your apps, beautifully arranged.**

Choose from **13 layouts** to browse and launch apps on your Flipper Zero.

<p align="center">
  <a href="https://grid.liuu.org/?lang=en#icons"><img src="docs/icons.png" width="128" alt="Icons · Clock selected in the 5 × 2 grid" title="Icons"></a>
  <a href="https://grid.liuu.org/?lang=en#compact"><img src="docs/small.png" width="128" alt="Compact · Up to 36 icons in a 9 × 4 grid" title="Compact"></a>
  <a href="https://grid.liuu.org/?lang=en#list"><img src="docs/list.png" width="128" alt="List · Four app names with Clock highlighted" title="List"></a>
  <a href="https://grid.liuu.org/?lang=en#cover"><img src="docs/cover.png" width="128" alt="Cover · Clock enlarged between neighboring icons" title="Cover"></a>
  <a href="https://grid.liuu.org/?lang=en#shelf"><img src="docs/shelf.png" width="128" alt="Shelf · Tools expanded between Sub-GHz and USB" title="Shelf"></a>
  <a href="https://grid.liuu.org/?lang=en#flow"><img src="docs/flow.png" width="128" alt="Flow · Clock facing forward, its neighbors turned away" title="Flow"></a>
</p>

<p align="center">
  <a href="https://grid.liuu.org/?lang=en#compact"><strong>Try App Grid in your browser</strong></a> ·
  <a href="#install">Install</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#speed">Speed</a> ·
  <a href="#build">Build</a> ·
  <a href="LICENSE">MIT</a>
</p>

## Install

[Open App Grid in the Flipper Apps Catalog](https://lab.flipper.net/apps/app_grid) or download the build for your firmware.

| Firmware | Latest build |
| --- | --- |
| Official | [`app_grid-official.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-official.fap) |
| Momentum | [`app_grid-momentum.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-momentum.fap) |
| Unleashed | [`app_grid-unleashed.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-unleashed.fap) |

GitHub Actions builds each file against that firmware’s latest release and rebuilds every week. The [release page](https://github.com/Kookiejarz/flipper-app-grid/releases/latest) names the firmware version beside each file. For other firmware, [build with the matching SDK](#build).

1. Use [qFlipper](https://flipperzero.one/update) or [Flipper Lab](https://lab.flipper.net) to copy the `.fap` to `SD/apps/Tools/`.
2. Open **Apps → Tools → App Grid** on your Flipper. The first launch scans your SD card.

### Open it in one press

Set App Grid as a desktop shortcut, and pressing ← on the desktop opens it straight away, like a main menu of all your apps:

| Firmware | On the Flipper |
| --- | --- |
| Official | **Settings → Desktop → Set Quick Access Apps → Default Mode → Left - Press → [Select App]**, then pick **Tools → App Grid** |
| Momentum | **Settings → Desktop → Keybinds Setup → Press → Left → External App**, then pick **Tools → App Grid** |
| Unleashed | **Settings → Desktop → Favorite App - Left Short → [Select App]**, then pick **Tools → App Grid** |

Any other slot works too, such as holding ← or →.

## Controls

Use the **D-pad** to move. **Pinned** holds up to 10 favorites. **Recent** shows the last five apps you launched from App Grid. Your folders follow.

| Button | Press | Hold |
| --- | --- | --- |
| **OK** | Launch the selected app | Pin or unpin it |
| **Back** | Exit App Grid | Open the settings |

### Layouts

Hold **Back** to choose the layout and how the selected app is marked: Filled, Outline, Dots, Corners or Lift. ← and → change a setting, OK or Back closes the page. App Grid remembers both. Click any preview above or a layout name below to try it in your browser.

| Layout | What you see | Jump between sections |
| --- | --- | --- |
| [Icons](https://grid.liuu.org/?lang=en#icons) | 5 × 2 large icons. Each section starts on a new row. | Hold ↑ or ↓ |
| [Compact](https://grid.liuu.org/?lang=en#compact) | 9 × 4 icons. Dotted lines separate sections that share a row. | Hold ↑ or ↓ |
| [List](https://grid.liuu.org/?lang=en#list) | Four app names with their icons. | Press ← or → |
| [Cover](https://grid.liuu.org/?lang=en#cover) | One large icon in the center. Press ← or → to browse. | Press ↑ or ↓ |
| [Shelf](https://grid.liuu.org/?lang=en#shelf) | One row per section. The selected row expands. | Press ↑ or ↓ |
| [Flow](https://grid.liuu.org/?lang=en#flow) | The selected app faces you over its reflection. Its neighbors turn away. | Press ↑ or ↓ |
| [Dock](https://grid.liuu.org/?lang=en#dock) | A row of icons grows around the selected app. | Press ↑ or ↓ |
| [Ring](https://grid.liuu.org/?lang=en#ring) | Icons form a ring with the selected app in front. | Press ↑ or ↓ |
| [Tiles](https://grid.liuu.org/?lang=en#tiles) | 3 × 2 tiles with a name under each icon. | Hold ↑ or ↓ |
| [Pages](https://grid.liuu.org/?lang=en#pages) | A 4 × 2 grid for one folder at a time. | Hold ↑ or ↓ |
| [Columns](https://grid.liuu.org/?lang=en#columns) | Folders on the left, apps on the right. | Press ← or → |
| [Wheel](https://grid.liuu.org/?lang=en#wheel) | Scroll through names with the selected app in the center. | Press ← or → |
| [Stack](https://grid.liuu.org/?lang=en#stack) | The next three apps peek out behind the front card. | Press ← or → |

<details>
<summary>Why is an app missing?</summary>

Put each `.fap` in a folder under `SD/apps/`. App Grid skips files directly in `SD/apps/` and scans up to three folder levels. For example, `SD/apps/Games/Arcade/snake.fap` appears under **Games**.

The index holds up to 500 apps across 32 top-level folders, depending on available memory.

</details>

<details>
<summary>Why does an updated app still show its old icon or name?</summary>

After the first scan, App Grid loads the saved index and checks file paths and sizes in the background. An update that keeps both unchanged can go undetected.

Close App Grid, delete only `SD/apps_data/app_grid/index.bin`, then reopen it. Leave `state.bin` in place to keep your pins, recent apps, and layout.

</details>

<details>
<summary>Why does an app show a letter instead of an icon?</summary>

The app ships without an icon, so App Grid draws the first letter or digit of its name. The firmware’s settings apps get drawn icons instead. To add one for another app, see [the icon guide](icons/README.md): a 10 × 10 black-and-white PNG and one line of code. [Contributions](CONTRIBUTING.md) are welcome.

</details>

## Speed

App Grid 2.0 writes icons straight into the screen on Official and Unleashed, instead of drawing them dot by dot. Compact, the busiest layout, now draws a screen in half the time.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/speed-dark.svg">
  <img src="docs/speed-light.svg" width="720" alt="Time to draw one screen, 1.6 against 2.0: Compact 10.8 to 5.5 ms, Icons 5.3 to 3.8 ms, Shelf 4.9 to 4.1 ms, Cover 3.3 to 2.9 ms, List 6.4 to 5.8 ms">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/saved-dark.svg">
  <img src="docs/saved-light.svg" width="720" alt="Time saved by 2.0: Compact 49%, Icons 28%, Shelf 15%, Cover 13%, List 9%">
</picture>

The grid appears from the index saved last time, and App Grid checks the card in the background, reading again only the apps that are new or changed.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/scan-dark.svg">
  <img src="docs/scan-light.svg" width="720" alt="Scanning with 110 apps: 17 ms to show the grid, 0.12 s to check the card, 1.25 s for the first scan">
</picture>

Measured on a Flipper Zero running Unleashed, averaged over 40 frames per layout in two runs. The 1.6 bars are 2.0 with the new drawing switched off, so they draw icons as 1.6 did. Momentum draws icons dot by dot, because its SDK does not expose the screen. [`tools/speed_charts.py`](https://github.com/Kookiejarz/flipper-app-grid/blob/2190d9468fcdbabcc34731ebc4b07a64f29d5ee6/tools/speed_charts.py) holds the numbers and draws these charts.

## Build

Configure [uFBT](https://github.com/flipperdevices/flipperzero-ufbt#managing-the-sdk) for your firmware. Build from the repository root.

```sh
cd app
ufbt
```

The output is `app/dist/app_grid.fap`. To install and run it over USB, connect your Flipper and run `ufbt launch` from `app/`.

<details>
<summary>SDK versions and desktop preview</summary>

[`.github/workflows/build.yml`](https://github.com/Kookiejarz/flipper-app-grid/blob/2190d9468fcdbabcc34731ebc4b07a64f29d5ee6/.github/workflows/build.yml) builds every push against the latest Official, Momentum and Unleashed releases. The release page names the firmware version and API each file was built against. These checks cover compilation only.

If your SDK is in `~/.ufbt`, you can also run `./build_fap.sh` from the repository root.

To test navigation and render the [preview sheet](docs/preview.png) with the [device renderer](render.c), run `bash sim/build.sh` from the repository root. The script needs the canvas simulator at `../radio_fishing/sim` and the firmware’s u8g2 library. Set `U8G2` to the library directory.

</details>
