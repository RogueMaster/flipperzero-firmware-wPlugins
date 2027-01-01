# Macmote

A Bluetooth remote for your Mac, on a Flipper Zero. The Flipper pairs as a keyboard, so there is
nothing to install on the Mac.

![The menu, the media page, the power page and the keyboard](screenshots.png)

## Install

1. Put [macmote.fap](https://github.com/tommfr38/macmote/releases/latest/download/macmote.fap) on the
   Flipper's SD card, in **apps > Bluetooth**. You can use qFlipper or the phone app.
2. On the Flipper, open **Apps > Bluetooth > Macmote**.
3. On the Mac, open **System Settings > Bluetooth** and connect to **Macmote**, followed by the name
   of your Flipper.
4. Check that both show the same code, and confirm on both.

You only pair once. Macmote has its own pairing, apart from the Flipper's phone app.

It is built for the official firmware 1.5.1. Other versions may need a new build.

## Use

Hold the Flipper upright, with the screen at the top. **OK** chooses, **Back** goes back or exits.

| Button | What it does |
|---|---|
| Media | Volume, previous, next and play/pause. Hold **OK** to mute |
| Spotlight | Opens Spotlight |
| Keyboard | A full keyboard. Hold the Flipper sideways |
| Browser, music app | Opens the app you chose in the settings |
| Terminal | Opens Terminal |
| Screenshot | Takes a picture of the whole screen |
| Power | Shut down, restart or lock. Sent at once, without asking again |
| Settings | Choose your browser and music app |

On the keyboard, Shift, Control, Option and Command get a line under them and apply to the next key.
For Command-C, press Command, then C.

## Good to know

- Macmote presses the standard shortcuts of macOS. If you changed or turned off one of them, its
  button does nothing. Screenshot needs Shift-Command-3.
- Apps are opened by typing their name in Spotlight. Only choose apps that are installed.
- The keyboard shows a US layout. The layout of your Mac decides what is typed.
- With no media open, macOS opens Music when you press play. Open your music app first.
- The Flipper cannot see the Mac, so "Sent" does not mean that it worked.
- The Flipper's normal Bluetooth connection is off while Macmote is open.

## Build

With [ufbt](https://pypi.org/project/ufbt/): `ufbt` builds `dist/macmote.fap`, and `ufbt launch`
also installs and starts it over USB.

## License

[MIT](LICENSE). Not made or endorsed by Apple or Flipper Devices.
