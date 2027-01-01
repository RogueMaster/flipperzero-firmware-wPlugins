# Changelog

All notable changes to **wM-Buster** are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [2.3.0] — 2026-12-31

### Added
- **Type filter.** **Scan → Config → Type** shows only water, heat, heat cost
  allocators (HCA), electricity, gas or other meters, together with **Filter**: Top 5 and
  Water give the five strongest water meters. It needs no key. When the 32-meter
  table is full, meters of the chosen type push out the others, not each other.

## [2.2.0] — 2026-12-30

### Added
- BMeters Hydroclima heat cost allocator version 0x33: obfuscated telegrams, the
  usual ones, show their readings instead of `no readings`.
- BMeters Hydrodigit version 0x17: the alarms in the status byte have names
  (`burst`, `leak`, `overflow`, `backflow`, `reverse install`) instead of
  `TEMP ERR`, `ALARM` and `MFCT xx`, in telegrams without an extended link layer.

### Changed
- **History** in Scan → Config moved up, right after **Sort by**.
- The meter's ID in the title of the Info page is in the regular font, as on the
  other pages.

### Fixed
- BMeters Hydroclima version 0x34: wrong readings in some buildings (6435.3
  instead of 42.1). A telegram that does not pass a check now shows `no readings`.

## [2.1.0] — 2026-12-30

### Added
- **Water history.** With **Scan → Config → History** on, a pinned water meter has
  a page with bars of its daily consumption for the last 30 days. The app keeps
  the first telegram of each day on the SD card, encrypted ones as they came. Off
  by default. **Clear meters** deletes the history too.
- Scan and Config show when **Log to SD** can't be written: `SD error` for the
  card (missing, full or write-protected), `No RAM` for too little memory. The
  text stands between the footer buttons of Scan and in place of `On` in Config,
  and goes once a write works again. Until now the log just had gaps.
- BMeters Hydroclima heat cost allocator version 0x33: current and previous
  consumption and average temperatures, from unobfuscated telegrams only.
  Obfuscated ones, the more common in public captures, show `no readings`.
- ADD Grup water meters (`ADX`): valve state, alarms and remaining battery life
  beside the readings.
- The Lansen LAN-WMBUS-O-P outdoor pulse counter is named `Lansen pulse`; its
  readings were shown before too.

### Changed
- The SD log goes on in a new file when the current one reaches 1 MB:
  `session_<date>.log`, then `session_<date>_p2.log`, `_p3.log` and so on. The
  two lines of a telegram are always in the same file.

## [2.0.0] — 2026-12-29

A new major version because some files changed in a way that older versions and
your own scripts may not follow: the saved meter list (`meters.csv`) can't be read
by 1.15.2, the SD log has no `TXT` lines any more, and in **Export CSV** the
reading can be empty. Keys, pins and settings stay as they are.

### Changed
- **The drivers are loaded only while a meter's page is open.** They are packs
  inside the `.fap`, which the firmware unpacks to the SD card on the first start.
  With 32 meters 52 KB stay free on Scan instead of 15 KB, so a full list no
  longer brings the Flipper down when qFlipper or lab.flipper.net connects, and
  Scan opens while they are connected. The first start takes 4 seconds longer;
  Unleashed 093 and later show a progress bar meanwhile.
- Scan shows the packets heard from each meter instead of its reading: encrypted
  ones after the lock, those in clear after a mark of text lines, in thousands
  from 1000 on (`1k`). The total is gone from the header.
- A meter's page decodes the last telegram that was kept, so a key takes effect
  at once and not with the next packet, and more rows fit: up to 27 instead of
  about 10. The BMeters RFM-AMB, for example, shows all its humidity values, and
  meters that keep monthly readings show more months.
- The Data and Encrypted pages no longer cut dates with a time and long labels:
  `ExtTempMin` and `ExtTempMax` both read `ExtTemp.`. A label takes the room its
  value leaves, in the thin font if needed, and a value that still does not fit,
  such as an `EnhancedID` of 18 digits, stands on the next line. `DateTime` is
  now `Time` there, and its seconds are not shown.
- **Export CSV** writes its rows grouped by make. The reading stays empty when a
  telegram can't be read, instead of a status text such as `wait full frame`.
- **Log to SD** writes the telegrams (`RAW` and `JSON` lines) without the decoded
  text (`TXT`).
- `meters.csv` keeps telegrams instead of texts. The saved list is taken over,
  but a meter shows its readings again only once it is heard. Versions up to
  1.15.2 can't read the new file and start with an empty list.

### Added
- Apator 162, 172 and 08 water meters show their total. They showed an empty
  page or a hex dump. The 162 also shows its date and time, days in operation
  and the last months, up to 13. The 08 was called a gas meter.
- Compact telegrams of Kamstrup MULTICAL 303 meters that count in GJ and of
  flowIQ 2200 (version 0x1D) show their readings at once. They showed
  `wait full frame` until a full telegram came.
- Diehl HYDRUS 1.3 (version 0x70): the **Status** rows name its error codes, such
  as `E7 air in pipe`. Versions 0x63 and 0x75 use the names of the HYDRUS 2.0,
  for the error word too.
- ista radio net 3 water meters that send OMS telegrams (`IST,29/31/33,07`) are
  named.
- Phase angles of electricity meters (`AngleUU` between voltages, `AngleUI`
  between voltage and current) are shown, in degrees.
