# Bresser Weather for Flipper Zero

A Flipper Zero app that listens for **Bresser 868.3 MHz weather stations**
(5-in-1 and 6-in-1 sensors), decodes their FSK transmissions, and shows the
current readings on the Flipper display.

The receiver is the Flipper's internal CC1101. Nothing is transmitted; the app
is a passive listener and uses the Flipper's internal Sub-GHz antenna.

![Bresser Weather app icon](icon.png)

## Features

* Detects **Bresser 5-in-1** and **6-in-1** weather sensors.
* Shows temperature, humidity, UV, wind speed/gust/direction, rain counter,
  battery state, channel, per-packet RSSI, sensor ID and frame count.
* Keeps a list of up to 8 sensors; several stations can be received at once.
* Merges the alternating 6-in-1 temperature/humidity and wind/rain frames into
  one sensor entry.
* Live-updating list with selection; a detail page for the selected sensor.
* The list starts with the battery/RSSI reading; Left/Right cycles through
  battery/RSSI, temperature/humidity, wind, wind direction, rain, and UV.
* Monospace list/detail data rows, detail wind display with an arrow pointing
  downwind plus a compass label for the source direction, and automatic
  dropping of wind decimals at 10 km/h to fit the rose.
* Blinking status dot at the end of the list footer as an app-alive indicator.
* Green LED blink when a new sensor is detected.
* No configuration needed — just start the app.

## Usage

1. Install `bresser_weather.fap` into `apps/Sub-GHz/` on the SD card
   (or use `ufbt install`).
2. Start **Bresser Weather** from *Applications → Sub-GHz*.
3. Wait for the next transmission; the Bresser sensors send every ~12 s
   (6-in-1 alternates between temperature/humidity/UV and wind/rain frames).

| Control | Action |
| --- | --- |
| Up/Down | Select a sensor |
| Left/Right (list) | Cycle displayed reading |
| Left/Right (details) | Select a sensor |
| OK | Open sensor details |
| Back | Back to list / exit app |
| Hold OK (list) | Clear all detected sensors |
| Hold OK (details) | Forget the selected sensor |

The list row format is `protocol ID temperature humidity`. `6` means 6-in-1,
`5` means 5-in-1. A `!` marks a sensor that has not been heard for 10 minutes.
The selected row is highlighted, and the dot at the right of the bottom footer
blinks while the app is running.

## Build

