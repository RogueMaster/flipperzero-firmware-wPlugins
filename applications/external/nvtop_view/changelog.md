## v0.2

- Keep backlight on while monitoring (OK toggles on and off; automatically restored on exit)
- Switch to event-driven LCD redraws instead of polling at 10 Hz
- Increase disconnect timeout to 5 seconds so slower host polling intervals do not flicker
- Handle USB dual-CDC setup errors cleanly instead of crashing

## v0.1

- Initial release: GPU utilization, memory, and power bars, temperature, wattage, VRAM GiB, host CPU/RAM, and 64-sample sparkline over USB CDC channel 1
- Multi-GPU cycling with Left and Right across detected GPUs (up to 4)
