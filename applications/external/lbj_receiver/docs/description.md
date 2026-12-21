# LBJ Receiver

Listens to the China Railway train approach warning channel (LBJ, 821.2375 MHz, POCSAG 1200) and lists the trains it hears. Locomotives in China broadcast their train number, direction, speed and kilometre mark on this channel; newer equipment adds the train class, locomotive number, route name and position.

**Receive only.** The app contains no transmit code.

## Screens

- **List**: one row per train, newest on top: direction arrow (up or down train), train number, speed in km/h, kilometre mark and the time since it was last heard. A question mark behind a number means it was read from a weak transmission and may be wrong.
- **Details** (OK): route name, locomotive type and road number, position in degrees, signal strength, how often and since when the train was heard.
- **Settings** (Left): receiver bandwidth (58, 102 or 270 kHz), frequency trim, sound, vibration and logging.

While nothing has been heard, the list shows the receiver's counters (sync words and good codewords), which tell a dead receiver from a quiet line.

## Alerts

A new train lights the display, blinks green, vibrates and beeps: one beep for a down train, two for an up train. Sound and vibration can be switched off.

## Log

With logging on, every received message is appended to a CSV file per day in the app's data folder on the SD card (apps_data/lbj_receiver).

## Good to know

- Works with the built-in radio. An external CC1101 module is used when one is connected at start.
- Tested beside a line in Beijing with the built-in radio at the default settings. With buildings in the way a train was heard along about half a kilometre of track; a clear view of the line helps.
- Route names are shown in Chinese, as the locomotive sends them. All other text is English.
- The signal exists only in mainland China. Radio rules differ between countries; check what applies to you before listening to railway channels.

Source code and details: [github.com/shauntsung/lbj_receiver](https://github.com/shauntsung/lbj_receiver)