- The warm water version of the Waterstar M (`EFE,70,06`) is named.
- Qundis walk-by telegrams of heat meters that count in 100 Wh show their
  readings and monthly consumption.

### Fixed
- Some Qundis heat meters (Q heat 5.5) send walk-by telegrams with another
  header byte: they show their readings, and encrypted ones ask for the key and
  open with it. They showed only date, time and error flags.
- BMeters Hydrodigit (versions 0x13 and 0x15): a fraud date in October,
  November or December is shown. The row was missing.
- A meter whose current total is 0, such as a new one or a heat cost allocator at
  the start of the season, shows that 0 on the Data page and in **Export CSV**. The
  row was missing, and a stored value or a temperature came first.
- Techem FHKV heat cost allocators (type 0x80) are called `HCA` on Scan and
  `Heat cost allocator` on the Info page and in **Export CSV**. They were called
  electricity meters.
- A stored value that a meter marks as not available is no longer shown as a
  reading such as `-2147483648000 Wh`.
- The supplier information of a meter is shown whole, as `Supplier`. The last
  letter of `SupplierInfo` stood in front of its value.
- Techem Vario heat meters: the total in GJ (`TotGJ`) could be 0.01 too low.
- A meter behind a radio module keeps its type on Scan (`Wat`, `HotW`) when the
  app is opened again. The make of the module stood there until the meter was
  heard.

## [1.15.2] — 2026-12-27

### Fixed
- A meter behind a radio module that has no driver of its own: the **Status**
  rows name the error codes of a Diehl HYDRUS 2.0 (`Past  H05 leakage` instead
  of `MFCT 80`) and the Info page shows the meter's model, for encrypted
  telegrams too.
- An external CC1101 that answers but then does not start: the app goes on with
  the internal radio and Scan shows `INT`. It showed `EXT` and heard nothing.
- An external CC1101 that stops answering while it receives: after 3 to 4
  seconds the app goes on with the internal radio and Scan shows `INT`. It kept
  showing `EXT` and heard nothing. On the official firmware, leaving the app or
  connecting a computer could then crash the Flipper. The app tries the module
  again when you open Scan.
- On the official firmware, an external CC1101 that lost its settings, as after
  the USB cable was unplugged, is set up again. The fix in 1.15.0 worked only on
  Unleashed.

## [1.15.1] — 2026-12-27

### Fixed
- The Flipper restarted almost every time qFlipper or lab.flipper.net connected
  while Scan or a meter's page was open with 32 meters in the list. Now it
  rarely does (2 of 80 tries on Scan); if all 32 send very long readings, it
  still happens in most cases. About 2.2 KB more memory stays free.
- With such a program connected and a long list, a meter's page opens from Scan
  instead of the Flipper restarting or the app saying **Not enough memory**.

### Changed
- Keys take memory only for as many as there are. If there is none left for a
  newly typed key, the app says **Key not saved**.

## [1.15.0] — 2026-12-26

### Added
- Apator E-ITN 40 heat cost allocator (versions 0x09 and 0x0D): current,
  previous and 2-3 years old consumption, current month and 15 months of
  history, radiator and room temperature, date, season start and seal. The
  encrypted firmware (0x0A, 0x0E) is named but shows no readings.
- Qundis walk-by telegrams (water, heat, heat cost allocator) show the current
  reading, the values at the last set date and month end, the error date and
  the monthly consumption, newest month first. They showed only date and time.
  The detail view holds the newest few months, the SD log all 12. Unknown
  layouts and heat meters in 100 Wh or MJ show none of this.
- Encrypted Qundis walk-by telegrams are decrypted with the meter's key and
  show the same rows.
- Diehl HYDRUS 2.0 water meters (versions 0x61 and 0x76) name their error codes:
  in the **Status** row (`A05 leakage`, or `Past  H05 leakage` for one that is
  over) instead of `MFCT 80`, and under the error word (`Error`, `PastError`).
  Codes missing in Diehl's specification keep `MFCT xx`.
- Pipersberg gas meters behind an Elster or Itron radio module are named.
- **Sound**, **Vibration** and **Scan LED** switches in Scan → Config, all On
  by default and remembered across launches. Sound covers the beep per telegram
  and the finder tone, Vibration the buzz per telegram and on Clear meters.

### Changed
- Much more memory stays free. In the main menu it is 23 KB with 16 meters in
  the list and 18 KB with 32, instead of 11 KB; on Scan 18 and 13 KB instead of
  12 KB (internal radio, terminal open on USB, Unleashed unlshd-098). Memory
  for a meter, for receiving, for the Scan and detail screens and for the
  external CC1101 is taken only when it is needed.
- When memory runs short, the app says **Not enough memory** and goes back, or
  leaves out what does not fit. A new meter may then take the place of the one
  heard longest ago before the list reaches 32, pinned meters last. Meters that
  find no memory at launch stay in `meters.csv` for a later one. The README has
  a new section, **Memory limits**.
- Keys, Export CSV and Clear meters stop reception if they need its memory.
  Opening Scan starts it again.
- The external CC1101 is not used while a program on a computer has the USB port
  open (qFlipper, lab.flipper.net, a terminal), or when memory is too short for
  its driver. The internal radio receives instead and Scan shows `INT`. To use
  the module again, close the program and open Scan.
- Scan names the radio in use (`INT` / `EXT`) at once, not after the first
  telegram.
