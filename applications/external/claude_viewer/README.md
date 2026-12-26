# Claude Viewer

Your Claude plan limits on a Flipper Zero: how much is used, how long until each reset, and
the usage credits you spent this month.

It has two parts. The **app** runs on the Flipper. The **helper** runs on your computer and
sends the numbers over USB or Bluetooth, because the Flipper has no internet.

## You need

- A paid Claude plan: Pro or higher. The free plan does not work.
- [Claude Code](https://claude.com/claude-code), signed in to that plan (`claude auth login`)
- Python 3.9 or newer
- An SD card in the Flipper
- A USB **data** cable. With Bluetooth, you only need it to install the app

## Start

New to this? The [step-by-step guide](GUIDE.md) explains everything.

1. Put [claude_viewer.fap](https://github.com/tommfr38/claude-viewer/releases/latest/download/claude_viewer.fap)
   on the Flipper, in **SD Card > apps > Tools**.
2. Download [helper.py](https://github.com/tommfr38/claude-viewer/releases/latest/download/helper.py).
3. Close qFlipper and Flipper Lab. Only one program can use the USB port.
4. Start the helper in the folder with the download:
   - macOS and Linux: `python3 helper.py`
   - Windows: `py helper.py` (for USB, it offers to install pyserial, which it needs there)
5. Choose **USB** and plug in the Flipper, or choose [Bluetooth](#bluetooth).
6. On the Flipper, open **Apps > Tools > Claude Viewer**.

The helper shows what it is doing, and what to do if something is missing:

```
  Claude Viewer  helper 1.2

  ✓ Claude Code  Max plan
  ✓ Flipper      up to date

  5-hour   ████████████░░░░░░░░░░░░░░░░░░  37%  resets in 2h 10m (20:20)
  Week     ███░░░░░░░░░░░░░░░░░░░░░░░░░░░   9%  resets in 6d 20h (Fri 13:00)

  Credits  7.00 EUR spent this month

  Next update in 4:32
  r update now   q quit
```

It sends new numbers every 5 minutes, and at once when you plug the Flipper in.
`python3 helper.py --once` sends one update and stops. `--plain` prints simple lines for logs.
Both use USB, unless you add `--wireless`.

## Bluetooth

The helper can send the numbers without a cable. This is tested on macOS, Linux and Windows.

1. On the Flipper, turn on **Settings > Bluetooth**, and disconnect it from other devices.
2. Start the helper and choose **Bluetooth**. On macOS, use the Terminal app and allow Bluetooth when
   asked. The first time, the helper offers to install the free package bleak in its own folder,
   `.claude-viewer-helper` in your home folder.
3. On Windows, the helper pairs the Flipper itself: follow its steps, and do not click the Windows
   message about setting up the Flipper. On macOS and Linux, pair in the Bluetooth settings of your
   computer if the helper asks for it. Type or confirm the code that the Flipper shows.

To pair again on Windows: `py helper.py --pair`. On Linux, `python3 helper.py --pair` is only a backup if
pairing in the settings has failed. The
[guide](GUIDE.md#bluetooth-instead-of-the-cable) explains each step.

With more than one Flipper nearby, the helper uses the one with the strongest signal. On Windows, it
uses the paired one.
`python3 helper.py --wireless` starts with Bluetooth without asking.

## On the Flipper

- Hold **Up** for 3 seconds to update now. The helper must be running.
- Press **Down** to turn **never dim** on or off. When on, the screen stays lit while the app is
  open, which uses more battery when unplugged. The app remembers your choice.
- **Left** opens or closes the about page.
- **OK** shows how to get the helper. **Back** closes the page or the app.
- The countdowns go on after you unplug. The top right corner then also shows how old the
  numbers are.
- While the app is open, it buzzes twice when a limit reaches 80 %, and once when a limit
  starts over.

## Problems

- **Another program is using the Flipper**: close qFlipper, Flipper Lab, or a second helper.
- **No permission to use the USB port** (Linux): `sudo usermod -aG dialout $USER`, or `uucp`
  instead of `dialout` on Arch. Then log out and in again.
- **Flipper not connected**: try another cable. Many cables only charge.
- **Reset times are wrong**: they are converted to the Flipper's clock at every update. If you
  change that clock, press **r** in the helper.

## Privacy

The helper asks Claude Code for `/usage`. That costs no tokens and uses the login you already
have, which the helper never sees. Only the plan name, percentages, times and credits spent go
to the Flipper. Nothing goes anywhere else.

## Limits

- Claude Code calls the data this uses experimental. A future version may need a new helper.
- Your remaining credit balance is not shown, because Claude Code does not report it.
- On a Pro plan, weekly limits for single models are left out.

## Build

`ufbt launch` builds and starts the app. Tests: `python3 tests/test_helper.py`, and the first
line of `tests/test_usage.c`.

MIT license. Unofficial: not made or endorsed by Anthropic or Flipper Devices. Claude is a
trademark of Anthropic.
