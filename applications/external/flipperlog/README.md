<h1 align="center">FlipperLog</h1>

<p align="center">
  <img src="images/logo.png" alt="flipperlog-logo" width="120px" height="120px"/>
  <br>
  <em>Logs from Arduino and other devices, viewed live on Flipper Zero.</em>
  <br>
</p>

<p align="center">
  <a href="CONTRIBUTING.md">Contributing Guidelines</a>
  ·
  <a href="https://github.com/KostaD02/FlipperLog/issues">Submit an Issue</a>
  ·
  <a href="https://github.com/KostaD02/FlipperLog/releases/latest">Download</a>
  <br>
</p>

<p align="center">
  <a href="https://github.com/KostaD02/FlipperLog/actions/workflows/ci.yml"><img src="https://github.com/KostaD02/FlipperLog/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
</p>

FlipperLog is two things that work together: a Flipper Zero app that shows what a device prints over UART, and an Arduino library that prints it in a form the app can read. The app then knows which lines are errors, counts them, vibrates when one arrives, and tells you when the device went quiet or restarted.

A device does not need the library. Anything it prints is shown, line by line, as plain text.

## Features

- **Live log** - incoming lines in a scrolling view with word wrap, a scrollback and the time each line arrived
- **Levels** - `DEBUG`, `INFO`, `WARN` and `ERROR`, with a filter by level and errors drawn inverted
- **Alerts** - vibration and LED when an error arrives, optionally on warnings too
- **Side panel** - whether the device is online, how many lines of each level came, how often it booted, its free RAM and uptime
- **Save log** - the lines in memory written to a file on the SD card
- **Settings** - pins, baud rate, what a line shows and what the panel shows, all saved on the SD card
- **Help** - the wiring, the buttons and every setting explained on the Flipper itself
- **Arduino library** - levels, values, a boot report, a heartbeat with free RAM, and `print()` / `println()` as on `Serial`

Planned: a screen for `VALUE` lines with minimum, maximum and a graph, a screen for the boot report, and clients for Raspberry Pi and MicroPython.

## Preview

![Log with an error](./images/connected-2.png)

<details>
<summary><strong>More screenshots</strong></summary>
<br>

|                Waiting for a device                |          First lines after boot          |
| :------------------------------------------------: | :--------------------------------------: |
| ![Waiting for data](./images/waiting-for-data.png) | ![First lines](./images/connected-1.png) |

|         Values and messages         |        Online, only heartbeats so far         |
| :---------------------------------: | :-------------------------------------------: |
| ![Values](./images/connected-3.png) | ![No logs yet](./images/connected-idle.png)   |

|        Device stopped sending         |        Side panel set to Device         |
| :-----------------------------------: | :-------------------------------------: |
| ![Offline](./images/disconnected.png) | ![Device panel](./images/panel-device.png) |

|             Side panel hidden              |             Heartbeat lines shown              |
| :----------------------------------------: | :--------------------------------------------: |
| ![Full width](./images/panel-hidden.png) | ![Heartbeats](./images/heartbeat-lines.png) |

|            Time as device uptime            |        Time as the device's milliseconds        |
| :-----------------------------------------: | :---------------------------------------------: |
| ![Uptime](./images/time-uptime.png) | ![Millis](./images/time-millis.png) |

|            Menu            |              Log saved               |
| :------------------------: | :----------------------------------: |
| ![Menu](./images/menu.png) | ![Log saved](./images/log-saved.png) |

|             Help             |  Settings: connection and scrollback   |
| :--------------------------: | :------------------------------------: |
| ![Help](./images/help-1.png) | ![Settings 1](./images/settings-1.png) |

|       Settings: which lines show       |    Settings: time, label and panel     |
| :------------------------------------: | :------------------------------------: |
| ![Settings 2](./images/settings-2.png) | ![Settings 3](./images/settings-3.png) |

|      Settings: offline and alerts      |   Settings: alert vibration and LED    |
| :------------------------------------: | :------------------------------------: |
| ![Settings 4](./images/settings-4.png) | ![Settings 5](./images/settings-5.png) |

</details>

## Getting started

