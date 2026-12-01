# Status and what's next

Where the project stands, what is known to be wrong, and what hasn't been tried. How each
tested item was tested is in [DEVELOPMENT.md](DEVELOPMENT.md).

## Tested and working

One Flipper Zero and one Kenwood TH-D75, on Unleashed firmware (unlshd-095) at 441.000 MHz
and on official firmware 1.5.1 at 434.000 MHz.

- Receive from the radio through MMDVMHost at 0.0-0.1% bit errors; the BER reply back.
- Transmit decoded by the radio (header, voice frames, slow-data text).
- DStarGateway's echo test; linking XRF, XLX and REF reflectors from the radio.
- The setup wizard: calibration from a key-up, the callsign read from the radio's header,
  the fine-tuning test bursts.
- CW ID (800 Hz MCW) on request from MMDVMHost.
- The overload warning (a radio keyed too close).
- Pi-Star 4.3.7 on an emulated Raspberry Pi 3: receive, the BER reply, echo.
- The Linux launcher from a fresh clone (podman).
- The macOS launcher with Docker Desktop (Apple silicon), through the serial-to-UDP bridge:
  13 transmissions at BER 0.0%, REF reflectors linked, the BER reply and reflector traffic
  heard on the radio.
- Official firmware 1.5.1 at 434.000 MHz, from a blank install: the wizard, receive
  (11 of 11 headers), arming, the BER reply and echo. The wizard shows "Listen only"
  one channel step outside 433.05-434.79 MHz, and the status screen shows "TX armed:
  not here" when the host asks for 441.000.

## Known problems

- **Lost headers.** Over the last evening of use 1 key-up in 47 reached MMDVMHost as a
  "late entry" (voice fine, header missed). Before the clock-recovery fix it was 6 in 8.
  The remaining misses were not captured, so their cause is unknown.
- **One freeze.** During rapid settings changes the Flipper once stopped answering on USB
  and needed a reboot. Not reproduced or explained. Settings now retune once after a value
  settles rather than on every step.
- **The modem's USB port is sometimes dead after launch** (2 of 70 launches, only while
  another program had the Flipper's command line open). The launcher probes the port and
  restarts the app once.
- **The frequency drifts as the Flipper warms up**; the radio's decode window is only
  1.6-2.4 kHz wide. Rerun the wizard's test step when decoding stops.
- **The fine-tune search** stops at the first pair of offsets that decode rather than
  mapping the whole window, so it can settle 0.4 kHz off the window's middle.

## Not tested yet

- Icom radios. WPSD. A real Raspberry Pi. Windows (WSL 2). Podman machine on a Mac. Docker on a
  host where it runs as root (only rootless podman, and docker inside podman, were run).
- The stuck-carrier watchdog has never had to act and has not been forced to.
- A second Flipper (crystal error and receiver behaviour differ from unit to unit).
- Transmit power below +10 dBm across a room; range in general.

## Ideas

- A prebuilt container image, so the first start doesn't compile anything.
- A small web page for the host: callsign, frequency, link and unlink.
- Following the frequency drift automatically from received transmissions.
- The app in the Flipper app catalog.
