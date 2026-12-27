# Nightglass

![Nightglass hero: a white Flipper Zero with orange controls on desert rock under a night sky](docs/images/nightglass-hero.jpg)

Nightglass is a Flipper Zero app that predicts visible passes of the ISS and
Tiangong and tells you where to look. It runs on **official firmware** from the
SD card. It uses the clock, screen, buttons, vibration motor, NFC reader, and a
TLE file. It does not receive satellite radio, and it never talks to the
internet.

A pass counts as **visible** when all three are true:

- the satellite is in sunlight
- the sky is dark (sun more than 6° below the horizon)
- the satellite is at least 10° above the horizon

Default observing site is ZIP **89138**: latitude **36.1685**, longitude
**−115.3608**, altitude **1017 m**, UTC offset **−8**.

## Screens

| Tonight | Passes |
| --- | --- |
| ![Tonight screen](docs/images/screen-tonight.png) | ![Passes screen](docs/images/screen-passes.png) |

| Track | Location |
| --- | --- |
| ![Track sky plot](docs/images/screen-track.png) | ![Location for ZIP 89138](docs/images/screen-location.png) |

- **Tonight.** Local time, sun height, moon phase, sky darkness, and the next
  pass you can see. `TLE age` is the age of the oldest element set.
- **Passes.** The next 48 hours: rise time, highest elevation, compass
  direction at that peak, and `vis` or `no`. Up/Down select a row. OK opens
  Track on that pass.
- **Track.** Live azimuth, elevation, countdown, and a 128×64 sky plot. North
  is at the top of the circle. A filled dot is above the horizon; a ring is
  below it. Left/Right change the selected pass. The motor pulses once when a
  visible pass starts.
- **Location.** Latitude, longitude, altitude, and UTC offset. Left/Right pick
  a field. Up/Down nudge it (hold for a larger step). OK saves. Back cancels.
- **Update from tag.** Read a fresh TLE from an NTAG215 or NTAG216. The old
  file stays in place unless both satellites parse and the checksums match.

## Install

Nightglass is an ordinary FAP. Leave official firmware in place.

1. Build the app, or take `nightglass.fap` from a release when one is published.
2. Copy `nightglass.fap` to `SD Card/apps/Tools/` with qFlipper, the Flipper
   mobile app file manager, or by putting the microSD card in the computer.
   On the device that path is `/ext/apps/Tools/nightglass.fap`.
3. Copy `data/tles.txt` to `/ext/apps_data/nightglass/tles.txt`
   (`SD Card/apps_data/nightglass/tles.txt`). You can skip this copy: first
   launch writes the bundled ISS and Tiangong set if the file is missing.
   That bundled set ages, so refresh it before you rely on the times.
4. Open **Apps → Tools → Nightglass**.

### Build from source

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and build
against the current official release SDK:

```
python3 -m pip install --user ufbt
ufbt update --channel=release
ufbt
```

The FAP is `dist/nightglass.fap`. This tree was built with official SDK
**1.5.1**, target 7, API **88.2**.

Host tests for the orbit math:

```
gcc -O2 -Wall -Wextra -o /tmp/test_nightglass tests/test_nightglass.c sgp4.c tle.c astro.c passes.c -lm
/tmp/test_nightglass
```

The tests check the published SGP4 vectors for objects 88888 and 00005, reject
a bad TLE checksum, and require at least one ISS pass over Las Vegas in 48
hours from the shipped element set.

## First launch

On first launch Nightglass creates `/ext/apps_data/nightglass/` and writes:

```
lat=36.1685
lon=-115.3608
alt=1017
utc_offset=-8
```

