# LoRa Talk

Text chat for the Flipper Zero over a **REYAX RYLR998** LoRa module (or another RYLRxx8 module with the same AT commands). Chat with another Flipper running LoRa Talk, or with any other device that uses a REYAX module.

**Requires an external RYLR998 module wired to the GPIO header.**

## Features

- Send to one address or broadcast to everyone (address 0)
- Received messages show the sender and signal strength, with vibration, LED and backlight alerts
- Chat history is saved to the SD card
- Edits every module setting: address, network ID, frequency, spreading factor, bandwidth, coding rate, preamble, TX power, password and UART baud rate
- Finds the module at any supported baud rate, so you can't lock yourself out

## Wiring

- Flipper pin 9 (3V3) to RYLR998 pin 1 (VDD)
- Flipper pin 13 (TX) to RYLR998 pin 3 (RXD)
- Flipper pin 14 (RX) to RYLR998 pin 4 (TXD)
- Flipper pin 18 (GND) to RYLR998 pin 5 (GND)

NRST (pin 2) can stay unconnected. While the app runs, it uses the GPIO UART, so the expansion-module service is paused until you exit.

## Usage

- **Chat:** press OK to write a message (up to 240 characters). Hold OK to set the recipient (0 = everyone). Up/Down scrolls and Left/Right pages.
- **Keyboard:** **Aa** is Shift (tap once for one capital letter, twice for caps lock) and **#1** switches to digits and symbols. Holding OK on a letter types it in the opposite case.
- **Module Settings:** change values, then choose **Apply Changes**. Only the changed values are written.
- **Module Info:** shows the firmware version, UID, current settings and estimated airtime.

To talk to each other, two modules need the same network ID, frequency, spreading factor, bandwidth, coding rate, preamble and password. Their addresses must differ. The default band is US 902-928 MHz. Use a frequency that is legal where you are.

Full documentation and wiring diagram: [github.com/patr1k/loratalk](https://github.com/patr1k/loratalk)
