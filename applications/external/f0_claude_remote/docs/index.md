---
description: F0 Claude Remote is a Flipper Zero app that acts as a Bluetooth remote for Claude Code.
---

# F0 Claude Remote

*Run a Claude Code session by voice and the Flipper's buttons.*

![The app's main screen on the device](assets/screenshot/main.png)

**F0 Claude Remote** is a Flipper Zero app
that acts as a Bluetooth remote for Claude Code.
[Quick start](quick-start.md) takes it from nothing to a dictated prompt.
It installs from its
[page](https://lab.flipper.net/apps/f0_claude_remote)
in the Flipper Apps Catalog.

## Why

Claude Code takes dictation,
but a session still asks for the keyboard:
to send the prompt, stop a turn, pick from a menu,
clear the conversation or change the effort.
This app puts all of that on the Flipper's buttons,
so voice and one hand run the whole session.

## Features

- **Layouts** —
  a text file on the SD card gives each button a tap and a hold;
  a button or the options switch between them,
  and a notice at launch names the first file with a mistake, and the mistake,
  as [Button layouts](guide/layouts.md) tells.
- **Dictation** —
  hold OK and speak into the prompt;
  nothing is sent until you tap OK.
- **The prompt** —
  Enter, the arrows for history, menus and the effort slider, Esc to stop a turn.
- **Commands** —
  hold a button for `/clear` or the effort level,
  whatever the computer's keyboard layout, and the draft stays.
- **Feedback** —
  when a button sends keys, it flashes on the screen
  and the status row names them;
  when dictation starts, the screen shows `Listening`.
  The device buzzes each time, unless the options turn that off.
- **Options** —
  a tap on Back opens them:
  the layout, the look of an unassigned half, the buzz and the backlight.
- **The dolphin** —
  a dictation earns it 1 XP and a `/clear` 10,
  within the 20 XP a day the firmware gives all the Flipper Apps Catalog's apps together.
- **Bluetooth** —
  to the computer it is a keyboard, paired once,
  that reconnects by itself within a second of a drop.
- **USB** —
  with no Bluetooth link, hold Right and the cable takes over.
- **Debugging from CLion** —
  breakpoints in the app's sources on the device, with no Flipper plugin.
