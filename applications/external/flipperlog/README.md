# FlipperLog

Shows what a device prints over UART, live, and understands log levels.

Wire an Arduino or any other board to the GPIO pins and its output appears line by line. Lines that carry a level are counted, filtered and marked, an error makes the Flipper vibrate, and a side panel shows whether the device is still sending.

## Wiring

- Device TX to Flipper pin 14 (RX)
- Device GND to a Flipper GND pin: 8, 11 or 18
- A 5 V board needs a voltage divider on its TX line: 1 kOhm from TX to pin 14, and 2 kOhm from pin 14 to GND

Pins 15 and 16 can be used instead, see Settings.

## Usage

- **Up** and **Down** scroll through the lines
- **Right** jumps back to the newest line
- **OK** opens the menu: Save log, Clear log, Settings and Help
- **Back** closes the app

Set **Baud rate** in Settings to the one the device uses. Lines made of question marks mean the baud rate does not match or GND is not connected.

## Log levels

A line is treated as a log line when it starts with DEBUG, INFO, WARN or ERROR, followed by the milliseconds since the device started and the message:

- INFO 1500 Boot ok
- ERROR 13001 Sensor not responding

Any other line is shown as plain text, so a device needs no changes to be used.

## Arduino library

The FlipperLog library for Arduino prints these lines for you, together with a heartbeat and the free RAM of the board. It is in the same repository as this app, with an example sketch and the full description of the format.

## Features

- Scrolling log with word wrap and a scrollback of up to 400 lines
- Filter by level, with errors drawn inverted
- Vibration and LED on errors, optionally on warnings
- Side panel with the device state, line counts, boots, free RAM and uptime
- Save the log to the SD card
- Help screen that explains the wiring and every setting
