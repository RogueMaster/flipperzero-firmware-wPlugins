# LBJ Receiver

Listens to the China Railway train approach warning channel (LBJ, 821.2375 MHz, POCSAG 1200) and lists the trains it hears. Locomotives in China broadcast their train number, direction, speed and kilometre mark on this channel; newer equipment adds the train class, locomotive number, route name and position.

**Receive only.** The app contains no transmit code.

## Screens

- **List**: one row per train, newest on top: direction arrow (up or down train), train number, speed in km/h, kilometre mark and the time since it was last heard. A question mark behind a number means it was read from a weak transmission and may be wrong.
- **Details** (OK): origin and destination of passenger trains, route name, locomotive type and road number, position in degrees, signal strength, how often and since when the train was heard.
- **Settings** (Left): receiver bandwidth (58, 102 or 270 kHz), frequency trim, sound, vibration, logging, the language of route and station names (Chinese or English) and the timetable.

While nothing has been heard, the list shows the receiver's counters (sync words and good codewords), which tell a dead receiver from a quiet line.

## Alerts

A new train lights the display, blinks green, vibrates and beeps: one beep for a down train, two for an up train. Sound and vibration can be switched off.

## Origin and destination

Trains do not send where they come from or go to: the app looks it up by class letter and number in a timetable on the SD card. Freight trains are in no public timetable, so nothing is shown for them. Every version of the app brings the timetable of its day. To get a newer one in between, open Settings, Timetable and scan the QR code: the page behind it writes it to the Flipper over USB or Bluetooth in Chrome, or offers it as a file for the Flipper mobile app.

## Log

With logging on, every received message is appended to a CSV file per day in the app's data folder on the SD card (apps_data/lbj_receiver).

## Good to know

- Works with the built-in radio. An external CC1101 module is used when one is connected at start.
- Tested beside a line in Beijing with the built-in radio at the default settings. With buildings in the way a train was heard along about half a kilometre of track; a clear view of the line helps.
- Route and station names are shown in Chinese, or in English when Names is set to English in the settings. All other text is English.
- The signal exists only in mainland China. Radio rules differ between countries; check what applies to you before listening to railway channels.

Timetable data: [chinese-railway-gtfs](https://github.com/wensimehrp/chinese-railway-gtfs) by wensimehrp, CC BY 4.0, reduced to the first and last station of each train; trains missing there were looked up on 12306.

Source code and details: [github.com/shauntsung/lbj_receiver](https://github.com/shauntsung/lbj_receiver)
