<div align="center">

<img src="docs/banner.png" alt="wM-Buster — wM-Bus smart-meter analyser for Flipper Zero" width="100%"/>

**Passive wireless M-Bus listener for the Flipper Zero**

Read EU utility meters (heat, water, gas, electricity, heat-cost allocators)
on the 868 MHz band using only the CC1101 — internal or external module.

[![CI](https://github.com/navysuntum/wmbuster/actions/workflows/ci.yml/badge.svg)](https://github.com/navysuntum/wmbuster/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/navysuntum/wmbuster?include_prereleases&sort=semver)](https://github.com/navysuntum/wmbuster/releases/latest)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Flipper Zero](https://img.shields.io/badge/Flipper%20Zero-firmware%20API%2088.x-orange?logo=flipper)](https://flipperzero.one)
[![GitHub Pages](https://img.shields.io/badge/docs-GitHub%20Pages-222?logo=github)](https://navysuntum.github.io/wmbuster/)
[![RX only](https://img.shields.io/badge/radio-RX%20only-success)](#what-it-does-not-do)

[**Project page**](https://navysuntum.github.io/wmbuster/) &nbsp;·&nbsp;
[**Releases**](https://github.com/navysuntum/wmbuster/releases) &nbsp;·&nbsp;
[**Changelog**](CHANGELOG.md) &nbsp;·&nbsp;
[**Disclaimer**](DISCLAIMER.md) &nbsp;·&nbsp;
[**Contributing**](CONTRIBUTING.md)

<sub>Based on <a href="https://github.com/i12bp8/wmbuster">i12bp8/wmbuster</a> (GPL-3.0).</sub>

<br/>

<img src="docs/screen-scan.png" alt="Live meter scan"             width="45%"/>
&nbsp;&nbsp;
<img src="docs/screen-info.png" alt="Meter detail: Info page"     width="45%"/>
<br/>
<img src="docs/screen-data.png"   alt="Meter detail: Data page"   width="45%"/>
&nbsp;&nbsp;
<img src="docs/screen-encrypted.png" alt="Meter detail: Encrypted page" width="45%"/>
<br/>
<img src="docs/screen-history.png" alt="Meter detail: water history of the last 30 days" width="45%"/>
&nbsp;&nbsp;
<img src="docs/screen-signal.png" alt="Meter detail: Signal page" width="45%"/>
<br/>
<img src="docs/screen-finder.png" alt="Meter finder"              width="45%"/>
&nbsp;&nbsp;
<img src="docs/screen-config.png" alt="Config with the Type filter and History switched on" width="45%"/>

</div>

---

> [!CAUTION]
> **Only use this on meters you own.** Decrypting someone else's meter
> is illegal in most jurisdictions. The author does not condone unlawful use
> and is not responsible for what you do with this tool. Read the full
> [**Legal Disclaimer**](DISCLAIMER.md) before installing.

> [!IMPORTANT]
> **wM-Buster is receive-only.** It never transmits, jams, replays, or
> spoofs. It is a passive analyser, by design.

---

## Features

- **All four EU modes** — T1, C1, T+C combined, S1.
  T+C is the default and decodes both T-mode (3-of-6) and C-mode (NRZ
  Format A & B) on a single chip configuration via post-sync byte detection
  (`54 CD` / `54 3D` / fall-through).
- **EN 13757-3 application layer** — DIF/VIF walker covering Energy,
  Volume, Mass, Power, Volume flow, Mass flow, Flow / Return / External
  temperatures, Temperature difference, Pressure, On-time, Operating time,
  Date, Date with time, HCA units, Fabrication number, Bus address.
- **AES-128 decryption** — OMS mode 5 (CBC), OMS mode 7 (CBC with a
  CMAC-derived key) and ELL AES-CTR (Kamstrup
  MULTICAL 21 / flowIQ). Type a meter's key on the Flipper or drop a
  `keys.csv` on the SD card, and encrypted meters decrypt to readable
  rows.
- **Meters behind a radio module** — when a module sends for a meter, a
  `Meter` row gives the maker and ID of the meter itself. The list and the
  key file go by the ID of the module.
- **Compact frames** (CI 0x79 / 0x7B / 0x73) — meters that send only data
  between full frames decode from wmbusmeters' built-in formats (Kamstrup,
  Engelmann SensoStar / FAW, EM24…) or from the format learned from the
  meter's last full frame; until then the meter's page says `wait full frame`.
- **Manufacturer drivers** — Techem (HCA / heat / water / smoke), Kamstrup,
  Diehl / Hydrometer / Sappel / IZAR, Qundis / ista / Brunata, BMeters,
  Engelmann, Sontex, Zenner, Apator, GWF, BFW, and more.
- **Meter list** — one line per meter in fixed columns: signal bars, pin,
  type (`Heat`, `HotW`…), the last four digits of the ID and, at the right
  edge, the packets heard. Encrypted ones are counted after a lock (closed: no
  key, `!`: the key does not fit, open: decrypted), those in clear after a mark
  of text lines; a meter that sends both ways has both numbers. From 1000 on
  they are in thousands (`1k`, up to `99k`). The readings are on the detail
  screen. Right (`Brand` / `Type`) switches the type column to the manufacturer
  and back, Left (`Config`) opens Settings (the only way there), and Up / Down
  wrap around at the ends of the list. The header counts the meters in the list, after an antenna
  mark. A **Filter** or **Type** other than All is named there instead of the frequency.
- **Drivers from the card** — the drivers travel inside the `.fap` as seven
  packs. The firmware unpacks them to `/ext/apps_assets/wmbuster/` on the first
  start, which takes some 4 seconds (Unleashed 093 and later show a progress
  bar), and the app loads the one it needs while a meter's page is open. That
  leaves about 37 KB more memory free on Scan than with all of them in memory.
- **Detail screen** — three pages per meter, and a fourth for one that
  also sends encrypted: Info with the model, frame type
  bytes, dBm, packet count and the meter's transmit interval (`~4m`,
  learned from the gaps between its packets; `late 2h` once it has been
  silent for over three intervals); Data with the parsed values, the raw
  hex and a **Status** row from the frame header (OK, or a row for each of
  ALARM, POWER LOW, PERM ERR, TEMP ERR…, on BMeters Hydrodigit 0x17 the alarm by
  name such as `burst`, on HYDRUS 1.3 and 2.0 also the error code
  such as `E7 air in pipe` or `A05 leakage`, on 2.0 labelled **Past** once it is over; shown first when not OK, also on
  encrypted meters), updated with every packet; Encrypted (see
  [Decryption](#decryption-aes-128)); Signal with a live RSSI sparkline of recent packets (handy for
  aiming an antenna). A pinned water meter gets one more before Signal while
  its [history](#water-history) is kept.
- **Water history** — bars of the daily consumption of your own water meters
  for the last 30 days; see [Water history](#water-history).
- **Meter finder** — OK on the Signal page opens a full-screen finder
  for a meter hidden in a shaft or behind a panel: the latest dBm in big
  digits, its change from the previous packet, a countdown to the next
  expected packet (`next 1:20`, so you know when to stand still) and a
  tall sparkline. A meter that sends in clear and encrypted gives a signal
  with both, and the countdown runs to whichever comes first. Each
  packet from that meter beeps, higher the stronger the signal; other
  meters stay quiet and the backlight stays on. OK or Back closes it.
- **SD logging** — raw telegrams with their link header to
  `/ext/apps_data/wmbuster/log/` for offline analysis with `rtl_433` or
  `wmbusmeters`. Each launch has its own file, continued in `_p2`, `_p3`, …
  parts of about 1 MB. The log has no decoded readings. While it can't be written,
  Scan (between the footer buttons) and **Log to SD** in Config say why:
  *SD error* (card missing, full or write-protected) or *No RAM*. The text goes
  once a write works again.
- **Favourite meters** — press OK on a meter's Info page to pin it. Pinned
  meters sit at the top of the list with a pin mark, are never dropped
  when the 32-meter table fills (or memory runs short), and **Scan → Config → Filter → Mine** hides
  everyone else's. The pins are kept in
  `/ext/apps_data/wmbuster/favourites.csv`, one `MFR,ID` per line
  (`TCH,12345678`); a Top 10 / 5 / 3 filter always keeps the pinned
  meters too.
- **Type filter** — **Scan → Config → Type** shows only one group of meters:
  Water (cold, hot), Heat (also cooling and steam), HCA (heat cost
  allocators), Electric, Gas or Other (sensors, waste water, and meters that do
  not say what they are). It works together with Filter and hides pinned meters of
  other types too. The type is sent in clear, so no key is needed. Meters of other
  types are still kept while the 32-meter table has room; once it is full, those of
  the chosen type take their places. Pinned meters stay in the table.
- **Sound, vibration, LED** — on Scan and in a meter's details the LED blinks
  cyan and each telegram beeps and buzzes; in the finder only the chosen
  meter beeps, without a buzz. **Scan → Config** turns **Sound** (also the
  finder tone), **Vibration** (also on Clear meters) and **Scan LED** off one
  by one. Volume and silent mode follow the Flipper's own
  settings.
- **Remembered settings** — Mode, Filter, Type, Sort by, History, Module, Sound,
  Vibration, Scan LED and the list's type / manufacturer column are kept in
  `/ext/apps_data/wmbuster/settings.txt` across launches. **Log to SD**
  always starts Off, so a forgotten switch can't fill the card.
  **Scan → Config → Reset to default** (OK) restores the factory values and
  goes straight back to Scan with them; pinned meters and keys stay.
- **Remembered meters** — the meter list, with the last telegram of each
  meter as it was received, is saved to `/ext/apps_data/wmbuster/meters.csv` when you leave the app
  and comes back on the next launch, transmit interval included. Until a meter is heard again a
  clock mark stands in place of its signal bars. Meters that find no free memory
  at launch are not listed but stay in the file for the next one. **Clear meters** in the main menu asks for
  confirmation, then empties the list and the file, deletes the
  [water history](#water-history) and says how many meters
  went; pins stay. It also stops the
  radio until you open Scan.
- **CSV export** — **Export CSV** in the main menu writes the list to
  `/ext/apps_data/wmbuster/export/meters_<date>_<time>.csv`: one row per
  meter with manufacturer, ID, medium, version, dBm, packets, transmit
  interval in seconds, encryption state and the reading. It loads the driver
  packs one after another, so meters of the same makes stand together.

> [!TIP]
> Don't see your meter? Most unknown meters still produce useful output via
> the OMS DIF/VIF fall-through walker. If yours doesn't, see
> [**CONTRIBUTING**](CONTRIBUTING.md#adding-a-meter-driver) — porting from
> `wmbusmeters` is usually a 50-line job.

## What it does not do

- **No transmit.** Ever. T2 / C2 bidirectional exchanges and meter wake-up
  requests are out of scope by design.
- **No N-mode** (169 MHz narrowband) — the Flipper's CC1101 is hardware-
  locked to the 300 / 430 / 868 MHz SRD subbands.
- **No US protocols** — Itron ERT, Sensus FlexNet, Neptune R900 are
  separate radio stacks and not currently supported. See the
  [project page](https://navysuntum.github.io/wmbuster/) for the rationale.
- **No key cracking, no replay, no spoofing.** This is a viewer.

## Install

> [!TIP]
> Pre-built `.fap` files for every release are attached to the
> [**Releases**](https://github.com/navysuntum/wmbuster/releases) page. Drop
> `wmbuster.fap` into `/ext/apps/Sub-GHz/` on your Flipper's SD card and
> launch from `Apps → Sub-GHz → wM-Buster`.

### Build from source

Without installing anything (only `python3` is needed): `scripts/ufbt`
installs ufbt and the Flipper SDK into `.ufbt/` inside the clone on its first
run (about 1 GB, pinned to the SDK the releases use). `rm -rf .ufbt` removes
all of it.

```sh
git clone https://github.com/navysuntum/wmbuster.git
cd wmbuster
scripts/ufbt          # produces dist/wmbuster.fap
scripts/ufbt launch   # flash + start on a connected Flipper
scripts/ram device    # free heap with the app closed and open
scripts/flipper -h    # drive the app over USB: keys, screenshots, worst-case memory
```

With ufbt (Flipper's build tool) installed globally, against your own
firmware's SDK:

```sh
pip install --upgrade ufbt
ufbt update
ufbt                # produces dist/wmbuster.fap
ufbt launch         # flash + start on a connected Flipper
```

Host-side regression tests (no Flipper required):

```sh
make -C tests check
```

## Decryption (AES-128)

Newer EU meters (Techem v0x6A, Kamstrup MULTICAL, etc.) ship with AES-128
enabled: OMS security mode 5 (AES-CBC), OMS mode 7 on newer OMS 4 meters
(AES-CBC with a per-message key that the app derives from the meter key
with AES-CMAC) or, on Kamstrup MULTICAL 21 / flowIQ, AES-CTR in the
extended link layer (CI 0x8D). Newer Qundis meters encrypt only the
readings inside their walk-by telegrams (AES-CBC, shown as mode 5). All use
the same key file. Operators are not legally required to give you the key for the radio
interface; some hand it over on request (ask the meter's supplier or your
building manager), but getting it is up to you.

**On the Flipper:** open the locked meter (`ENC`, or `BAD` when its key
failed), go to the Data page and press **OK** (`[OK Key]`). Type the 16
bytes on the hex keypad and save. A `BAD` meter opens on its current key,
so one wrong digit is quick to fix. The key is tried at once on the meter's last
telegram, used from then on and appended to `keys.csv`; a later line for the same meter wins
over an earlier one. On a locked meter a long **OK** shows the raw
(encrypted) bytes.

**Meters that send both ways:** some meters (Techem) send their readings in
clear and, seconds apart, an encrypted telegram under the same ID. The list
counts the two apart, and the detail screen has an
**Encrypted** page after Data: whether a key is on file, when the telegram
was last heard, its type bytes and status, with **OK** (`[OK Key]`) to type
the key. Once it decrypts, its values are shown there and never replace the
ones in clear. Such a meter may send in clear only some of the time; until
the app has heard one of those, the Data page is about the encrypted telegram.

**From a computer:** put a CSV on the SD card at:

```
/ext/apps_data/wmbuster/keys.csv
```

One line per meter, `#` comments allowed:

```csv
# Manufacturer (3 chars), 8-digit hex ID, 32-hex AES-128 key
TCH,27404216,0123456789ABCDEF0123456789ABCDEF
KAM,12345678,FEDCBA9876543210FEDCBA9876543210
```

For a meter behind a radio module (a `Meter` row on the Data page) the line
may have the ID of the module or of the meter; the module's wins.

Restart the app after editing the file. Up to 32 keys are loaded. Open **Keys** from the root menu to
confirm the loaded entries (only a fingerprint of each key is shown). When
a matching key is on file the lock in the meter list opens and the Data page
shows the readings.

> [!WARNING]
> **Never publish AES keys.** They identify a real customer's meter and
> their disclosure can enable billing fraud. The maintainers will delete
> any issue or PR that includes real keys, real IDs, or decrypted
> captures. See [DISCLAIMER §5](DISCLAIMER.md#5-aes-keys).

## Water history

For your own water meters the app can show how much was used each day. It is off
at first: switch on **Scan → Config → History** and pin the meter (**OK** on its
Info page). The page is the one before Signal: a bar for each of the last 30
days, **Up** and **Down** pick a day, and its date and litres stand below.

- A day runs from the first telegram heard on it to the first one of the next
  day, so the app has to run once a day at about the same time. A wide
  empty frame means days without a telegram; its number is for all of them together.
- The first bar needs two days. Some meters send whole 0.1 m³ (Techem), so
  their days go in steps of 100 L.
- An encrypted meter needs its key to show the bars, not to record: a
  key added later opens the days before it too.
- When a reading is lower than the one before (a new meter, say), that day
  has no bar and says `reading fell`.
- The Flipper's clock has to be right. Without a date nothing is recorded.

The telegrams are kept as received in `/ext/apps_data/wmbuster/history/`, one per
day and meter, at most 64 KB for each meter; then the older half goes. Unpinning a
meter stops the recording and keeps its file. **Clear meters** deletes all of them.

> [!CAUTION]
> Daily consumption shows when somebody is at home. Pin only meters that are yours
> ([DISCLAIMER §3](DISCLAIMER.md#3-prohibited-use)).

## Mode selection

| Mode  | Frequency  | Bit rate          | Encoding              | Notes                       |
|-------|------------|-------------------|-----------------------|-----------------------------|
| T1    | 868.95 MHz | 100 kchip/s       | 3-of-6                | Older Techem firmware       |
| C1    | 868.95 MHz | 100 kbit/s        | NRZ, Format A/B auto  | Newer Techem, most Kamstrup |
| T+C   | 868.95 MHz | 100 kbit/s        | T1 or C1, auto-detect | **Default** — broadest      |
| S1    | 868.30 MHz | 32.768 kchip/s    | Manchester            | Legacy water / gas          |

## External CC1101

If you have a GPIO-attached CC1101 module wired to the standard Flipper
pin-out, switch **Scan → Config → Module → External**. If no module is
detected, or it does not start, the app falls back to the internal radio.

Scan shows `INT` or `EXT`, whichever radio is receiving.

**The module is not used while a program on a computer has the Flipper's USB
port open** (qFlipper, lab.flipper.net, a terminal), which takes much memory
itself. When one connects, the app gives the module's driver back at once and goes on with the internal radio, on Scan and in the
menu; Scan changes to `INT`. To use the module again, close the program and
open Scan. A cable that only charges does not matter, and neither does the
Flipper app on a phone, connected over Bluetooth: the module stays in use.

**If the module stops answering while it receives** (a loose contact, no 5 V),
the app goes on with the internal radio after 3 to 4 seconds and Scan changes
to `INT`. It tries the module once more the next time you open Scan or come back
to it, and after that whenever you come back from **Config**. A loss of power of
up to 2 seconds, as when you unplug the USB cable, does not matter: the app sets
the module up again and stays on `EXT`.

The internal radio is also used if memory is too short for the driver.

## Memory limits

The list holds up to 32 meters. The Flipper has little free memory, and an app
that is connected to it takes a large part of it: qFlipper or lab.flipper.net on
a computer, less so the Flipper app on a phone. A full list leaves room for that:
in the tests, on the Unleashed firmware with a computer connected as qFlipper
does it, the Flipper did not restart once with 32 meters. With telegrams of the
usual length at least 9 KB stayed free. If every meter had sent both in clear and
encrypted at the greatest length, the pages showed `Driver: no memory` until the
computer was disconnected.
If memory does run short, you see one of these:

- **Not enough memory** on screen means that Scan, Config, Keys, typing a key,
  About, Export CSV or Clear meters did not fit. The app goes back and keeps
  running. If this happens on the way back from Config, reception has stopped:
  open Scan again.
- **The list is short or empty after launch** when the other app was connected
  first. The missing meters are not lost, they stay in `meters.csv`. With an
  empty list **Export CSV** says *No meters*, although the file has some.
- **Not enough memory** after typing a key: the key works until you leave the
  app, but is not in `keys.csv`. If it says *Key not saved*, there was no room
  for the key at all: type it again after closing the other app.
- **The SD log has gaps.** Scan and Config show *No RAM* while the log can't be
  written for lack of memory. Telegrams that do not fit into its 512-byte buffer
  meanwhile are left out; logging goes on by itself once there is room.
- **Driver: no memory** on a meter's page: its driver did not fit, so the bytes
  of the telegram are shown instead. The app tries again with the next packet.
  **Not kept: no memory** means that there was no room for the telegram itself.
- **Driver: not on SD** is not about memory: the files in
  `/ext/apps_assets/wmbuster/` are gone. Delete that folder: the next start of
  the app unpacks them again.
- **The meter list may not be saved on exit.** `meters.csv` then stays as it
  was, without what was heard since launch.
- **The Flipper may refuse to start the app** and report *Out of Memory* itself.

In each case close the other app, then leave wM-Buster and open it again.
**Clear meters** also frees memory, but deletes the saved list and the water history.

Reception goes on after you leave Scan. When memory is short, Keys, Export CSV
and Clear meters stop it to make room. To start it again, close the other app
and open Scan; with a long list Scan may not fit before that.

## Documentation

- **[Project page](https://navysuntum.github.io/wmbuster/)** — landing page,
  screenshots, install steps.
- **[CHANGELOG](CHANGELOG.md)** — release notes, version-by-version.
- **[DISCLAIMER](DISCLAIMER.md)** — full legal terms, prohibited use,
  spectrum / AES policy.
- **[CONTRIBUTING](CONTRIBUTING.md)** — ground rules and how to add a
  manufacturer driver.
- **[docs/drivers.md](docs/drivers.md)** — driver engine, supported
  vendors, per-manufacturer notes.

## Project layout

```
wmbuster/
├── application.fam      # ufbt manifest
├── src/
│   ├── app/             # entry point, settings, favourites, meter table (saved and exported) and list order, RSSI history, transmit interval, water history, key store, SD logger, driver pack loader
│   ├── protocol/        # EN 13757: 3-of-6, Manchester, CRC, link, ELL, DIF/VIF, compact, AES
│   ├── radio/           # CC1101 worker, FIFO drain, internal/external selection
│   ├── ui/              # scenes and canvas views
│   └── drivers/
│       ├── engine/      # uniform driver interface
│       ├── packs/       # list of all drivers and the packs they are in
│       └── europe/      # one folder per manufacturer
├── assets/              # app icon
├── tests/               # host-side regression tests (no Flipper)
└── docs/                # GitHub Pages site + driver reference
```

## Testing

The host test-suite checks the link layer and the custom-decoder drivers
against public `wmbusmeters` reference telegrams, and routes about 160 of
those telegrams through the real driver registry to check that each reaches
the right driver:

```sh
make -C tests check
```

For ground-truth validation against an SDR, capture the same air with
`rtl_433`:

```sh
rtl_433 -f 868.95M -s 1.6M -Y minmax -R 104 -R 105 -F json > capture.jsonl
```

(`-R 104` is rtl_433's wM-Bus T+C decoder, `-R 105` is S-mode.)

## Standards & references

- **EN 13757-4** — wM-Bus PHY / link layer.
- **EN 13757-3** — application layer (DIF/VIF).
- **OMS Specification Vol. 2** — profile + encryption.
- **TI AN067 (SWRA234)** — CC1101 wM-Bus implementation note.

The decoders were cross-checked against:

- **[wmbusmeters](https://github.com/wmbusmeters/wmbusmeters)** — driver
  sources and reference telegrams (GPL-3.0).
- **[rtl_433](https://github.com/merbanan/rtl_433)** — SDR captures of the
  same air for ground truth.

Reading your own meter is generally lawful; reading other people's meters
usually is not. See the [DISCLAIMER](DISCLAIMER.md) for details.

## Contributing

Bug reports, driver ports, UI fixes and docs are welcome. Read
[CONTRIBUTING.md](CONTRIBUTING.md) first — it has the ground rules, the
driver walkthrough and the PR checklist.

## Acknowledgements

Standing on the shoulders of giants — see [Standards & references](#standards--references)
above. Special thanks to the wmbusmeters maintainers for keeping every EU
meter quirk documented in plain code, and to the Flipper Zero open-source
community for the SubGHz device-plugin abstraction that makes external
CC1101 support a dozen-line job.

## License

Released under the **GNU General Public License v3.0 or later** — see
[`LICENSE`](LICENSE) for the full text. In short: you may use, study,
modify, and redistribute this software, but any redistributed copy or
derivative work must remain under GPLv3 and ship its complete
corresponding source.
