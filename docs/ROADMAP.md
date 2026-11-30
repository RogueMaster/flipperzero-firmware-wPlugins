# Status and what's next

Where the project stands, what is known to be wrong, and what hasn't been tried. How each
tested item was tested is in [DEVELOPMENT.md](DEVELOPMENT.md).

## Tested and working

One Flipper Zero, one Kenwood TH-D75, Unleashed firmware (unlshd-095), 441.000 MHz.

- Receive from the radio through MMDVMHost at 0.0-0.1% bit errors; the BER reply back.
- Transmit decoded by the radio (header, voice frames, slow-data text).
- DStarGateway's echo test; linking XRF and XLX reflectors from the radio.
- The setup wizard: calibration from a key-up, the callsign read from the radio's header,
  the fine-tuning test bursts.
- CW ID (800 Hz MCW) on request from MMDVMHost.
- The overload warning (a radio keyed too close).
- Pi-Star 4.3.7 on an emulated Raspberry Pi 3: receive, the BER reply, echo.
- The Linux launcher from a fresh clone (podman).

## Known problems

- **Lost headers.** In the last on-air test 1 key-up in 8 reached MMDVMHost as a "late
  entry" (voice fine, header missed). Before the clock-recovery fix it was 6 in 8. The
  remaining miss was not captured, so its cause is unknown.
- **One freeze.** During rapid settings changes the Flipper once stopped answering on USB
  and needed a reboot. Not reproduced or explained. Settings now retune once after a value
  settles rather than on every step.
- **The modem's USB port is sometimes dead after launch** (2 of 70 launches, only while
  another program had the Flipper's command line open). The launcher probes the port and
  restarts the app once.
- **Official firmware, receive at 434 MHz:** 1 header in 6 before the clock-recovery fix;
  not retested since. This is the frequency official firmware users in the US and Europe
  get, so it is the most important open test.
- **The frequency drifts as the Flipper warms up**; the radio's decode window is only
  1.6-2.4 kHz wide. Rerun the wizard's test step when decoding stops.
- **The fine-tune search** stops at the first pair of offsets that decode rather than
  mapping the whole window, so it can settle 0.4 kHz off the window's middle.

## Not tested yet

- Icom radios. REF reflectors. WPSD. A real Raspberry Pi. Windows (WSL 2). Docker on a
  host where it runs as root (only rootless podman, and docker inside podman, were run).
- The stuck-carrier watchdog has never had to act and has not been forced to.
- A second Flipper (crystal error and receiver behaviour differ from unit to unit).
- Transmit power below +10 dBm across a room; range in general.

## Ideas

- A serial-over-TCP bridge so macOS (whose container VMs can't see USB serial ports) can
  run the host.
- A prebuilt container image, so the first start doesn't compile anything.
- A small web page for the host: callsign, frequency, link and unlink.
- Following the frequency drift automatically from received transmissions.
- The app in the Flipper app catalog.