- The header of Scan shows an antenna mark with the number of meters, then an
  envelope mark with the number of packets, instead of `3/57`, which read as "3
  of 57 meters". When the counts need the room, the frequency is left out.
- **Clear meters** moved from Settings to the main menu. It asks for
  confirmation, shows how many meters were cleared and sets the packet count on
  Scan to 0. Pins stay.
- **Settings** is no longer in the main menu: press Left (`Config`) on Scan.
- **Reset to default** saves the settings and goes straight to Scan.

### Fixed
- Connecting qFlipper or lab.flipper.net to the running app no longer reboots
  the Flipper with "out of memory", with the external CC1101 too. The exception
  is a list of about 32 meters: with Scan on the screen it usually still
  reboots, so leave Scan first; from the main menu it rarely does.
- Too little memory no longer reboots the Flipper when the app saves the meter
  list, settings, pins or a key, writes the SD log, keeps a decrypted reading or
  opens Config. If the list can't be saved on exit, `meters.csv` stays as it was.
- A failed save, a crash or a pulled card no longer destroys `meters.csv`: a
  complete list stays, the old or the new one.
- Unplugging USB while the external CC1101 receives no longer leaves the module
  without power, with `EXT` on Scan and nothing heard. Reception goes on within
  about a second.
- Sanxing S34U28 electricity meters decrypt with their key. They put `60 9B`
  where the `2F 2F` check bytes belong, so the right key was rejected.
- Techem Vario heat meters with version 0x27 and medium 0x43 show their
  readings in kWh. They came out as a hex dump.
- Scan fills the screen when a filter shortens a list that was scrolled down.
  Before, it could show 3 of 7 meters, or 1 of 5, with empty lines below.
- The Encrypted page said `Key  does not fit` for a decrypted telegram whose
  text was not kept. It says `Readings  no memory` now.

## [1.14.0] — 2026-12-23

### Added
- Time of day (3-byte) records.
- BMeters Hydrodigit versions 0x15 (water) and 0x17 (water, warm water;
  HYDRODIGIT-S1) are decoded. They came out as unknown meters.
- BMeters Hydrodigit version 0x1E (water), same layout as 0x17; not yet
  checked against a real meter.
- BMeters Hydroclima heat cost allocator version 0x34: current and previous
  consumption and average ambient temperatures. Its short history frames
  show no readings.
- Sontex warm water meter (version 0x48), Kayon radio module for water meters
  and Orno water meter are named; their values were already read as plain OMS.
- Meters that send an encrypted OMS telegram inside an extended link layer
  (e.g. Ebeco 500, XEEny, Hager smoke detector, Techem Vario 451 MID) are
  shown as locked and decrypt with their key.
- Meters behind a radio module (CI 0x72 naming another meter than the sender):
  a `Meter` row gives the ID of the meter itself, on a locked one too, and the
  list shows its type. It is decoded by its own driver when there is none for
  the module, and a key in `keys.csv` may be under either ID.
- Extended link layers with a second address (CI 0x8E, 0x8F).
- Start of a tariff is shown as a date (`TariffStart`).

### Changed
- Meter values: current readings come first. Stored, tariff, sub-unit,
  maximum and minimum, backward-flow and per-phase values are marked in
  their label (`Volume#1`, `EnergyT2`, `PowerMax`, `EnergyRev`).
- **Log to SD** collects telegrams in memory and writes them in 512-byte
  chunks: when one is full, after 10 seconds, when the log is switched off
  and on exit. It used to open the file and write it in small pieces for
  every telegram. After a card error it tries again every 10 seconds.

### Fixed
- Model and version numbers sent as BCD digits or as a binary number (e.g.
  Sontex meters, EI6500 smoke detector) are shown; they were left out or
  came out as dots.
- The meter list no longer shows the start or duration of a stored tariff as
  the reading.
- Time since the last readout (`SinceRead`) was too large by a factor of 10 to
  1000 for minutes, hours and days, and had no unit.
- Duration of a tariff was too large by a factor of 10 to 1000 and had no unit.
- The century a meter sends with a date and time is used.
- Encrypted data inside an extended link layer was read as records and could
  show made-up values.
- A long list of values no longer ends in a number cut in the middle: a row
  that does not fit is left out.
- The meter list no longer shows a flag or a version string as the reading.
- A value the meter flags as an error shows as `error`, not as a number, and
  a date and time it flags as invalid is not shown.
- Wrong names, units or scales for several extended codes: battery operating
  time was shown as reactive or apparent energy, and some volume, mass and
  gallon values were off by factors of 10 to 1000.
- Correction factors the meter sends with a value are applied, and values
  finer than six decimals keep their scale.
- The detail screen gives each flag of the frame status its own **Status**
  row, so a meter reporting several (e.g. ALARM with PERM ERR) no longer has
  them cut off, and the Encrypted page shows a reported problem after
  decryption too.
- Hydrodigit: the fraud date no longer takes the fraud type into the month
  (`2023-23-31`), the type has its own `Tamper` row, and an unset date is no
  longer shown as `2000-00-00`.
- Hydrodigit: a 15 or 31 in the meter's date or time no longer breaks the
  values after the total.
- GWF water, BMeters Hydroclima (versions 0x53 and 0x85) and Zenner B.One: a
  15 or 31 in a date, time or counter no longer cuts off the values after it
  or shows wrong ones.
- Techem FM radio 4 water meters (warm and cold) are decoded: total, value at
  the target date, target date and date of the last update. They were shown
  as a hex dump. Their encrypted OMS telegram is named too. The total is target + since then, as on MK-Radio 3/4; it is
  not checked against the display of a meter with a target above 0.
