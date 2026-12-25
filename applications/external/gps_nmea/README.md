# GPS for Flipper Zero

A simple Flipper Zero application for NMEA 0183 serial GPS modules, such as the
- Adafruit Ultimate GPS Breakout.

Heavy lifting (NMEA parsing) provided by minmea.

| Position (sample data) | Wrong baud rate | Settings |
|---|---|---|
| ![Main screen: speed, coordinates, altitude, course, satellites and time](img/1.png) | ![Can't read the data: the module may use another baud rate](img/2.png) | ![Settings: speed unit, baud rate, backlight, deep sleep](img/3.png) |

## Usage

The main screen shows the speed, the coordinates, the altitude and the course, with the number of
satellites and the time in the header. Until there is a position it says what is going on:

- **Waiting for data**: the app just started, the baud rate just changed, or deep
  sleep was just turned off.
- **No data**: nothing arrives for 5 seconds. Check the power and the wires.
- **Can't read the data**: something arrives, but it isn't NMEA. The module may use another baud
  rate: press right to try the next one.
- **Looking for satellites**: the module works, but has no position yet.
- **Module is asleep**: deep sleep is on, and the module stopped sending.

Press the OK button for the **settings**:

- **Speed unit**: knots, kilometers per hour or miles per hour.
- **Baud rate**: 9600 by default. 4800, 19200, 38400, 57600 and 115200 are also supported.
- **Backlight**: Auto, or On to keep it always on.
- **Deep sleep**: puts a module that supports it to sleep. Changing the baud rate wakes it. Tested on Telit SE868-A and SL871L-S.

The same settings can be changed on the main screen by holding a button: up for the baud rate,
right for the speed unit, OK for the backlight, down for deep sleep. Press the back button to
**exit** the app.

## Hardware Setup

In RogueMaster, the NMEA UART follows the GPS channel selected in CFW Settings.

Connect the GPS module to power and the USART using GPIO pins 9 (3.3V), 11
(GND), 13 (TX), and 14 (RX), as appropriate.


See the tutorial video - https://www.youtube.com/watch?v=5vSGFzEBp-k from
Lab401 by RocketGod - https://github.com/RocketGod-git for a visual guide to
the hardware setup.

## Confirmed Compatible Modules

* Adafruit Ultimate GPS Breakout
* ATGM336H
* Beitian BN-180
* Beitian BN-220
* Beitian BN-280
* Beitian BN-880
* Beitian BK-250
* Beitian BK-357
* Beitian BK-880Q
* Beitian BE-280
* Beitian BN-280ZF
* Beitian BN-357ZF
* Royaltek RBT-2100LP
* u-blox NEO-6M
* u-blox NEO-7M
* Uputronics u-blox MAX-M8C Pico
* NewHail GNSS Modul

If you have verified this application working with a module not listed here,
please submit a PR adding it to the list.

## Links

Original repo link - https://github.com/ezod/flipperzero-gps
Adafruit Ultimate GPS Breakout: https://www.adafruit.com/product/746
minmea: https://github.com/kosma/minmea
u-blox NEO-6M: https://www.u-blox.com/en/product/neo-6-series