1. Download the `.fap` for your firmware from the [latest release](https://github.com/KostaD02/FlipperLog/releases/latest) and copy it to `SD Card/apps/GPIO/` with qFlipper
2. Download **Source code (zip)** from the same release and add it in the Arduino IDE with **Sketch → Include Library → Add .ZIP Library**
3. Wire the board as shown under [Wiring](#wiring)
4. Open **File → Examples → FlipperLog → Simple** and upload it
5. On the Flipper open **Apps → GPIO → FlipperLog**, press **OK**, open **Settings** and set **Baud rate** to `9600`

Press the button on the board and the lines appear on the Flipper.

## Wiring

Two wires are enough:

| Device | Flipper Zero                                         |
| ------ | ---------------------------------------------------- |
| TX     | Pin 14 (RX), or pin 16 when **UART pins** is `15, 16` |
| GND    | Any GND pin: 8, 11 or 18                             |

Flipper Zero uses 3.3 V logic and its documentation advises against connecting 5 V signals. A 5 V board such as the Uno or Nano needs a voltage divider on its TX line: 1 kΩ between the device TX and the Flipper RX pin, and 2 kΩ between the Flipper RX pin and GND. A 3.3 V board connects directly.

The wiring of the `Simple` example, with its button and LED:

<p align="center">
  <img src="images/simple-wiring.svg" alt="Wiring of the Simple example on a breadboard" width="100%"/>
</p>

Without the shared GND the Flipper receives noise, which shows up as lines of `?`. The same happens when the baud rate does not match.

## The app

### Screen

<p align="center">
  <img src="images/connected-2.png" alt="The log screen with an error line" width="544px"/>
</p>

- **Top row** - the baud rate, the app name and the OK button hint
- **Status row** - `LIVE` while the newest line is on screen, or how many lines are below while scrolled back
- **Log** - each line with the time, its type and the message. An `ERROR` is drawn inverted, and a line the app does not recognise is shown as it arrived
- **Side panel** - what the device is doing, without scrolling. Its first row is the state: `Online` while lines arrive, `Offline` when the device stopped sending, `No UART` when the pins are in use. The rows below depend on the **Side panel** setting:

| Side panel | Row                        | Shows                                                                                    |
| ---------- | -------------------------- | ---------------------------------------------------------------------------------------- |
| `Counts`   | `Err`, `Wrn`, `Inf`, `Dbg` | `ERROR`, `WARN`, `INFO` and `DEBUG` lines since the log was cleared                       |
| `Device`   | `Boot`                     | Times the device started: every `BOOT` line, and every time its uptime jumped backwards   |
| `Device`   | `RAM`                      | Free RAM from the last `HEARTBEAT`                                                        |
| `Device`   | `Up`                       | Time since the device started, from its last line                                         |

Until the first line arrives, the whole screen below the top row says how to wire the device and which baud rate the app is listening at.

A device that sends `HEARTBEAT` counts as offline after two missed intervals. Any other device counts as offline after the **Offline after** setting.

### Buttons

| Button            | Action                                   |
| ----------------- | ---------------------------------------- |
| **Up** / **Down** | Scroll through the lines, hold to repeat |
| **Right**         | Jump back to the newest line             |
| **OK**            | Open the menu                            |
| **Back**          | Close the app                            |

### Menu

- **Save log** - writes the lines in memory to `SD Card/apps_data/flipperlog/log_<date>_<time>.txt` and shows the file name. The file holds the lines in the [log format](#log-format), with their uptime
- **Clear log** - empties the list and resets the side panel
- **Settings** - see below
- **Help** - the wiring, the buttons, the side panel and every setting, on the Flipper itself

### Settings

Changes are saved to `SD Card/apps_data/flipperlog/settings.conf` and applied when the settings screen is closed.

| Setting             | Default  | Effect                                                                                                    |
| ------------------- | -------- | --------------------------------------------------------------------------------------------------------- |
| **UART pins**       | `13, 14` | Pins `13, 14` (USART) or `15, 16` (LPUART). The second number is the RX pin                               |
| **Baud rate**       | `115200` | `9600`, `19200`, `38400`, `57600`, `115200`, `230400`, `460800` or `921600`. It has to match the device   |
| **Scrollback**      | `200`    | Lines kept in memory: `50`, `100`, `200` or `400`. Long lines reduce the real number                      |
| **Min level**       | `Debug`  | Lowest level shown: `Debug`, `Info`, `Warn` or `Error`. Hidden lines stay in memory                       |
| **Other lines**     | `Show`   | `Hide` leaves only the four levels on screen                                                              |
| **Heartbeat lines** | `Hide`   | `Show` lists every `HEARTBEAT` in the log. The side panel reads them either way                           |
| **Level label**     | `Word`   | How the type is written after the time: `Word` (`Info`), `Letter` (`I`) or `Hide`                         |
| **Time**            | `Clock`  | `Clock` is when the line arrived, `Uptime` is the time since the device started, `Millis` is the number the device sent, or `Hide` |
| **Side panel**      | `Counts` | `Counts` or `Device` picks what the panel shows, `Hide` gives the log the full width                      |
| **Offline after**   | `10 s`   | When a device without heartbeats counts as offline: `Off`, `5 s`, `10 s`, `30 s` or `60 s`                |
| **Alert on**        | `Error`  | Which lines raise an alert: `Off`, `Error` or `Warn+Error`. At most one alert per second                  |
| **Alert vibration** | `On`     | Vibrate on an alert                                                                                       |
| **Alert LED**       | `On`     | Blink the LED red on an alert                                                                             |

`Uptime` and `Millis` come from the device, so a plain line, which carries no number, shows no time in those two modes.

### Dolphin

Using the app feeds the Flipper's dolphin: opening it counts as starting an app, and the first line a device sends in a session counts as using the UART. The firmware decides how much experience that is worth and caps it per day.

## Arduino library

```cpp
#include <FlipperLog.h>

void setup() {
  Serial.begin(115200);

  FlipperLog.begin(Serial, F("greenhouse"));
  FlipperLog.info(F("Boot ok"));
}

void loop() {
  FlipperLog.update();

  float temp = readTemp();
  FlipperLog.value(F("temp"), temp, F("C"));

  if (temp > 40) {
    FlipperLog.warn(F("Too hot: "), temp, F(" C"));
  }
}
```

The library writes to any `Print`, so hardware `Serial` and `SoftwareSerial` both work. It keeps no text in RAM: every piece is printed as it is passed in.

### Moving a sketch that already uses Serial

`FlipperLog` is a `Print` itself, so it has the same `print()` and `println()` as `Serial`. Replace `Serial.print` with `FlipperLog.print` and every finished line arrives as a log line with a level:

```cpp
FlipperLog.print("Sensor value: ");
FlipperLog.println(analogRead(A0));
```

A library that takes a `Print` or `Stream` for its debug output can be given `FlipperLog` too.

Output that never passes through the library, such as a `Serial.println()` on the same port, still reaches the Flipper. It is shown as a plain line with the time it arrived.

### API

| Call                                                 | Does                                                                           |
| ---------------------------------------------------- | ------------------------------------------------------------------------------ |
| `begin(output)`, `begin(output, name)`               | Sets where lines go and sends `BOOT`. Call `Serial.begin()` yourself first     |
| `update()`                                           | Sends `HEARTBEAT` when it is due. Call it from `loop()`                        |
| `debug(...)`, `info(...)`, `warn(...)`, `error(...)` | Sends one line. Takes any number of pieces, each printed like `Serial.print`   |
| `value(name, number)`, `value(name, number, unit)`   | Sends one `VALUE`. The name has no spaces, the unit is up to 4 letters or `%`  |
| `print(...)`, `println(...)`                         | The same calls `Serial` has. The line is sent when it ends, at the print level |
| `setLevel(level)`                                    | Drops lines below `level` while the sketch runs                                |
| `setPrintLevel(level)`                               | The level `print()` and `println()` lines are sent at, `INFO` at start         |
| `setHeartbeatInterval(milliseconds)`                 | Changes the heartbeat interval, `0` stops it                                   |

Levels are `FLIPPERLOG_LEVEL_DEBUG`, `FLIPPERLOG_LEVEL_INFO`, `FLIPPERLOG_LEVEL_WARN`, `FLIPPERLOG_LEVEL_ERROR` and `FLIPPERLOG_LEVEL_NONE`.

Wrap text in `F()` to keep it in flash. A message must not contain a line break. Do not log from an interrupt handler.

### Options

Every feature can be switched off when the sketch is compiled, which removes its code from the build. Define an option above the include:

```cpp
#define FLIPPERLOG_LEVEL FLIPPERLOG_LEVEL_INFO
#define FLIPPERLOG_FREE_RAM 0
#include <FlipperLog.h>
```

| Option                          | Default                  | Effect                                                                                       |
| ------------------------------- | ------------------------ | -------------------------------------------------------------------------------------------- |
| `FLIPPERLOG_ENABLED`            | `1`                      | `0` turns every call into nothing, for a build without logging                               |
| `FLIPPERLOG_LEVEL`              | `FLIPPERLOG_LEVEL_DEBUG` | Calls below this level are removed from the build, their text included                       |
| `FLIPPERLOG_PRINT`              | `1`                      | `print()` and `println()`. `0` removes them and saves about 500 bytes of flash and 36 of RAM |
| `FLIPPERLOG_PRINT_LEVEL`        | `FLIPPERLOG_LEVEL_INFO`  | The level of `print()` and `println()` lines at start                                        |
| `FLIPPERLOG_BOOT_DETAILS`       | `1`                      | `board`, `clock`, `built` and `library` in the `BOOT` line                                   |
| `FLIPPERLOG_RESET_REASON`       | `1`                      | `reset` in the `BOOT` line                                                                   |
| `FLIPPERLOG_CLEAR_RESET_FLAGS`  | `1`                      | Clears the AVR reset flags after reading them, so each boot reports its own cause            |
| `FLIPPERLOG_HEARTBEAT`          | `1`                      | The `HEARTBEAT` line                                                                         |
| `FLIPPERLOG_HEARTBEAT_INTERVAL` | `5000`                   | Milliseconds between heartbeats at start                                                     |
| `FLIPPERLOG_FREE_RAM`           | `1`                      | `free_ram` in the `HEARTBEAT` line                                                           |
| `FLIPPERLOG_DECIMALS`           | `2`                      | Digits after the decimal point of a `float`                                                  |
| `FLIPPERLOG_BOARD`              | Detected                 | Board id as a string, for boards the library does not know                                   |

The options are read where `FlipperLog.h` is included. A sketch split over several files needs the same options in each of them.

On an Uno, the library with everything on adds about 1.9 KB of flash and 50 bytes of RAM to a sketch that already prints over `Serial`. With `print()`, boot details, reset reason and heartbeat off it adds about 430 bytes and 3 bytes.

### Boards

Built and size-checked for the Uno, the Nano and the 8 MHz Pro Mini. Other architectures are not tested yet: the reset reason is `unknown` outside AVR, and free RAM is written for AVR, ESP32 and ESP8266 only.

`SoftwareSerial` keeps pins 0 and 1 free for USB on an Uno or Nano, which is what the `Simple` example does. Use a moderate baud rate with it, such as 9600 or 38400, and set the same on the Flipper.

The reset reason is `unknown` on a stock Uno or Nano: their bootloader clears it before the sketch starts.

## Log format

One record per line, in plain text, so the output stays readable in the Arduino Serial Monitor:

```
BOOT 2 protocol=1 name=greenhouse board=uno clock=16000000 built=2026-11-29T14:02:11 library=1.0.0 reset=watchdog
INFO 15 Boot ok
VALUE 1020 temp=23.4C
WARN 4980 Soil dry
HEARTBEAT 5000 interval=5000 free_ram=1184
ERROR 13001 DHT22 not responding
DEBUG 13050 retry 1
this line came from a plain Serial.println
```

The library prints this for you. A sketch without the library can print the same lines by hand:

```cpp
Serial.print("ERROR ");
Serial.print(millis());
Serial.println(" DHT22 not responding");
```

> The app reads the four levels and `HEARTBEAT` today. `VALUE` and `BOOT` lines are shown in the log but do not have screens of their own yet.

### Transport

- UART, 8 data bits, no parity, 1 stop bit, no flow control
- Both ends must use the same baud rate, the format does not negotiate it
- One-way: device TX to Flipper RX. The other direction is reserved

### Lines

- A line ends with `\n`. A `\r` is dropped, so `println()` output works
- Empty lines are ignored
- A line holds up to 200 characters. A longer one is split
- A line that never gets its `\n` is shown once the device has been quiet for 250 ms
- Printable ASCII only. A tab is shown as a space, any other byte as `?`

### Records

```
<TYPE> <uptime> <payload>
```

| Field     | Format                                                                     |
| --------- | -------------------------------------------------------------------------- |
| `TYPE`    | One of the words below in upper case, or its first letter alone            |
| `uptime`  | Milliseconds since the device booted: 1 to 10 digits, at most `4294967295` |
| `payload` | The rest of the line. May be empty                                         |

The fields are separated by exactly one space. `uptime` is `millis()` on Arduino, which wraps to `0` after about 49.7 days.

| Type        | Payload | Meaning                                                |
| ----------- | ------- | ------------------------------------------------------ |
| `DEBUG`     | Text    | Detail for development                                 |
| `INFO`      | Text    | Normal events                                          |
| `WARN`      | Text    | Something unexpected that the device handled           |
| `ERROR`     | Text    | Something failed. This is the level that raises alerts |
| `VALUE`     | Pairs   | Named measurements                                     |
| `BOOT`      | Pairs   | The device has just started                            |
| `HEARTBEAT` | Pairs   | The device is alive, with its health figures           |

The first letter of a type works in its place, so `I 15 Boot ok` is the same line as `INFO 15 Boot ok`. The library always sends the full word, which is easier to read in a serial monitor.

Every other line is shown as plain text. That covers sketches that do not use a library, lines damaged on the wire, and record types added by a newer library.

### Pairs

`VALUE`, `BOOT` and `HEARTBEAT` carry `key=value` pairs separated by single spaces.

- `key` is 1 to 16 characters from `A-Z`, `a-z`, `0-9`, `_`, `.`, `-`
- `value` is 1 or more printable characters without spaces
- A pair that cannot be read is skipped, the rest of the line still counts

### `VALUE`

```
VALUE 12500 temp=23.4C hum=41% rpm=-120
```

The value is a number, optionally followed by a unit:

- Number: optional `-`, digits, optionally `.` and more digits. No exponent
- Unit: 1 to 4 characters from `A-Z`, `a-z`, `%`. It is displayed, never interpreted

Anything else, such as the `nan`, `inf` and `ovf` Arduino prints for floats it cannot show, is displayed as text.

### `BOOT`

The first line after the device starts. Seeing it in the middle of a session means the device was reset.

| Key        | Meaning                                                   |
| ---------- | --------------------------------------------------------- |
| `protocol` | Version of this format. Required, and the first pair: `1` |
| `name`     | Device name chosen by the user                            |
| `board`    | Board id, for example `uno`, `nano`, `promini`            |
| `clock`    | CPU clock in Hz                                           |
| `built`    | When the firmware was compiled                            |
| `library`  | Version of the client library                             |
| `reset`    | Why the device restarted                                  |

`reset` is one of `power_on`, `external` (reset pin or button), `brown_out`, `watchdog`, `software` or `unknown`. Several causes are joined with commas: `reset=power_on,brown_out`.

### `HEARTBEAT`

Sent at a fixed interval, so a device that stops talking can be told apart from one with nothing to say.

| Key        | Meaning                                    |
| ---------- | ------------------------------------------ |
| `interval` | Milliseconds between two `HEARTBEAT` lines |
| `free_ram` | Free RAM in bytes                          |

`interval` is repeated on every line, so a Flipper connected long after boot still learns it. The device counts as offline after two intervals without any line.

### Reset detection

A reset is counted on a `BOOT` line, or when the `uptime` of a line is lower than the one before it. A drop from the last minute before `4294967295` to the first minute after `0` is the counter wrapping, not a reset.

## Firmware

FlipperLog is one source built for two firmwares, because their API versions differ and a `.fap` runs only on the one it was built for. Every release carries one file for each.

| Firmware | File in a release                  | Status                                               |
| -------- | ---------------------------------- | ---------------------------------------------------- |
| Official | `FlipperLog-<version>-official.fap` | Developed and tested against the release channel     |
| Momentum | `FlipperLog-<version>-momentum.fap` | Built against the release channel, tested on the dev channel |

If the Flipper says the app is outdated, update the firmware to its latest release.

## Contributing

Bug reports and feature requests are welcome via [GitHub Issues](https://github.com/KostaD02/FlipperLog/issues).

Please refer to the [Contributing Guidelines](CONTRIBUTING.md) for the development setup and the process for submitting pull requests.

## License

[MIT](./LICENSE) © Konstantine Datunishvili
