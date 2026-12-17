# Contributing to App Grid

Thanks for helping. Issues and pull requests are welcome in English or Chinese.

## Icons

The easiest way to help is an icon for an app that ships without one. The format
and the steps are in [`app/icons/README.md`](icons/README.md). In short: a
10 × 10 black-and-white PNG named after the `.fap`, one line in `app_grid.c`, and
`python3 tools/icons.py --write`.

## Code

- The UI (`app/grid.c`) is plain C on the Canvas API and also builds into the
  desktop preview in `sim/`. The Flipper side (`app/app_grid.c`) finds apps, keeps
  pins and recents, and launches.
- Build with `ufbt` in `app/`. Every pull request is built against the latest
  Official, Momentum and Unleashed releases by GitHub Actions; all three must pass.
- Saved files are read by position: add new fields at the end of `State`, and
  change `INDEX_MAGIC` when `GridItem` or the built-in icons change.

## Releases

Bump `fap_version` in `app/application.fam`, add a section to
`app/docs/changelog.md`, and push a `v<version>` tag. The Build workflow attaches
one `.fap` per firmware to that release.
