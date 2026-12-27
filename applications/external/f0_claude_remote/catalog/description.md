Claude Code takes dictation, but a session still asks for the keyboard:
to send the prompt, stop a turn, pick from a menu,
clear the conversation or change the effort.
This app puts all of that on the Flipper's buttons.

To the computer the Flipper is a keyboard, so its keys go to the window in focus.
It is paired over Bluetooth once and reconnects by itself after a drop.
With no Bluetooth link, hold Right to go on over the USB cable.

## Setup

[Pair the Flipper](https://petr-korobeinikov.github.io/f0-claude-remote/guide/pairing/) with the computer.
Then add
[one block](https://petr-korobeinikov.github.io/f0-claude-remote/guide/claude-code-setup/)
to Claude Code's keybindings.json for dictation, effort and /clear.
Dictation also needs /voice hold, run once in Claude Code.
The other buttons need no setup.

## Buttons

- **OK, tap:** sends the prompt or picks a menu's option
- **OK, hold:** dictates into the prompt until released
- **Up and Down, tap:** the arrows, for message history and menus
- **Left and Right, tap:** the arrows, for the effort slider and a dialog's tabs
- **Right, hold:** stops the turn
- **Up, hold:** sets effort to high
- **Down, hold:** sets effort to max
- **Left, hold:** runs /clear
- **Back, tap:** opens the options
- **Back, hold:** exits the app

When a button sends keys, the device buzzes and the screen names what was sent.
The buzz can be turned off in the options.

A dictation earns the dolphin 1 XP and a /clear 10,
within the 20 XP a day the firmware gives all the Flipper Apps Catalog's apps together.

## Layouts

A text file on the SD card gives the buttons other keys and labels,
so they can run other commands of Claude Code.
With several files, a button or the options switch between them.
At launch the app names the first file with a mistake, and the mistake.

There are
[three files to start from](https://petr-korobeinikov.github.io/f0-claude-remote/guide/layouts/#examples),
and [a Claude Code skill](https://petr-korobeinikov.github.io/f0-claude-remote/guide/layout-skill/)
that composes a file by questions.
