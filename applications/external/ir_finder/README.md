# IR Finder

This is an app designed for the Flipper Zero. It takes the existing IR library for the universal remote and
lets you narrow down which signal goes to your device.

## Features
Lets the user sweep IR signals, narrow down the correct one, and save it to a new remote, an existing remote,
or the last one you saved to. There are 6 findable buttons for one device: Power, Mute, Vol+, Vol-,
Channel+, and Channel-.

## Screenshots

<p>
  <img src="Images/menu.png" width="200" alt="Button menu">
  <img src="Images/react.png" width="200" alt="Asking if the device reacted">
  <img src="Images/save.png" width="200" alt="Save options">
</p>

## Install

### From Release:

1. Download `ir_finder.fap` from the [latest release](https://github.com/Beanz1980/ir-finder/releases/tag/1.0)
2. Copy it to `/apps/Infrared` via qFlipper or an SD card reader
3. Open through **Apps → Infrared → IR Finder**

### Build From Source:

Requires [ufbt](https://pypi.org/project/ufbt/)

```bash
git clone https://github.com/Beanz1980/ir_finder.git
cd ir_finder
ufbt launch
```

Must have your Flipper connected over USB and no other programs can be using the serial port (such as qFlipper)

## Usage
- **Menu:** Up/Down picks a button, OK starts the sweep
- **Searching:** OK: yes, Down: no, Up: resend
- **Back:** Stops a sweep or goes back

Start with Vol+ or Mute with sound playing. Power codes can toggle the TV off and straight back on.

## Limitations
Currently the only library you can sweep is the TV library. It doesn't work with speakers, projectors,
or other devices yet. Additionally, saving a button that a remote already has adds a second copy.

## Notes
My setup was a laptop (running Arch Linux) and a Flipper Zero running the Momentum firmware. It should work on
other firmwares but I haven't tested it and cannot say for sure. This project was vibe coded using Claude AI
as I needed something quick and easy. This will not work if your Flipper does not have the library file on it
(`infrared/assets/tv.ir`). If your universal remote for TV works, it's very likely you have the needed library.

## License
MIT