That is ZIP 89138 in December (Pacific Standard Time). If you observe from
somewhere else, set Location before you trust the times. See
[Set location](#set-location).

The Flipper clock is treated as **local** time. UTC is local time minus the
saved UTC offset. Confirm the Flipper clock is correct, including the date,
before a pass.

If `tles.txt` is missing, Nightglass writes the bundled ISS (`ISS (ZARYA)`,
catalog 25544) and Tiangong (`CSS (TIANHE)`, catalog 48274) set so the app
still opens. Tonight then shows `TLE age`. After about 7 days it shows
`TLE STALE`.

The menu search covers 48 hours for both satellites. Give the first launch a
few seconds; later menu opens reuse that list.

## Use cases

### Watch tonight

You want one answer: is anything worth going outside for?

1. Open Nightglass and choose **Tonight**.
2. Read the sky line. `Daylight` and `Twilight` mean a pass can still be
   above the horizon and marked `no`. Wait until the line says `Sky dark`.
3. The next visible pass is the satellite name and local time, then
   `max` elevation and compass direction, then `vis`.
4. If the line says `above, not visible`, something rises in the next 48
   hours, but it fails the sunlight, darkness, or 10° test.
5. If `TLE age` is more than a few days, or the last line says `TLE STALE`,
   refresh the elements first.

The screenshots in this README were taken on official firmware with the
89138 location. Tonight showed Tiangong at 17:01, max 45° in the northeast,
visible, with TLEs 37 hours old. Treat those numbers as a device capture, not
as a forecast for another night.

### Find the next visible pass

1. Open **Passes**.
2. Scan the `vis` rows. `no` means the satellite is up, but you will not see
   it: daylight, twilight, Earth shadow, or a peak below 10°.
3. Note the rise time, peak elevation, and peak direction. A 45° pass is
   easy. A 15° pass needs a clear horizon in that direction.
4. Press OK on the row you want. Track opens on that pass.

ISS rows are labeled `ISS`. Tiangong rows are labeled `TG`.

### Track a pass

1. Open **Track**, or press OK on a Passes row.
2. Before rise, the status is `Below horizon` and the countdown is
   `Rise in M:SS`. Face the rise direction from Passes, not the live azimuth
   of a satellite that is still under the horizon.
3. After rise, follow the filled dot. Azimuth 0° is north, 90° east, 180°
   south, 270° west. Elevation 0° is the horizon; 90° is overhead.
4. Status becomes `Visible now` only while the satellite is sunlit, the sky
   is dark, and elevation is at least 10°. Other status lines:
   `In Earth shadow`, `Sky too bright`, `Low, not visible`.
5. Left/Right step through the 48-hour list if you want a later pass.
6. Stay on Track through the start of a visible pass. Nightglass vibrates
   once when that pass becomes visible.

The sky plot is a pointing aid, good to a few degrees. Buildings, trees, and
a bright moon still decide whether you see the object.

### Set location

Nightglass has no GPS. Enter the site once.

1. Open **Location**.
2. The shipped default is ZIP 89138:

   | Field | Value |
   | --- | --- |
   | Lat | 36.1685 |
   | Lon | −115.3608 |
   | Alt | 1017 m |
   | UTC | −8 |

3. Left/Right select Lat, Lon, Alt, or UTC. Up/Down change the value.
   Latitude and longitude step by 0.1°, or 1° while held. Altitude steps by
   10 m, or 100 m while held. UTC steps by one hour, from −12 to +14.
4. Press OK to save `/ext/apps_data/nightglass/settings.txt`. Back leaves the
   previous values in place.
5. Re-open Tonight or Passes. Pass times and directions are recomputed for
   the new site.

When daylight saving starts, change **UTC** yourself. For Pacific Daylight
Time that is UTC−7. Nightglass does not read a DST rule.

West longitude is negative. The 89138 longitude is `-115.3608`, not
`115.3608`.

### Refresh TLEs from Celestrak

Official firmware cannot download orbital elements. Fetch them on a computer,
then copy the file to the SD card.

Celestrak republishes the public sets Nightglass tracks:

- ISS, catalog 25544:
  `https://celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=tle`
- Tiangong, catalog 48274:
  `https://celestrak.org/NORAD/elements/gp.php?CATNR=48274&FORMAT=tle`

From the repository root:

```
python3 scripts/fetch_tles.py
```

That writes `tles.txt` in the current directory. Copy it to
`/ext/apps_data/nightglass/tles.txt` and reopen Nightglass.

Celestrak refreshes those files about every 2 hours. A new copy every few
days is enough. Download only when you need a refresh, and stay inside
Celestrak's request limits.

A valid file is two 3-line blocks: a name, then the two 69-character element
lines. Nightglass checks the modulo-10 checksum on each element line.

### Update from an NFC tag

Use this when the Flipper is in the field and a computer is not.

NTAG213 is too small for both satellites. Use **NTAG215** or **NTAG216**.

1. On a phone, open the two Celestrak URLs above and copy both TLE blocks
   into one text note. Keep the name line and both element lines for each
   satellite.
2. Write that text to the tag as an NDEF text record with any phone NFC
   writer.
3. On the Flipper, open Nightglass, choose **Update from tag**, and hold the
   tag to the back of the device.
4. Nightglass shows the satellite names. Press OK to replace `tles.txt`.
   Back keeps the old file.
5. A bad checksum, a missing line, a missing satellite, or a failed SD write
   leaves the old file in place. The error screen keeps the old file and
   offers OK to retry.

The tag must carry **both** catalog 25544 and catalog 48274. A tag with only
the ISS is rejected.

## Limits of official firmware

Nightglass is written for a stock Flipper. These limits come from that
choice, from the hardware, or from the sky:

- **No internet.** Official firmware does not give this FAP a network stack.
  Nightglass never downloads TLEs. Refresh from a copied file or an NFC tag.
- **No GPS.** Enter latitude, longitude, altitude, and UTC offset once.
- **Clock is local.** UTC is derived from the saved offset. Daylight saving
  is not applied automatically. A wrong Flipper clock produces wrong pass
  times.
- **Two satellites.** The app tracks ISS and Tiangong only.
- **48-hour window.** Passes beyond two days are not listed.
- **Pointing aid.** The sky plot is 128×64. Use it to face the right part of
  the sky, then look up.
- **Weather and terrain.** Clouds, buildings, haze, and moonlight still
  decide whether a geometrically visible pass is actually seen.
- **TLE age.** SGP4 from a week-old element set is already drifting. Refresh
  before a planned watch.
- **NFC size.** NTAG213 cannot hold both TLE blocks. Use NTAG215 or NTAG216.

Do not flash custom firmware to use Nightglass. Copy the FAP and the TLE
file to the SD card.

## Files on the SD card

| Path | Role |
| --- | --- |
| `/ext/apps/Tools/nightglass.fap` | The app |
| `/ext/apps_data/nightglass/tles.txt` | ISS and Tiangong element sets |
| `/ext/apps_data/nightglass/settings.txt` | Location and UTC offset |

## License

MIT. See [LICENSE](LICENSE).
