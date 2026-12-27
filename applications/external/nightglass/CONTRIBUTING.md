# Contributing to Nightglass

Nightglass is a Flipper Zero FAP that predicts visible ISS and Tiangong
passes on **official firmware**. Keep changes compatible with a stock
Flipper. Do not require custom firmware, extra radios, or network access
from the device.

## Before you start

1. Read the [README](README.md) for install, screens, and the visible-pass
   rule.
2. Open an issue for a bug or a feature before a large change.
3. Keep pull requests focused. Orbit math, the Flipper UI, NFC TLE import,
   docs, and host tests can land separately.

## Build and test

Use the official release SDK, currently 1.5.1 / API 88.2:

```
python3 -m pip install --user ufbt
ufbt update --channel=release
ufbt
```

The FAP is `dist/nightglass.fap`. Do not commit `dist/`, `.vscode/`, or
`*.fap`.

Run the host tests before you open a pull request:

```
gcc -O2 -Wall -Wextra -o /tmp/test_nightglass tests/test_nightglass.c sgp4.c tle.c astro.c passes.c -lm
/tmp/test_nightglass
```

Those tests check the published SGP4 vectors for objects 88888 and 00005,
reject a bad TLE checksum, and require ISS passes over Las Vegas from the
shipped element set.

## What to preserve

- Official firmware only. Nightglass is copied to `/ext/apps/Tools/`.
- The 48-hour pass search must keep yielding on the Flipper so the app
  thread does not starve firmware.
- First-launch location stays ZIP 89138 unless the change is about
  Location itself: 36.1685, -115.3608, 1017 m, UTC-8.
- NFC update still requires both ISS and Tiangong, with matching
  checksums, before `tles.txt` is replaced.
- Bundled TLEs in `data/tles.txt` and `nightglass.c` stay in the
  three-line name / line 1 / line 2 form.

## Pull requests

- Describe the user-visible change.
- Say how you tested: host tests, `ufbt` build, and Flipper check if you
  ran one.
- Update `README.md` or `CHANGELOG.md` when install steps, screens, or
  defaults change.
- Do not add telemetry, accounts, or a network client to the FAP.
