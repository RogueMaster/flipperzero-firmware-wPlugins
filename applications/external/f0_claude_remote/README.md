<div align="center">

<img src="asset/screenshot/main.png" alt="The app's main screen on the device">

# F0 Claude Remote

*Run a Claude Code session by voice and the Flipper's buttons.*

A Flipper Zero app that acts as a Bluetooth remote for Claude Code.

[Documentation](https://petr-korobeinikov.github.io/f0-claude-remote/) ·
[Quick start](https://petr-korobeinikov.github.io/f0-claude-remote/quick-start/) ·
[Debugging](https://petr-korobeinikov.github.io/f0-claude-remote/development/debugging/)

</div>

## Why

Claude Code takes dictation, but a session still asks for the keyboard.
The Flipper's buttons do the rest, so voice and one hand run the whole session.

## Features

- **Layouts:** a text file on the SD card gives each button a tap and a hold; a button or the options switch between them, and a notice at launch names the first file with a mistake, and the mistake ([Button layouts](https://petr-korobeinikov.github.io/f0-claude-remote/guide/layouts/)).
- **Dictation:** hold OK and speak; nothing is sent until you tap OK.
- **Prompt:** Enter, the arrows, and Esc to stop a turn.
- **Commands:** hold a button for `/clear` or the effort level.
- **Feedback:** when a button sends keys, it flashes on the screen and the status row names them; when dictation starts, the screen shows `Listening`. The device buzzes each time, unless the options turn that off.
- **Options:** a tap on Back opens them: the layout, the look of an unassigned half, the buzz and the backlight.
- **The dolphin:** a dictation earns it 1 XP, a `/clear` 10, within the 20 XP a day the firmware gives all the Flipper Apps Catalog's apps together.
- **Bluetooth:** a keyboard to the computer, paired once, reconnecting by itself.
- **USB:** with no Bluetooth link, hold Right and the cable takes over.
- **Debugging:** breakpoints on the device from CLion, with no plugin.

## Screens

<table>
<tr>
<td><img src="asset/screenshot/main-openspec.png" alt="The OpenSpec layout" width="256"></td>
<td><img src="asset/screenshot/main-read.png" alt="The Read layout" width="256"></td>
</tr>
<tr>
<td><img src="asset/screenshot/voice-bt.png" alt="Listening" width="256"></td>
<td><img src="asset/screenshot/options-bt.png" alt="The options" width="256"></td>
</tr>
<tr>
<td><img src="asset/screenshot/main-usb.png" alt="The main screen on USB" width="256"></td>
<td><img src="asset/screenshot/notice.png" alt="A layout file not loaded" width="256"></td>
</tr>
<tr>
<td><img src="asset/screenshot/no-link-bt.png" alt="No link on Bluetooth" width="256"></td>
<td><img src="asset/screenshot/no-link-usb.png" alt="No link on USB" width="256"></td>
</tr>
<tr>
<td><img src="asset/screenshot/voice-cut-bt.png" alt="Voice stopped" width="256"></td>
<td><img src="asset/screenshot/stopped-bt.png" alt="Reconnect stopped" width="256"></td>
</tr>
</table>

## Installation

Install it from its
[page](https://lab.flipper.net/apps/f0_claude_remote)
in the Flipper Apps Catalog.

From the source, on a Mac with [mise](https://mise.jdx.dev), the Flipper unlocked on USB:

```shell
mise trust
mise install
mise run setup
mise run launch
```

Then pair it and bind the keys by the
[Quick start](https://petr-korobeinikov.github.io/f0-claude-remote/quick-start/).
Requirements and the other routes are under
[Installation](https://petr-korobeinikov.github.io/f0-claude-remote/guide/installation/).

## Contributing

See [Contributing](https://petr-korobeinikov.github.io/f0-claude-remote/contributing/workflow/).

## License

[GPL-3.0-only](LICENSE). Copyright (C) 2026 Petr Korobeinikov.
