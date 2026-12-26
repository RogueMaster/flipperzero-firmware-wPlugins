# Release

Back to [[Claude Viewer]]

## v1.0

- Published on 2026-12-25 from commit `d737825`
- Contains `helper.py`, which was identical to the one in the repo when checked that day
- The app itself (`.fap`) is not attached to the release

The notes say that it is tested on macOS and Linux, but not on Windows.

## v1.0.1

Published on 2026-12-25, while the repo was private.

Only the helper changed, so the app stays at 1.0. Flipper's app catalog only takes versions in the form `major.minor`, so 1.0.1 would not work for the app anyway. If the app changes, its next version is 1.1.

- [x] Update `VERSION` in `helper.py`
- [x] Update the version in the README example
- [x] Add the changes to `changelog.md`
- [x] Write `GUIDE.md`, the install guide for users
- [x] Commit and push
- [x] Publish release `v1.0.1` as the latest release
- [x] Attach `helper.py` and `claude_viewer.fap`. Keep these names, because the README and `GUIDE.md` link to them

The app is not in Flipper's app catalog, so the `.fap` in the release is the only easy way to get it. Build a new one when a firmware update needs it.

The release notes start with:

> Tested on macOS, Linux (Arch) and Windows
>
> - Says at once when your Claude login has expired
> - Names the right Python when pyserial has to be installed by hand
>
> The app on the Flipper has not changed.

## v1.0.2

Published on 2026-12-25, while the repo was private. Only the helper changed. `claude_viewer.fap` is the same file as in v1.0.1.

- When the app is not on the Flipper, the helper now points to `GUIDE.md`. Before, it named Flipper Lab, where the app is not available.

## v1.0.3

Published on 2026-12-25, while the repo was private. Only the helper changed. `claude_viewer.fap` is the same file as in v1.0.1.

- When Claude Code's answer has changed, the message now links to the newest release.
- The helper does not check for updates by itself, so that the README's promise "Nothing goes anywhere else" stays true.

## v1.1

Published on 2026-12-25 from commit `a5de810`. It was the stable release until v1.2 replaced it on 2026-12-26.

- Only the app changed. The helper is still 1.0.3.
- Never dim: **Down** turns it on or off. When it is on, the screen stays lit while the app is open. The app remembers the choice.

## v1.2

The stable release since 2026-12-26. It started as a pre-release on the same day.

Published on 2026-12-26. The first upload, from commit `0675eb2`, still had app 1.1. The same day it was replaced: app and helper are both 1.2, and the tag `v1.2` moved to the newer commit.

- The app has an about page: **Left** shows or closes it. It names the version, the maker and the GitHub page.
- The helper asks at the start whether to use USB or Bluetooth.
- It became a pre-release because Bluetooth was only tested on macOS and Linux, not on Windows.
- Later on 2026-12-26, `helper.py` was replaced. On Linux it can now pair the Flipper itself, as a backup. For a short time this was a separate file, `linuxwirelesshelper.py`. The tag `v1.2` moved to the newest commit when 1.2 became stable, so its source download has these changes too.
- The `releases/latest` links give v1.2.
- `GUIDE.md` describes v1.2, with its own section for Bluetooth.

Done to make it stable:

- [x] Check the about page on the Flipper
- [x] Test Bluetooth on Linux
- [x] Test Bluetooth on Windows, see [[Testing]]
- [x] Commit the Windows fixes, and replace `helper.py` in the release. The one before could not pair properly on Windows. The tag `v1.2` did not move
- [x] Say in the README, on the website and in the release notes that Bluetooth works on Windows
- [x] Check the new helper once on Linux
- [x] Check the new helper once on macOS
- [x] Add the question and Bluetooth to `GUIDE.md`
- [x] Remove "pre-release" from the README, `changelog.md` and the website
- [x] Mark v1.2 as the latest release on GitHub

## Going public

The repo is public since 2026-12-25. The README and the app send people to the GitHub page.

- [x] Finish [[Testing]]
- [x] Release v1.0.3
- [x] Follow the qFlipper steps in `GUIDE.md` once, to check them
- [x] Decide whether this vault should be public: yes, it is in the repo
- [x] Make the repo public
- [x] Check the download links while signed out: both files download and match the tested ones
