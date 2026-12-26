# Testing

Back to [[Claude Viewer]]

## macOS

The v1.0 release notes list it as tested. There are no detailed results here.

### Bluetooth, 2026-12-26

With helper 1.2, before the pre-release:

- [x] Helper tests pass. They use a fake Flipper for Bluetooth
- [x] The question at the start works for both choices
- [x] USB still sends an update
- [x] Bluetooth works with the real Flipper, checked by hand
- [x] The final helper of 1.2, with the Linux and Windows changes, works over Bluetooth on macOS too

### App 1.2, 2026-12-26

- [x] Builds without warnings, with the 1.5.1 SDK
- [x] **Left** shows and closes the about page on the Flipper
- [x] **Back** closes the about page, and **OK** goes from there to the help page

## Bluetooth on Linux (Arch, KDE), 2026-12-26

- [x] Helper tests pass
- [x] Pairing works with `bluetoothctl --agent KeyboardDisplay`, then `scan le`, `pair`, `trust` and `disconnect`
- [x] The helper installs `bleak` and works over Bluetooth, checked by hand
- [x] The pairing backup works from start to finish, as the separate script `linuxwirelesshelper.py`
- [x] The same backup works inside the helper, after a fresh installation
- [x] Holding **Up** updates over Bluetooth
- [x] It reconnects after the Flipper's Bluetooth was off
- [x] It connects again after a restart of the helper, without a code
- [x] The helper with the Windows fixes works on Linux too, after pairing on Windows in between

Good to know: disconnect the Flipper after pairing. The helper probably cannot find it while it is connected.

## Bluetooth on Windows 11, 2026-12-26

With Python 3.14, bleak 3.1.0 and the fixed helper, which replaced the first one of 1.2:

- [x] Helper tests pass
- [x] `bleak` installs from the helper
- [x] `--pair` asks for the code and pairs, without the message from Windows
- [x] The first update takes about 4 seconds
- [x] `r` updates
- [x] Holding **Up** updates
- [x] It reconnects after the Flipper's Bluetooth was off
- [x] It connects again after a restart of the helper, without a code

Good to know:

- On the Flipper, a change of the Bluetooth setting only takes effect after leaving the menu.
- If Windows and Linux are on the same computer, they share one Bluetooth adapter, but not the pairing. Pairing on one probably breaks it on the other.

## Bluetooth on Linux and Windows: what may go wrong

- [ ] Linux: the code prompt needs a desktop that shows it. Without one, pair with `bluetoothctl` first
- [x] Linux: the `bluetooth` service must be running. It was off on Arch: `sudo systemctl enable --now bluetooth`
- [x] Windows: it is necessary to pair first. The helper does that now
- [x] Windows: `bleak` installs with the Python in use

## Linux (Arch), 2026-12-25

Confirmed:

- [x] Helper tests pass
- [x] `usage.c` tests pass (run without the sanitizer flags)
- [x] The app builds without warnings
- [x] It installs and starts on the Flipper
- [x] `helper.py --once --plain` sends an update

Checked by hand, reported as working:

- [x] The numbers and countdowns match the helper
- [x] Holding **Up** for 3 seconds updates
- [x] **OK** and **Back** work
- [x] After unplugging, the countdowns go on
- [x] More than 11 minutes after the last update, the corner shows the age of the numbers
- [x] Plugging in again sends an update at once
- [x] Both buzzes can be felt, see [[Buzzes]]

## Windows, 2026-12-25

On Windows 11 with Python 3.14, Claude Code 2.1.302 and qFlipper 1.3.3.

Prepare:

- [x] Quit the helper on Linux with `q`
- [x] Install Python 3.9 or newer
- [x] Install Claude Code and run `claude auth login`
- [x] Copy `helper.py` over
- [x] Close qFlipper and Flipper Lab
- [x] Plug in the Flipper. The app is already on its SD card

Test:

- [x] `py helper.py` starts and offers to install pyserial
- [x] The Flipper is found
- [x] The live screen looks right, with colours and bars
- [x] `r` updates and `q` quits
- [x] Holding **Up** on the Flipper updates
- [x] Unplugging and plugging in again works without a restart
- [x] With qFlipper open, the helper says that another program is using the Flipper

Also confirmed:

- [x] Helper tests pass
- [x] `usage.c` tests pass, built with Visual Studio 2022 and its address sanitizer
- [x] `helper.py --once --plain` sends an update, and the file on the Flipper has the same numbers
- [x] Both buzzes can be felt, see [[Buzzes]]

Good to know: `py helper.py` follows the first line of the script (`python3`), so it can run on a different Python than plain `py`.

## Problems found

| Date | System | What happened | Exact message | Fixed |
|---|---|---|---|---|
| 2026-12-25 | Windows, but not specific to it | With an expired Claude login, the first try gave the wrong advice | Claude Code reported no plan limits. Update it with: claude update | In 1.0.1. Tested with a simulated login only |
| 2026-12-25 | Windows | The advice for installing pyserial by hand could mean a different Python than the helper's | Install it yourself with: py -m pip install pyserial | In 1.0.1 |
| 2026-12-25 | All | Without the app on the Flipper, the helper named a place where the app is not available | Install the Claude Viewer app from Flipper Lab | In 1.0.2 |
| 2026-12-26 | macOS | Started from the Claude app, macOS stopped the helper as soon as it used Bluetooth, without a message | None (exit code 250) | In 1.2 it says to use the Terminal app. The cause is in the Claude app |
| 2026-12-26 | Linux (KDE) | Pairing in KDE's Bluetooth window failed twice, before the helper was used | The setup of Flipper Esmer has failed | Not a helper problem. Pairing with `bluetoothctl` worked |
| 2026-12-26 | Linux | After the pairing was probably removed on the Flipper only, it dropped every connection after less than a second | No Flipper found over Bluetooth | Pairing again on both sides fixed it. The helper can do that with `--pair` |
| 2026-12-26 | Windows | The helper connected without pairing, again and again. Each time Windows asked to set up the Flipper, and the code stopped working | Tap to set up Flipper Esmer | In 1.2, with the replaced `helper.py`. The helper pairs first |
| 2026-12-26 | Windows | After the Flipper's Bluetooth was off, the helper did not find it again, because Windows had already connected to it | No Flipper found over Bluetooth | In 1.2, with the replaced `helper.py`. It goes straight to the paired Flipper |
| 2026-12-26 | Windows | The helper kept a dropped connection reserved, which blocked every new one | None | In 1.2, with the replaced `helper.py`. It releases the old connection first |
| 2026-12-26 | macOS | The Flipper had lost its key for the Mac, probably through "forget all paired devices", but the Mac still used the old one | The Bluetooth connection failed (in the log of macOS: Encryption failed, peer removed keys) | Not a helper problem. Forget the Flipper on the Mac, then pair again |
