# IR RapidClone

*Clone your physical IR remotes in seconds, not minutes.*

## Overview

IR RapidClone backs up infrared remotes on Flipper Zero without asking you to
type a name after every button. Choose a preset, point the remote at the IR
receiver and press the button shown on screen. The app records the signal,
assigns the preset name and moves to the next button.

Use it to back up remotes you own or have permission to copy. You can transfer
the backup to another Flipper Zero or use it if you lose the original remote.
You need a working remote to make the initial recording.

## Features

**Zero on-screen typing.** Presets supply the button names. At the end of the
session, press **OK** to accept a suggested filename such as `Rapid_TV_01.ir`,
or edit it before saving.

**Blind operation.** A short vibration, a beep and a green LED flash confirm
each capture so you can keep your eyes on the remote. Release the button after
each confirmation.

**Smart protocol handling.** Recognized signals are saved as `parsed`.
Unrecognized signals, including many AC commands, are saved as `raw` timings.
Repeated frames restart a 450 ms quiet period so holding a button does not
fill several slots.

**100% Native Compatibility.** The app writes standard `.ir` files to
`/ext/infrared/` on the microSD card. Open **Infrared > Saved Remotes** to
use a backup. Existing files are never overwritten.

## Screenshots

The preset menu shows the number of buttons in each template. During capture,
the underline marks the current button, filled segments show recorded signals
and dashes mark skipped buttons.

![Preset menu with TV selected](images/screenshot_1.png)

![TV capture waiting for the POWER button on step 1 of 8](images/screenshot_2.png)

## Controls

| Flipper button | During capture |
| --- | --- |
| Left | Go back one step. Press the remote button again to replace the recording. |
| Right | Skip the current button. This also clears any recording in that slot. |
| OK | Finish early and save the buttons recorded so far. |
| Back | Discard the unsaved session and return to the preset menu. |

The filename screen opens automatically after the last step. Press **OK** to
save or **Back** to resume capture. A session with no recordings cannot be saved.

## Built-in presets

**TV** (8 buttons): POWER, VOL_UP, VOL_DOWN, MUTE, CH_UP, CH_DOWN, INPUT, MENU.

**Air Conditioner (AC)** (6 buttons): POWER, TEMP_UP, TEMP_DOWN, MODE, FAN, SWING.

**Projector** (10 buttons): POWER, SOURCE, MENU, UP, DOWN, LEFT, RIGHT, OK, BACK, BLANK.

**Custom** provides 12 numbered slots, `BTN_01` through `BTN_12`, for other remotes.

Some AC remotes send the entire state of the unit. Replaying TEMP_UP may set a
specific temperature rather than raise it by one degree. RAW playback uses a
38 kHz carrier and a 33% duty cycle. The firmware accepts up to 1,024 timings
per RAW frame. Test your backup before putting the original remote away.

## Building from source

From the repository root, install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt)
and select the official release SDK:

```sh
pip install ufbt
ufbt update --channel=release
ufbt
```

The build produces `dist/ir_rapid_clone.fap`. To install and run it, connect
Flipper Zero over USB, close qFlipper and run:

```sh
ufbt launch
```
