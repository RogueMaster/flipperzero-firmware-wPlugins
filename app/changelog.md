## v0.2

First-time setup and everyday use.

- Setup wizard on first launch, in 3 steps:
  - Frequency: starts on one your firmware can transmit on (others are listen-only)
  - Key your radio: calibrates the Flipper's crystal against your radio and reads your
    callsign from its transmission (confirm it, or type another on the Flipper keyboard)
  - A 3-second test transmission that fine-tunes itself to your radio: 0.8 kHz steps out
    to ±2.4 kHz, then the 0.4 kHz points in between, then the other polarity
- Settings saved as soon as you change them; scrolling settings list; "calibrate from the
  last signal heard"
- Defaults that work: +10 dBm, normal polarity, 441.000 MHz (434.000 on official firmware)
- CW ID (800 Hz MCW, 20 wpm) when MMDVMHost asks for it and TX is armed
- A watchdog thread to drop the carrier if the transmitter is ever left keyed
- The app closes cleanly when asked by the system (loader close, ufbt launch)
- Overload warning: when a radio is keyed so close (or so loud) that nothing decodes, the
  Flipper plays a "sad trombone" with red flashes and a buzz, and shows "Signal too strong!
  Move the radio away or use low power". A strong signal that decodes never triggers it.
- A happy arpeggio when the wizard hears your radio on frequency, when you confirm the test
  showed, and on the first clean decode after an overload warning
- The wizard calibrates from a transmission even when its header is lost (voice frames
  still decode); the callsign then comes from the keyboard. Not yet exercised on air
- Receiver: headers are no longer lost when the Flipper is a few hundred Hz off your
  radio (the start of a transmission arrived lopsided; the clock recovery now measures
  that on the preamble and follows it as it fades). On air: 46 of 47 headers on Unleashed
  at 441 MHz and 11 of 11 on official firmware at 434 MHz, where it was 2 of 8 and 1 of 6
- The host can transmit only after TX is armed. The wizard's test bursts are the app's
  own: the host is refused while one goes out, and Back stops it
- Settings changed during a transmission apply when it ends
- With a host connected, the wizard and settings show the frequency the host has set
- Leaving the fine-tuning test early puts the correction and polarity back
- Transmit is refused closer than 3.6 kHz to a band edge
- In USB "Pi-Star" mode, the text FLIPPER-CLI + Enter on the serial port switches back to
  "PC" (the Flipper's command line returns) without touching the Flipper
- Settings > USB: "PC" (two ports: the Flipper's CLI and the modem) or "Pi-Star" (one
  port, the modem, which is what Pi-Star and WPSD expect at /dev/ttyACM0)

## v0.1

- D-STAR receive and transmit on the CC1101 (GFSK, 4800 bit/s), header FEC, slow data
- MMDVM serial protocol v2 (D-Star only) on a second USB serial port
- Monitor mode: shows who is talking, with frequency-offset readout
