# Flipatmo

[![Build](https://github.com/orbman7/flipatmo/actions/workflows/build.yml/badge.svg)](https://github.com/orbman7/flipatmo/actions/workflows/build.yml)

An unofficial **Flipper Zero** app that receives the modules of a **Netatmo** weather station or
heating system with the Flipper's internal radio, without the internet, an account or extra
hardware. It only listens and never transmits.

**The goal** is to cover all Netatmo products that the Flipper's internal radio can receive. All known
ones use 868 MHz (916 MHz in the US), but others are welcome too. Next are door and window sensors
and the indoor camera. Products with only Wi-Fi, Bluetooth or Zigbee cannot be received, such as
smoke alarms, sirens and doorbells.

<img src="screenshots/ss0.png" width="256" alt="List of the devices">
<img src="screenshots/ss1.png" width="256" alt="Details of a module">
<img src="screenshots/ss2.png" width="256" alt="Trends of 24 hours">
<img src="screenshots/ss3.png" width="256" alt="Screensaver">
<img src="screenshots/ss4.png" width="256" alt="CO2 overview">
<img src="screenshots/ss5.png" width="256" alt="Locate module">

- Shows **temperature, humidity, CO2 and wind**, with battery and link of each module.
- Saves the readings as **CSV files**, and shows **trends** and a **history report** from them.
- Works as a **display**: a [screensaver](#screensaver) shows the values in large digits.
- Shows **all devices** in reach, or [only your home](#choose-the-devices).
- Helps to **locate a module**, and to find out which one has a bad link to its base station.
- Warns about a **high CO2 level** on the screen and with a beep.

The radio protocol is described in [docs/protocol.md](docs/protocol.md). That document was created
as part of this project and is still a work in progress.

| Device | Shown |
| --- | --- |
| Outdoor module | temperature, humidity, battery |
| Additional indoor module | temperature, humidity, CO2 (after a [calibration](#co2-calibration)), battery |
| Wind gauge | speed, direction, highest speed received, battery |
| Rain gauge (experimental) | a count of unknown meaning, **not yet mm of rain**; battery |
| Base station | its modules, and how well it hears them, but **not its own readings** |
| Radiator valve (experimental) | room and target temperature, demand for heat, opening, battery |
| Thermostat (experimental) | room and target temperature, demand for heat, battery |
| Others | raw bytes, as their format is unknown |

The base station, which is also the main indoor unit, sends its own temperature, CO2, noise and
pressure over Wi-Fi, so the app cannot receive them.

Tested with Unleashed 098 and one station with an outdoor and two indoor modules, in Europe
(869.0 MHz). The wind gauge was only tested with a published frame.

## Usage

Copy the `.fap` file from
[Releases](https://github.com/orbman7/flipatmo/releases) (for the official
firmware and Unleashed) to `apps/Sub-GHz/` on the SD card. For other firmware, [build it
yourself](#build-and-test).

Up to version 1.4 the app was called *Netatmo Weather*. Delete the old `netatmo_weather.fap`;
readings and settings are taken over at the first start.

Devices appear in the list by themselves, also those of neighbours, unless you [choose which
ones](#choose-the-devices). Until its first reading
arrives, which can take a few minutes, a module shows `waiting`. The app only receives and saves
while it is open.

| Control | Action |
| --- | --- |
| Up/Down | Select a device |
| Right (list) | Next screen: temperatures, CO2 overview, [locate module](#locate-module), module status |
| Left (list) | Previous screen; from the first one, [Config](#config) |
| OK (list) | Open the details of the device |
| Right (details) | Open its [trends](#trends-and-history), where OK changes the period from 1 to 24 hours |
| Left (details) | Open the [CO2 calibration](#co2-calibration) of an indoor module |
| Back | Go back; in the list, close the app after a question |
| Hold OK (list) | Clear the list; saved readings stay |
| Hold OK (details) | Menu of the device: [show only this one or its home](#choose-the-devices), name, remove or block it |

Each base station is followed by its modules. The letter before an ID is the type: `O` outdoor,
`I` indoor, `W` wind, `R` rain gauge, `B` base, `V` valve, `T` thermostat, `M` module without a reading yet, `?`
unknown. The bar at the bottom shows the frequency and two counts since the start of the app: valid frames
received by the radio (wireless symbol), and rows saved in the CSV file (`CSV`), such as `318+2` if
2 more could not be saved yet. Other signs:

- Signal bars: how well a module hears its base. A cross: the base does not hear the module at all.
- Wireless symbol: next to a signal in dBm that the Flipper itself receives.
- White on black: a CO2 level above the alert, or an indoor humidity below 30 % or above 60 %.
- Small clock: the value is older than 15 minutes (CO2: 20 minutes).
- Heartbeat line: a short frame has just arrived. Envelope: a long one, such as a reading.
- Warning sign (*Module status*): module and base missed each other at least once in the last 7
  minutes or so.

### Link between module and base

A base station polls its modules every 6.4 seconds, and each one answers. Both report what they
missed:

- **Base to module**: the signal bars show how strong the base's signal is at the module, on the
  detail page also in dB. Where frames that the module missed are counted, an arrow down marks them.
- **Module to base** (arrow up): how many of the module's last answers the base heard, in %.

The detail page of a base station shows its modules as icons: sun = outdoor, house = indoor,
radiator = valve, thermometer = thermostat, cloud with rain = rain gauge, wind = wind gauge, `?` =
not received by the Flipper. Below each one are its signal bars, with `!` if frames get lost in
either direction, or a cross if it does not answer. A small battery marks a module with less than
20 % (not known for valves and thermostats). The icon after the sync word at the bottom is
the kind of system: cloud = weather, flame = heating.

The signal in dBm, next to the wireless symbol, is something else: how well **the Flipper** hears the
device.

### Heating systems

Experimental: the format was worked out from unknown systems nearby and never compared with the
Netatmo app. In the list, a valve or thermostat shows the temperature of its room and the target, such as
`20.5C >21.0`, and a base station of a heating system the number of its modules, such as `9
heating`.

Valves and thermostats also send their clock. The detail page and the history report show its
**offset**: how far it is ahead (`+3s`) or behind (`-9s`) of the Flipper's clock, to about a second.
If all of them have the same large offset, the Flipper's clock is probably wrong; `+1h` or `-1h` hints
at a wrong time zone or summer time.

### Locate module

The bar shows how strong the signal of each device is at the Flipper: the longer, the closer it
probably is. A crosshair marks the strongest one. Walk slowly, as a new position can take half a
minute to show. The bar is empty if the device was not heard for 30 seconds.

### Choose the devices

By default, the app shows and saves everything it receives, which is good for exploring. To use it
as a display for your own home, limit it to:

- **a home**: a base station with all its modules, or
- **a single device**.

Hold OK on the details of a device and choose *Show only this home* or *Show only this device*, or
use *Devices* in [Config](#config). Everything else is then neither shown nor saved, and also left
out of trends and history report. The first screen shows the choice as its title: the name, or `Home
5A` after the digits that all IDs of that home share (`015A9102`). *Show all devices* ends it. The
choice stays when the app is closed.

*Block* is the opposite: it hides a single device, for example a neighbour's module, until you
unblock it in Config. Blocked devices stay hidden whatever you choose above.

### Names

A name of up to 12 characters replaces the ID on the screens, but not in the CSV files. Hold `_`
on the keyboard for a space. The name of a base station also stands for its home.

### Config

- **Temperature**: °C or °F. CSV files always use °C.
- **Frequency** in MHz: `869.0` (Europe, default) or `916.0` (US). The US one is **experimental
  and has never received a real station**; reports are welcome.
  The others are for research: door and window sensors may use `869.4` (Europe), `916.4` and `922.4`
  (US), and new modules are probably paired at `869.8` or `916.8`. The app then shows devices as
  unknown and saves their raw frames, but does not receive your weather station.
  `EU all` and `US all` search: they go through all frequencies of the region again and again, 11
  seconds on the first and 6.5 on each other. Your weather station is received too, but with gaps.
- **Devices**: [what to show and save](#choose-the-devices): `All`, a home or a single device. Left
  and Right only choose, OK sets it. Only devices received so far are offered.
- **Hide bases**: neither shows nor saves base stations.
- **Blocked**: choose a blocked device, OK unblocks it.
- **CO2 calib.**: choose an indoor module, OK opens its [calibration](#co2-calibration).
- **CO2 alert ppm**: values from this level on are highlighted, 1600 by default.
- **CO2 beep**: beeps for each value received at or above that level. On by default.
- **Screensaver**: starts after 30 seconds, 1 (default) or 2 minutes without a key press, or
  never.
- **Open report**: choose the period, from the last 3 hours to the last year, and OK opens the
  [history report](#trends-and-history).
- **Keep data**: `Forever` (default), or only the last 7, 30, 90 or 180 days. OK sets it, after a
  question. The app then deletes older CSV files and CO2 calibrations now, at each start and on each
  new day. A module whose calibration was deleted shows `raw` again.
- **Delete all data**: deletes all CSV files and calibrations of all devices, after a question.
  Settings, names and blocked devices stay.

### Screensaver

**Tip:** leave the app on *Locate module* to use the Flipper as a display for the nearest
device. Carry it to another room, and it switches to the device there by itself, usually within
20 seconds.

It starts from the list and the detail page, and any key ends it. What it shows depends on that
screen:

- **Temperatures**: average of all outdoor modules, or of the indoor ones if there is no outdoor
  module.
- **CO2 overview**: the highest CO2 level of all calibrated modules.
- **Locate module**: all values of the nearest device; for a base station, the averages of its
  modules and their number by type. It does not start
  while two devices are about equally near.
- **Module status**: battery and link of the nearest module; for a base station, its modules with
  the same signs as on its detail page.
- **Details**: the same as the list you opened them from, but always for that device, however far
  away: its temperature, CO2 level (for a base station, the highest of its modules), all values, or
  battery and link. A device without such a value shows all it has.

A crosshair at the top left means that the values are those of the nearest device. ø before a
number marks an average of several modules, and a flame the demand for heat. A CO2
level above the alert takes turns with the other values, white on black. Old values are not shown;
without any recent one, the screensaver ends.

### Saved readings

Each reading is a row in the CSV file of the day, in `/ext/apps_data/flipatmo/` on the SD
card. The first line of the file names the columns; the last one is the frequency in MHz. Some
devices send too often to save everything:

- **Valves, thermostats and rain gauges**: changes only, but at least one row every 5 minutes. The
  `raw` column has target, opening, demand or count, and the whole frame.
- **Wind gauges**: every reading, with the whole frame, as it is not known yet how gusts are sent.
- **Base stations**: a row every 10 minutes, or sooner after missed polls, with a `raw` column
  such as `02 03 cycle 6.409s M>B 02:12 of 94 B>M 02:3/80 03:0/85`. Its modules are 02 and 03,
  the last two digits of their IDs. It polls every 6.409 seconds (heating systems: about 10.76).
  Since the last row, it did not hear module 02 in 12 of 94 polls (`M>B`, module to base), and
  module 02 had not heard the base in 3 of 80 frames (`B>M`). `value` and `data` are other
  content of the polls, mostly of unknown meaning.
- **Heartbeats of modules**: only until the first full reading, and at most 3. They show that a
  module was near when you passed it quickly. Trends and history report leave them out.
- **At the research frequencies**, such as 869.4 MHz: a row for each frame that differs from the
  last one of that device, and at least one every 5 minutes. The `raw` column has the sync word
  and the whole frame.
- **Settings that decide what is saved**: a row of type `Radio` without an ID when the app starts,
  every hour and after a change, such as `listening at 869.0 MHz; bases hidden; 2 blocked`.

### Trends and history

Both are made from the CSV files, so they only cover times when the app was open.

**Trends** show one device over the last 1 to 24 hours: the latest value in large digits, the
lowest and highest one in small ones. Dots bridge a time without data. For a valve or thermostat, the dashed
line is the target and the low graph below it the opening.

The trends of a **base station** show how reliable its links are: for each module the share of
missed answers, both directions together, with the average and the highest share. For a heating
system, the average demand for heat comes first. Right shows more modules.

The **history report** covers the period chosen in Config, one year at most. It starts with an overview,
which also tells the frequencies listened to. Up/Down changes the device and Right/Left the page:
records, the frequencies it was heard on and the strongest signal, then the highest, average and
lowest value of each kind and when they were received, missed answers, and the CO2 calibration.
Frequencies are not known from files of older versions.

Missed answers come from the rows of the base station, so they are not recorded with *Hide
bases* or while only a single module is shown.

### CO2 calibration

Modules send CO2 as a raw number, and the list shows it as `raw` until you give the app a
reference point. Do this once for each indoor module, in Config or with Left on its detail page:

- **Enter ppm value** (more accurate): type the current value of that module from the Netatmo
  app. It works best while the level is steady.
- **Fresh air (430 ppm)**: takes the lowest level of the last 7 days as fresh air. Air the room
  well for at least 15 minutes before, while the app is open; otherwise all values will be much
  too low.

After that, the app repeats the calibration by itself: when values fall below 430 ppm, and after
7 days if the room was aired. This weekly correction lowers the values by 20 ppm at most, in case the
app was not open during an airing. With a good reference point, values are typically 25 to 45 ppm off
those of Netatmo.

## Protocol

2-FSK at about 100 kbit/s, no encryption. Each module answers the polls of its base and adds its
readings every few minutes. [docs/protocol.md](docs/protocol.md) covers what is known so far: frames,
timing, heating devices, open questions and test frames.

## Receiver design

The sync word differs per station, so the CC1101 delivers a continuous bit stream and
`netatmo_stream_feed()` looks for frames at every bit position. For developers, when changing
`app_radio.c`:

- Do not log or wait in the receiver thread: the FIFO overflows after 5 ms.
- Keep automatic frequency correction off: long runs of zeros drag it off the carrier.
- Never flush while receiving: `SFRX` outside IDLE leaves the CC1101 deaf.

## Build and test

Needs [ufbt](https://github.com/flipperdevices/flipperzero-ufbt) with the SDK that matches your
firmware's API version. Releases use the official SDK 1.5.1 (API 88.2).

```bash
ufbt          # build into dist/
ufbt launch   # build, install and start

# tests on a PC
gcc -std=c11 -Wall -Wextra -Werror -O1 -o /tmp/test_protocol \
    netatmo_protocol.c tests/test_protocol.c -lm && /tmp/test_protocol
gcc -std=gnu11 -Wall -Wextra -Werror -O1 -o /tmp/test_history \
    netatmo_history.c netatmo_protocol.c tests/test_history.c -lm && /tmp/test_history
```

The `netatmo_*` files do not depend on the Flipper. `log info` on the
USB command line shows received frames as hex.

## Credits and license

Based on the [Bresser Weather app](https://github.com/vindolin/flipperzero-bresser-weather) by
Thomas Schüßler (vindolin), version 1.0 from its [earlier
repository](https://github.com/vindolin/Flipper-Bresser-App-sha256-archive). The payload format
comes from `netatmo_thw.c` by Klaus Peter Renner in
[rtl_433](https://github.com/merbanan/rtl_433); this is an independent implementation.

MIT, see [LICENSE](LICENSE). Netatmo is a trademark of its owner; this project is not affiliated
with it.
