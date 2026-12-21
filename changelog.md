v1.2:
- Hold OK for Auto Hunt. Search the selected frequency, priority channels and 400–406 MHz in 10 kHz steps.
- Alert on a valid RS41 ID and resume searching after eight seconds without a matching frame.
- Tune manually by 10 kHz, or 100 kHz on a long press. Start at 403.920 MHz.
- Collect fresh calibration data when the sonde ID changes.

v1.1:
- External CC1101 module support via GPIO SPI header (LEFT key to toggle INT/EXT)
- Signal quality history bar: last 10 packet outcomes displayed as filled/outline boxes
- Pin wiring help screen (long-press LEFT)
- IN/EX radio source indicator in header
- GPL-3.0 license

v1.0:
- Live RS41 radiosonde decoding via built-in CC1101
- Reed-Solomon error correction RS(156,132) x2 interleaved codewords
- GPS position, altitude, satellite count
- Temperature and pressure (RS41-SGP) with full sensor calibration
- RSSI display
- Frequency scanner 400–406 MHz with bar-graph RSSI display
- Frequency tunable 400.1–406.0 MHz in 0.1 MHz steps