- Techem heat cost allocators of version 0x6A are named and decoded in their
  OMS telegram.
- Unencrypted OMS telegrams of Techem heat cost allocators (versions 0x69 and
  0x94) were read with the layout of the proprietary frame and showed wrong
  values.

## [1.13.0] — 2026-12-22

### Added
- Meters that send both in clear and encrypted under one ID (Techem): the
  detail screen has an **Encrypted** page with the state of the encrypted
  telegram, key entry and, once a key fits, its values. The two no longer
  replace each other.
- The meter list marks encrypted telegrams with a lock: closed without a
  key, `!` when the key does not fit, open once decrypted.
- In the meter list, Right switches between the meter's type and its
  manufacturer, Left opens Settings, and Up / Down wrap around at the ends.

### Changed
- The meter list has fixed columns: names are no longer shortened to make
  room. Readings are cut to about 8 characters there (`4260000 Wh` →
  `4260 kWh`); the detail screen has the full value. The footer has buttons
  instead of the filter and sort order; an active filter is named in the
  header.
- In the meter list, a meter remembered from the last launch and not heard
  yet shows a clock mark instead of dotted signal bars. Dotted bars at a
  weak level looked the same as solid ones, so it was unclear whether a
  weak meter had been heard again.
- The app uses less RAM: about 20 KB stay free while it scans instead of
  15 KB (Unleashed unlshd-098).

### Fixed
- A meter that sends the same ID both in clear and encrypted (Techem) keeps
  its readings when an encrypted telegram without a key arrives. Before, the
  row turned to `ENC` until the next one in clear.
- The transmit interval and the finder's countdown of such a meter: each
  kind of telegram is timed on its own. Before, the pair sent 5 s apart
  counted as an interval of 5 s and the meter was always `late`.
- T1 / C1: after a frame, or noise taken for one, the radio looks for the
  next frame at once. Before, it kept reading noise until its buffer
  happened to overflow, and missed the meters sent meanwhile.
- C1 frames are recognised by their full sync (`54 3D 54 CD` / `54 3D 54 3D`),
  also in T+C. Before, the second `54` was taken for frame data.
- S1 uses the right chip rate (32.768 kchip/s) and counts the block CRCs in
  the frame length. Before, no S1 frame could be received.

## [1.12.0] — 2026-12-21

### Added
- Compact frames (CI 0x79, 0x7B, 0x73), also encrypted (OMS mode 5 / 7),
  decode on every meter: from the formats wmbusmeters ships (Kamstrup
  water, heat and pressure, EM24, OmniPower, Engelmann FAW and SensoStar)
  or from a format learned from the meter's full frames. Until the format
  is known the meter shows `wait full frame` and no values; a frame that
  fails its CRC shows `CRC mismatch` instead of values.
- Techem TSD2 smoke detectors show their status (OK, SMOKE, DEFECT) and the
  previous date.
- Log files are named by the Flipper's date and time
  (`session_YYYY-MM-DD_HH-MM-SS.log`, `session_noclock_<tick>.log` when the
  clock is not set), and each JSON log line has a `device_time` field.

### Fixed
- CI 0x73 frames are no longer read by the OMS walker as records (junk
  rows); CI 0x7B / 0x73 now show their TPL status and can be decrypted.
- OMS mode 5 frames with fewer encrypted blocks than the frame holds now
  decrypt; the bytes after the encrypted blocks are read in clear.
- Kamstrup KWM2231 compact frames decode; their format had a stray byte and
  never matched.
- Techem MK-Radio 4a (`TCH,95,37`, `HYD,FE,06`) frames are decoded as OMS
  records; before, fixed offsets showed an invented volume.
- Techem Vario Total is computed in one step and is no longer up to 1 kWh off.
- OMS records: variable-length (LVAR) fields follow EN 13757-3 (binary, BCD
  and text lengths; an `E2` field no longer ends the walk), BCD values with
  invalid digits show no value instead of a wrong number, 32-bit real values
  are scaled by their unit, and small negative values keep their minus sign.
- Format B frames longer than 128 bytes (a second CRC after block 2) are
  accepted; before, they were dropped. Format B telegrams reach the decoder
  without CRC bytes and with a matching length byte.
- OMS records: the RF level a gateway adds (`FD 71`) shows as signed dBm,
  and time units of on time, operating time, averaging and actuality
  durations (s, min, h, d) are read correctly. Long plain-text units,
  8-byte integers, long DIFE chains and very long BCD fields no longer
  misread the records that follow.
- Techem MK-Radio 3/4 water meters say warm or cold water by medium, and
  Hydroclima is named BMeters, its real manufacturer.

### Changed
- `DISCLAIMER.md`: the EU 2018/2002 reference now reads as a right to
  consumption data, not to the meter's key.

## [1.11.0] — 2026-12-21

### Added
- 31 more meter versions from wmbusmeters are recognised by name: Qundis
  Q-Water, Q-Heat and Q-Smoke (also with the LSE code), Kamstrup MULTICAL,
  Diehl Hydrus and Apator amiplus (EGM). They used to show as a generic
  OMS meter.
- `scripts/gen_registry_vectors.py --mvt` prints the wmbusmeters MVT rows
  our drivers miss, ready to paste; `--unmapped` lists the wmbusmeters
  drivers not ported yet.
