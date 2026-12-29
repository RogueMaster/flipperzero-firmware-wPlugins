# Contributing to App Grid

Thanks for helping. Issues and pull requests are welcome in English or Chinese.

## Icons

The easiest way to help is an icon for an app that ships without one. The format
and the steps are in [`app/icons/README.md`](icons/README.md). In short: a
10 × 10 black-and-white PNG named after the `.fap`, one line in `app_grid.c`, and
`python3 tools/icons.py --write`.

## Layouts

Each theme arranges a read-only grid on the 128 × 64 canvas. The simulator and
the Flipper call the same renderer.

1. Write `draw_example(const Grid* g, Canvas* c)` in [themes.c](themes.c).
   Reuse [render.h](render.h) for icons, highlights, long names and scrollbars.
   The shared renderer handles the empty state, settings and clearing each frame.
2. Append a single entry to [layouts.def](layouts.def). Never reorder existing
   entries. The SD card stores their zero-based position. For example,
   `GRID_LAYOUT(Example, example, Grid, 4, 2, false)` registers the label, draw
   function, navigation, columns, visible rows and whether folders can share a row.
   Use `0, 0` for themes that place apps without row scrolling.
3. Run `bash sim/build.sh`. It exercises each key from each app, checks saved
   positions and draws `build/preview.png`. Include a preview in the pull request.
4. For the website, add the icon, two captions and a three-press demo in
   [render-pages.c](https://github.com/Kookiejarz/flipper-app-grid/blob/2190d9468fcdbabcc34731ebc4b07a64f29d5ee6/website/extra/render-pages.c). Run `bash sim/build.sh --site`
   to regenerate the gallery, layout names and demo key sequences.

| Navigation | Browse apps | Switch sections |
| --- | --- | --- |
| `Grid` | D-pad | Hold up or down |
| `Horizontal` | Left and right | Up and down |
| `Vertical` | Up and down | Left and right |

## Code

- [grid.c](grid.c) owns the model and navigation. [render.c](render.c)
  draws shared elements and dispatches each frame to the active theme.
  [app_grid.c](app_grid.c) finds and launches apps and saves preferences.
- Build with `ufbt` in `app/`. Every pull request is built against the latest
  Official, Momentum and Unleashed releases by GitHub Actions; all three must pass.
- Saved files are read by position: add new fields at the end of `State`, and
  change `INDEX_MAGIC` when `GridItem` or the built-in icons change.
- Check that `bash sim/build.sh` reports `all checks passed`.

## Releases

Bump `fap_version` in `app/application.fam`, add a section to
`app/docs/changelog.md`, and push a `v<version>` tag. The Build workflow attaches
one `.fap` per firmware to that release.