The app uses the standard Flipper app SDK and builds with
[ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```bash
python3 -m pip install --user ufbt      # or use a virtualenv
ufbt                                    # build
ufbt launch                             # build, upload and run
```

With a local firmware checkout, `./fbt fap_bresser_weather` works as well.
The app was built and tested against the Flipper SDK **1.5.1** API; it also
runs on current Unleashed/Momentum/ROP firmware.

## Supported protocols

| Protocol | Sensors | Frame |
| --- | --- | --- |
| Bresser 5-in-1 | 7002510/11/12, 7902510/11/12, compatible clones | 26 bytes, two halves with inverse parity |
| Bresser 6-in-1 | 7002585, new 5-in-1 7002580, Ventus W835, Froggit WH6000, thermo/hygro 7009999/7009971, pool 7000073, soil 7009972 | 18-byte body with LFSR digest and add checksum |

Both use FSK-PCM at **8.21 kBaud**, 57 kHz deviation, 868.300 MHz. Every frame
starts with `AA AA AA AA AA 2D D4`.

The CC1101 runs as a **packet engine**: 2-FSK, 8.21 kBaud, 270 kHz RX filter,
16/16-bit sync word `AA 2D`, fixed packet length 27 bytes (`D4` + 26 payload
bytes), and no hardware CRC. `APPEND_STATUS` is enabled, so the CC1101 appends
the per-packet RSSI and LQI bytes to the FIFO; the detail page shows that RSSI.
Frames are validated in software (5-in-1: 13-byte inverse parity plus popcount;
6-in-1: LFSR-16 digest plus 8-bit add checksum) before they are accepted, so
noise-triggered packets are discarded.

Register addresses in the radio preset come from the SDK's `cc1101_regs.h`.
Do not hand-write them: the CC1101 modem block runs `MDMCFG4 (0x10) -> MDMCFG0
(0x14)` in descending order and `FOCCFG`/`AGCCTRL` sit at `0x19..0x1D`, so a
"natural" ascending guess silently programs the wrong registers and the
receiver never sees a sync word.

Data fields that a sensor does not provide are shown as `--`. In particular, a
sensor without a UV sensor sends `0xff/0xf0` (or `0xbb/0xb0` on newer hardware),
which decodes to an all-zero/44.4 inverted BCD value; both are treated as "not
available" and the UV text is omitted from the detail line instead of showing a
fake reading.

## Notes and limitations

* **Rain** is the sensor's cumulative counter since its last battery change or
  reset, not an hourly/daily total. It is displayed in millimetres. The
  professional rain gauge's 2.5 mm resolution is handled.
* A 6-in-1 weather station sends its data in two alternating frame types.
  Temperature/humidity/UV and wind/rain therefore update every ~24 s; the app
  keeps the last known values of the other group in between.
* A 6-in-1 frame is 19 bytes but the packet engine is set to the 5-in-1 length
  of 27, so the engine pads it with the demodulated background noise that
  follows each burst. That completes the packet within milliseconds and no
  transmission is lost (measured: every frame of a live 6-in-1 sensor). Do not
  try to accept the short frame early and flush the FIFO - a mid-packet `SFRX`
  leaves the CC1101 deaf.
* The 7-in-1 protocol (weather station 7003300, air quality/CO2 sensors) is not
  decoded; those sensors are ignored. The 6-in-1 decoder does cover the
  6-in-1-compatible indoor, pool, soil and thermo/hygro sensors.
* Range depends on the antenna and the sensor. The Flipper uses its internal
  Sub-GHz antenna (there is no external connector on a stock unit), so its
  range is much shorter than a receiver with an external 868 MHz antenna.
  Typical indoor reception is several metres; outdoors/line of sight is much
  better. The RSSI shown on the "Listening..." screen is the ambient noise
  floor; the RSSI on the detail page is the actual received packet strength.
* The app keeps the CC1101 in receive mode, so it is intended for short
  scanning sessions rather than all-day battery operation.

## Source layout

```text
bresser-flipper/
├── application.fam       # Flipper app manifest
├── bresser_weather.c     # UI, sensor store, radio setup (CC1101 packet mode)
├── bresser_protocol.c    # 5-in-1 / 6-in-1 frame decoding
├── bresser_protocol.h
├── tests/test_protocol.c # host-side decoder tests with real frames
├── docs/
│   ├── changelog.md      # App Catalog changelog
│   └── description.md    # App Catalog-safe description
├── screenshots/          # App Catalog screenshots (512x256)
├── icon.png              # 10x10 1-bit app icon
├── LICENSE
└── README.md
```

### Tests

The protocol decoder has no Flipper dependencies and is tested on a PC with
known-good captured frames, corrupted-frame rejection, and a generated UV
frame:

```bash
gcc -std=c11 -Wall -Wextra -Werror -O1 \
    -o /tmp/test_protocol bresser_protocol.c tests/test_protocol.c -lm
/tmp/test_protocol
```

## AI Usage Disclosure

AI coding assistants were used during development to help
implement UI features, refactor code, review code quality, expand host-side
tests, and prepare documentation and Flipper App Catalog assets. All
AI-assisted changes were reviewed, built, and tested on hardware by the project
author, who remains responsible for the project, its behavior, and its licensing.

The AI tools did not introduce telemetry, network services, or hidden data
collection. AI-assisted contributions are distributed under the project's MIT
License (see `LICENSE`).

## Credits

* Protocol details and reference C implementation:
  [BresserWeatherSensorReceiver](https://github.com/matthias-bs/BresserWeatherSensorReceiver)
  (MIT) and [rtl_433](https://github.com/merbanan/rtl_433) (`bresser_5in1.c`,
  `bresser_6in1.c`).
* Flipper Sub-GHz HAL / CC1101 packet mode.