- 18 more wmbusmeters drivers are recognised by name: Actis Link water,
  Baylan heat, Develco and Sanxing electricity, Ebeco 500 thermostat, Hager
  smoke detector, IOmeter and XEEny electricity readers, Itron eHCA, Janz
  eRegister water, Joy H100 HCA, Metrona and Telmetric HCAs, pikkerton
  thermometer and voltmeter, Integra Topas ESKR 2 water, Deltamess Trinnity
  heat; Apator Ultrimis also with version 0x20.

### Fixed
- Meter date-times sent as 6 bytes (EN 13757-3 "type I", e.g. Hager smoke
  detector, Joy H100, Develco, Itron eHCA) now show the right date and
  time with seconds; they were read as the 4-byte format and gave dates
  such as "2016-09-15 27:40" or "2032-13-17".
- Unencrypted meters with a TPL header (CI 0x7A / 0x72) no longer show
  made-up first rows such as "Energy 0.02 Wh", and no longer fall back to a
  "no decoder" hex dump when the access number looks like a record (e.g.
  Elvaco CMa10w): the header bytes were read as records. BFW 240-Radio HCA
  values and dates are now right. The raw hex on the Data page starts at
  the first record, as on decrypted meters.
- Qundis Q-Caloric, ista and Brunata heat cost allocators show their real
  readings and dates (e.g. "HCA 127 u", "Date 2018-12-31") instead of
  garbage such as "Now 295 u, Period 2035-05-14": they send standard OMS
  records, which a fixed 12-byte layout misread. ista heat meters
  (`IST,a9,04/0c`) are labelled ista heat meter instead of ista HCA, and
  Honeywell 205W (`LSE,2c,08`) is recognised as Qundis HCA. Unset dates
  (`FFFF`) are left out instead of showing as "2127-15-31".
- Zenner C5-ISF meters with medium 0x07 (ZRI,88,07) were shown as Minomess water.
- Six meters were shown under another meter's name and now have their own:
  Brunata water (was Waterstar M), Zenner IUWS (was Minomess), Elvaco CMa10w
  and CMa12w (were ELV/eQ-3 sensor), Relay PadPuls M2 (was Relay gateway) and
  the Kaden / Ecomess type 07 water meter (was VIPA Kaden HCA or Picoflux).

## [1.10.0] — 2026-12-20

