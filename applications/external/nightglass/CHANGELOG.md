# Changelog

All notable changes to Nightglass are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project
uses [Semantic Versioning](https://semver.org/).

## [0.1.0] - 2026-12-24

First public release. Built against the official Flipper SDK 1.5.1 (API 88.2).

### Added

- Tonight, Passes, Track, Location, and Update from tag on official firmware.
- SGP4 pass search for ISS (catalog 25544) and Tiangong / CSS (TIANHE)
  (catalog 48274) over the next 48 hours.
- Visible-pass rule: satellite sunlit, sun more than 6° below the horizon,
  and elevation at least 10°.
- Live sky plot, azimuth, elevation, and a single vibration when a visible
  pass starts.
- First-launch location for ZIP 89138: 36.1685, −115.3608, 1017 m, UTC−8.
- Bundled ISS and Tiangong TLEs, written to the SD card if `tles.txt` is
  missing.
- NFC update from an NTAG215 or NTAG216. The old file stays in place unless
  both satellites parse and the checksums match.
- Stale-TLE warning after about 7 days.
- Host tests for the Vallado SGP4 vectors, checksum rejection, and a
  Las Vegas ISS pass search.
- Celestrak fetch script at `scripts/fetch_tles.py`.

### Notes

- Official firmware cannot download orbital elements. Refresh from a
  computer or an NFC tag.
- The Flipper clock is treated as local time. Daylight saving is not applied
  automatically.
