# GPU nvtop

Live nvtop-style GPU monitor on your Flipper Zero over USB.

When launched, the app switches USB to dual CDC mode and listens on channel 1 (if02), leaving the normal CLI serial port (if00) available. Pressing Back exits cleanly and restores your previous USB and backlight settings.

## Display

- Top line: GPU index, utilization %, temperature (C), and power draw (W)
- Progress bars: UTL (GPU utilization), MEM (VRAM usage), and PWR (power vs. limit)
- Footer: VRAM in GiB plus host CPU% and RAM%
- Bottom: 64-sample rolling GPU utilization sparkline
- Idle screen: shows Waiting for host... after 5 seconds without a frame

## Controls

- Left / Right: switch between detected GPUs (up to 4)
- OK: toggle backlight keep-on (enabled by default; restored automatically on exit)
- Back: exit and restore normal USB mode

## Host setup

Install the zero-dependency Linux Python daemon from [1quirino/flipper-nvtop](https://github.com/1quirino/flipper-nvtop).

Or stream newline-delimited ASCII lines to USB CDC channel 1 from any host script in this format:

**U idx util memUsedMiB memTotMiB tempC powerW powerLimW cpu ram**