### Added
- **Transmit interval per meter**: the app learns how often each meter
  sends from the gaps between its packets (repeats and missed packets
  don't skew it) and shows it on the Info page, e.g. `~4m`. A meter
  silent for more than three intervals shows `late 2h` instead.
- The meter finder counts down to the next expected packet
  (`next 1:20`, then `due`, then `late 0:40`), so you know when to
  stand still.
- The interval is kept in `meters.csv` (format v2; v1 files still load)
  and exported as an `interval_s` column in **Export CSV**.
- `scripts/ufbt` builds the app without installing anything: on its first
  run it sets up ufbt and the Flipper SDK inside the clone (`.ufbt/`).
- `scripts/ram` reports the app's RAM use: `static` from the build
  (sections, struct sizes, biggest buffers), `device` as free heap on a
  connected Flipper with the app closed and open.

## [1.9.0] — 2026-12-20

### Added
- The meter list is remembered across launches: every meter with its last
  reading is saved to `meters.csv` on the SD card when you leave the app.
  Restored meters show dotted signal bars until they are heard again.
  **Settings → Clear meter list** (OK) empties the list and the file;
  pinned meters stay pinned.
- **Export CSV** in the main menu writes the meter list to
  `export/meters_<date>_<time>.csv` (manufacturer, ID, medium, version,
  dBm, packets, encryption state, reading).
- **Key entry on the Flipper**: OK on the Data page of a locked meter
  (`[OK Key]`, badge `ENC` or `BAD`) opens a hex keypad for its AES key.
  The key is used from the meter's next packet and appended to
  `keys.csv`; a meter whose key failed opens on that key so a typo is
  quick to fix. On a locked meter a long OK now shows the raw bytes.
- A **Status** row on the Data page shows the meter's status byte from
  the frame header: `OK`, or `BUSY` / `ERROR` / `ALARM`, `POWER LOW`,
  `PERM ERR`, `TEMP ERR` and `MFCT xx` for the manufacturer bits. The
  row comes first when it is not `OK`, and it is shown on encrypted
  meters too, since that byte is not encrypted.

### Changed
- The detail Data page follows each new packet from the meter: the
  readings and the raw hex update in place, keeping the scroll position
  and the Raw / Fields choice. They used to stay as they were when the
  meter was opened.

### Fixed
- A `keys.csv` line with a malformed meter ID is skipped; it used to load
  as a key for ID `00000000`.
- Meters that were never matched by their driver because version and medium
  were swapped in its table now reach it: Sontex RFM-TX1, Zenner B.One,
  GWF water (custom decoders), and Zenner Minomess cold water `ZRI,00,16`.
- BMeters Hydroclima HCAs (`BMP,53,08`, `BMP,85,08`) get the Hydroclima
  decoder again (averages, temperatures) instead of the plain OMS walker.
- Qundis Q-Heat heat meters are no longer decoded as Qundis HCAs, and Zenner
  Caltos HCAs (`ZRI,FC,08`) are labelled Zenner HCA instead of Qundis HCA.
- `KAM,33,02` is labelled Carlo Gavazzi EM24 instead of Kamstrup OmniPower;
  Maddalena EVO868 (`MAD,50,07`) and Engelmann Waterstar (`EFE,03/70,07`)
  are no longer taken by the brand-wide Maddalena water and Engelmann FAW
  entries.
- More versions are recognised, as in wmbusmeters: Apator Aquastream
  `IMT,10,07`, Apator ELF `APA,42,0C`, Engelmann HCA-E2 `EFE,25/29,08`,
  Sensostar `EFE,00,0D`, Itron heat `ITW,07,0D`, Landis+Staefa water
  `LSE,17/D8,06` and `LSE,33,07`, Maddalena Microclima `MAD,00,0C/0D`,
  Diehl Sharky `DME,40,0C` and `HYD,2F/53,04`.

## [1.8.0] — 2026-12-20

### Added
- **Meter finder**: OK on a meter's Signal page (`[OK Find]`) opens a
  full-screen view with the latest dBm in big digits, its change from the
  previous packet and a tall RSSI sparkline. Each packet from that meter
  plays a tone whose pitch rises with the signal (one semitone per 2 dB,
  -110 to -40 dBm); the beep for other meters is muted and the backlight
  stays on. OK or Back returns to the Signal page.
- OMS security mode 7 (AES-128-CBC with a key derived through AES-CMAC,
  used by newer OMS 4 meters) is decrypted when the meter's key is in
  `keys.csv`; these meters were always shown as `ENC`.

### Fixed
- Mode 5 frames with a long transport header (CI 0x72) read the access
  number and configuration word from the wrong bytes, so they could show
  the wrong encryption mode and did not decrypt.

## [1.7.0] — 2026-12-20

### Added
- **Settings → Reset to default** (press OK) puts Mode, Filter, Sort by,
  Log to SD and Module back to their factory values. Pinned meters and
  keys are not touched.
- Favourite meters: OK on a meter's Info page pins or unpins it
  (`[OK Pin]` / `[OK Unpin]`). Pinned meters are listed first with a pin
  mark, are never evicted when the 32-meter table is full, and stay in the
  list under the Top 10 / 5 / 3 filters. The new **Filter → Mine** shows
  only pinned meters. Pins are kept in `favourites.csv` on the SD card.

## [1.6.0] — 2026-12-20

### Added
- Settings are remembered across launches: Mode, Filter, Sort by and
  Module are saved to `settings.txt` on the SD card when you leave the
  Settings screen. Log to SD still starts Off on every launch.

## [1.5.1] — 2026-12-20

### Fixed
- Techem heat meters with medium 0x43 or 0xC3 (Vario, compact5) are
  labelled Heat in the meter list and on the Info page (were `?` and
  "Unknown").

## [1.5.0] — 2026-12-20

### Added
- Techem Vario heat meters with version 0x17 and medium 0x43 are decoded
  (were shown as `TCH Unknown CI=A2`).

### Fixed
- Techem Vario 451 MID (`TCH,17,04`) frames no longer show made-up energy
  values: the Vario decoder now reads only CI=A2 frames, and these are shown
  as a hex dump.

## [1.4.1] — 2026-12-20

### Fixed
- The Info page's footer buttons were bold; they now use the same regular
  font as the Data and Signal pages.

## [1.4.0] — 2026-12-20

### Added
- The About screen shows the app version (`wmbuster v1.4.0`), so a bug
  report says which build it came from.

### Changed
- The detail screen has three pages with button footers, stepped through
  with Left/Right. Info: ID, model, medium, the `V=.. T=.. CI=..` bytes
  (now for every meter, not only those without a driver), dBm and packet
  count, one field per line so nothing is cut; Left goes back to the meter
  list (as Back does). Data: the readings, 4 rows with scrolling, and OK to
  toggle the hex dump. Signal: the live RSSI sparkline across the screen
  with the min and max dBm it spans. Replaces the small "OK raw" hint drawn
  over the last row.
- The meter list shows the reading without its label: `120.1 m3`, not
  `Now 120.1 m3`.

### Fixed
- The meter list no longer cuts the last digit of the meter ID (`TCH 562`
  instead of `TCH 5620`) or the unit of the value when the value is long.
- The meter list labels Techem warm and cold water meters (medium 0x62 /
  0x72) `HotW` and `Wat`; they were shown as `Heat`.
- The meter list uses one form of the medium label for all rows (`Heat`,
  `H` or none, the fullest that fits everywhere) instead of shortening it
  only in rows with wider digits, which mixed `TCH Heat 5614` and
  `TCH H 5623`.

## [1.3.3] — 2026-12-20

### Changed
- Detail screen of a meter without a driver starts with a `Type` row:
  version, medium and CI byte in hex (`V=52 T=62 CI=A2`), so a screenshot
  identifies the device. The header alone showed only "Unknown".
- The `Repo` row is gone from the hex dump of undecoded frames.

### Fixed
- Diehl IZAR / PRIOS water meters (DME, HYD and SAP) now reach their
  decoder. Their (M, V, T) rows had version and medium swapped, and Diehl
  PRIOS frames send the address field in a different order, which the app
  did not read. The meter list also shows the right meter ID for them.
- Apator NA-1 water meters are named again: their (M, V, T) row had
  version and medium swapped.

## [1.3.2] — 2026-12-19

### Fixed
- Techem MK Radio 3/4/3a water, compact5 and Vario heat meters and the TSD2
  smoke detector now reach their decoders: their (M, V, T) rows had version
  and medium swapped. They used to fall through to the generic OMS decoder,
  which showed nonsense rows such as a 13-digit `VolFlow`.
- A frame with a manufacturer-private CI byte that no driver claims is shown
  as a hex dump instead of being decoded as OMS records.
- Techem Vario heat: kWh values were 100 times too large.
- Generic OMS rows no longer carry a colon after the label (`VolFlow  0.5 m^3/h`).
- Techem medium 0x62 is labelled "Warm water" and 0x72 "Cold water" (were
  "Heat (volumetric)" and "Heat (compact)").

## [1.3.1] — 2026-12-19

### Changed
- Detail header: the latest RSSI now sits at the right end of line 1, next
  to the sparkline, which fills the space after the id. Line 2 keeps the
  model name, cut with an ellipsis when it doesn't fit, and the packet
  count. A dotted line marks the graph's place until the second packet.

## [1.3.0] — 2026-12-19

### Added
- Live RSSI sparkline of the last 32 packets in the meter detail header;
  the dBm value moved to the second header line. The header and sparkline
  update while the page is open.

## [1.2.0] — 2026-12-19

### Added
- Kamstrup MULTICAL 21, flowIQ 2200 and KWM 2230/3230 decoder: full and
  compact frames (total, target, status with durations, flow,
  temperatures).
- Extended link layer (CI 0x8C/0x8D) with AES-128-CTR decryption, using the
  same `keys.csv`.

### Fixed
- AES-128 mode 5 decryption never succeeded on the device: the hardware
  crypto engine only takes AES-256 keys. Decryption now uses a software
  AES-128, and the mode-5 IV is built per EN 13757-7 (AccessNo x 8).
- Compact frames (CI 0x79) from meters without a dedicated driver are shown
  as a hex dump instead of being misread by the generic DIF/VIF walker.

### Changed
- Sources moved under `src/`, grouped by layer: `app/`, `protocol/`,
  `radio/` (was `subghz/`), `ui/` (was `views/`), `drivers/`. The icon moved
  from `images/` to `assets/`.
- Docs consolidated: `CONTRIBUTING.md` is now at the repo root, and the
  driver reference plus per-vendor notes are in `docs/drivers.md`.

### Removed
- Unused functions: `key_store_save`, `meters_db_clear`,
  `scan_canvas_focus_meter`, `wmbus_3of6_decode_chip`, `wmbus_link_to_str`,
  `wmbus_radio_detect_external`, `wmbus_worker_inject`,
  `wmbus_worker_get_stats` and the worker counters only it read.

## [1.1.2] — 2026-12-19

### Changed
- **Built against Flipper SDK 1.5.1 (firmware API 88.2).** The `.fap` now
  loads on firmware with API 88.x (88.2 and newer, e.g. 88.3). Firmware
  1.4.x (API 87) is no longer supported by the release build; build it
  yourself with `ufbt update --branch=1.4.3`. No source changes were needed:
  the API version comes from the SDK the app is built against.
- CI and release workflows pin the SDK explicitly instead of following the
  moving `release` channel.
- Project is now maintained at
  [navysuntum/wmbuster](https://github.com/navysuntum/wmbuster), based on
  [i12bp8/wmbuster](https://github.com/i12bp8/wmbuster).

## [1.1.1] — 2026-05-01

### Fixed
- **Internal CC1101 receiving nothing in 1.1.0.** Routing the on-board
  radio through the `subghz_devices_*` plugin API left the chip in a
  state where the FIFO never accumulated bytes, so no telegrams were
  decoded. Reverted the internal path to direct `furi_hal_subghz_*`
  calls (the same code that worked in 1.0). The plugin abstraction is
  retained for the external module, which it was actually designed for.

### Changed
- Trimmed README, GitHub Pages, and source comments. The external CC1101
  toggle is documented as a one-liner; standard practice in any modern
  Sub-GHz app and not worth a feature pitch.

## [1.1.0] — 2026-04-30

### Added
- **External CC1101 module support.** `Settings → Module → External` routes
  the radio through the `cc1101_ext` plugin on the GPIO header, with auto-
  fallback to the on-board chip when no external module is detected. Lifted
  from ProtoPirate's `radio_device_loader` pattern. OTG power is enabled
  only while scanning.
- **New manufacturer drivers**:
  - `bmeters/hydrodigit` — BMeters Hydrodigit water (firmware 0x13)
  - `engelmann/hydroclima` — Engelmann Hydroclima room-temperature HCA
  - `sontex/rfmtx1` — Sontex RFM-TX1 water (legacy XOR + new OMS firmwares)
  - `zenner/zenner0b` — Zenner B.One water (1/256000 m³ resolution)
  - `apator/apator_na1` — Apator NA-1 water
  - `techem/mkradio3a` — Techem MK-Radio 3a water (compact frame v0x70)
  - `misc/gwfwater` — GWF water (CI 0x8C ELL frames)
  - `misc/bfw240radio` — BFW 240-Radio HCA
- **Driver engine refactor.** Introduced `drivers/engine/` with a uniform
  `WmbusDriver` interface (`mvt`, `decode_ex`, optional legacy `decode`) and
  a static registry. New drivers drop into `drivers/europe/<vendor>/` and
  ship as one C file each — see `drivers/CONTRIBUTING.md`.
- **Host-side regression tests.** `tests/test_izar` and `tests/test_ports`
  exercise every new driver against the wmbusmeters reference telegrams.
  Wired into `make -C tests check` and the GitHub Actions workflow.

### Fixed
- **OMS short/long header was being walked as DIF/VIF.** `oms_split_emit`
  now skips the post-CI header (4 bytes for `CI=0x7A/0x5A`, 12 bytes for
  `CI=0x72/0x53/0x8B`) before invoking the application-layer walker. This
  removes a class of phantom records (e.g. an "ACC" byte being decoded as
  a 4-byte volume) that affected every unencrypted CI=7A/72 frame.
- **`rfmtx1` index off-by-one.** The driver was treating `apdu[0]` as the
  CI byte instead of post-CI, so the legacy XOR de-obfuscation reached past
  the volume field and the BCD datetime decoded as garbage. Re-anchored
  every offset against `frame[11] → apdu[0]`.
- Added regression tests for both bugs above.

### Changed
- Worker thread now talks to the radio through the `subghz_devices_*` API
  instead of `furi_hal_subghz_*` directly. The chip-FIFO drain still uses
  raw SPI, but now selects the right bus handle (`furi_hal_spi_bus_handle_subghz`
  for internal, `_external` for external) based on the active device.
- **License changed from MIT to GNU GPL v3.0 or later.** Aligns with the
  upstream reference implementations (`wmbusmeters`, `rtl_433`) we
  cross-checked against and ensures any redistributed derivative ships
  its complete corresponding source. Re-using earlier 1.0.x sources is
  still possible under MIT; the GPLv3 terms apply from 1.1.0 onwards.

## [1.0.0] — 2026-04-29

### Added
- Initial public release.
- Modes T1 / C1 / T+C / S1 on the 868 MHz band (CC1101 only).
- EN 13757-3 application-layer walker covering Energy, Volume, Mass,
  Power, Volume flow, Mass flow, temperatures, pressure, on-time / operating
  time, dates, HCA units, fabrication number, bus address.
- Manufacturer drivers: Techem (HCA / heat / water / smoke), Kamstrup,
  Diehl / Hydrometer / Sappel (incl. IZAR), Qundis / ista / Brunata.
- AES-128 mode 5 decryption with `keys.csv` on SD card.
- SD logging of raw + parsed telegrams for offline analysis.
- Custom canvas views for the meter list and per-meter detail page.

[Unreleased]: https://github.com/navysuntum/wmbuster/compare/v2.3.0...HEAD
[2.3.0]: https://github.com/navysuntum/wmbuster/compare/v2.2.0...v2.3.0
[2.2.0]: https://github.com/navysuntum/wmbuster/compare/v2.1.0...v2.2.0
[2.1.0]: https://github.com/navysuntum/wmbuster/compare/v2.0.0...v2.1.0
[2.0.0]: https://github.com/navysuntum/wmbuster/compare/v1.15.2...v2.0.0
[1.15.2]: https://github.com/navysuntum/wmbuster/compare/v1.15.1...v1.15.2
[1.15.1]: https://github.com/navysuntum/wmbuster/compare/v1.15.0...v1.15.1
[1.15.0]: https://github.com/navysuntum/wmbuster/compare/v1.14.0...v1.15.0
[1.14.0]: https://github.com/navysuntum/wmbuster/compare/v1.13.0...v1.14.0
[1.13.0]: https://github.com/navysuntum/wmbuster/compare/v1.12.0...v1.13.0
[1.12.0]: https://github.com/navysuntum/wmbuster/compare/v1.11.0...v1.12.0
[1.11.0]: https://github.com/navysuntum/wmbuster/compare/v1.10.0...v1.11.0
[1.10.0]: https://github.com/navysuntum/wmbuster/compare/v1.9.0...v1.10.0
[1.9.0]: https://github.com/navysuntum/wmbuster/compare/v1.8.0...v1.9.0
[1.8.0]: https://github.com/navysuntum/wmbuster/compare/v1.7.0...v1.8.0
[1.7.0]: https://github.com/navysuntum/wmbuster/compare/v1.6.0...v1.7.0
[1.6.0]: https://github.com/navysuntum/wmbuster/compare/v1.5.1...v1.6.0
[1.5.1]: https://github.com/navysuntum/wmbuster/compare/v1.5.0...v1.5.1
[1.5.0]: https://github.com/navysuntum/wmbuster/compare/v1.4.1...v1.5.0
[1.4.1]: https://github.com/navysuntum/wmbuster/compare/v1.4.0...v1.4.1
[1.4.0]: https://github.com/navysuntum/wmbuster/compare/v1.3.3...v1.4.0
[1.3.3]: https://github.com/navysuntum/wmbuster/compare/v1.3.2...v1.3.3
[1.3.2]: https://github.com/navysuntum/wmbuster/compare/v1.3.1...v1.3.2
[1.3.1]: https://github.com/navysuntum/wmbuster/compare/v1.3.0...v1.3.1
[1.3.0]: https://github.com/navysuntum/wmbuster/compare/v1.2.0...v1.3.0
[1.2.0]: https://github.com/navysuntum/wmbuster/compare/v1.1.2...v1.2.0
[1.1.2]: https://github.com/navysuntum/wmbuster/compare/v1.1.1...v1.1.2
[1.1.1]: https://github.com/navysuntum/wmbuster/compare/v1.1.0...v1.1.1
[1.1.0]: https://github.com/navysuntum/wmbuster/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/navysuntum/wmbuster/releases/tag/v1.0.0
