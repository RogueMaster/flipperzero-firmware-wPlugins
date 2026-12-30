# LBJ Receiver for Flipper Zero

Listens to the China Railway train approach warning channel (列车接近预警, "LBJ",
TB/T 3504) and lists the trains it hears. Locomotives broadcast on 821.2375 MHz,
2-FSK, POCSAG 1200 Bd; each transmission carries the train number, direction,
speed and kilometre mark, and newer equipment adds the class letter, locomotive
number, route name and position.

Receive only: the app contains no transmit code.

**Status: works beside the line.** On 2026-12-12 the app logged nine passing
trains in Beijing on a Flipper Zero with firmware 1.5.1 (API 88.2), using the
built-in radio and the default settings. The other bandwidths, the frequency
trim and an external radio module are still untried.
See [What is tested](#what-is-tested).

## Screens

![Train list](screenshots/list.png) ![Details](screenshots/detail.png)
![Settings](screenshots/settings.png)

(taken from the device with sample trains in the list)

**List** – one row per train, newest on top (16 at most):

    ▲ K1462      116   235.5   8s
    ▼ 41021       64   240.1  32s

arrow = 上行 (up) / 下行 (down), train, speed in km/h, kilometre mark, time
since it was last heard. A train that sent no train number is shown by its
locomotive. A `?` behind the number (`41021?`) means it was read from a weak
transmission and may be wrong; the mark goes away when the number is read a
second time. The header shows the signal strength right now. While nothing has
been heard the screen shows the receiver's counters instead (POCSAG sync words
and good codewords), which tell a dead receiver from a quiet line.

| Key | |
|---|---|
| Up / Down | select |
| OK | details of the selected train |
| Left | settings |
| Back | leave the app |

**Details** – train and route name, direction, speed, kilometre
mark, locomotive type and road number, position in degrees, signal strength,
how often and since when the train was heard. Up / Down step through the trains,
Back returns to the list. For a passenger train found in the timetable a line
with its origin and destination is added; see [Timetable](#timetable). The names
are in Chinese or English, as set; see [Names in English](#names-in-english).

**Settings**

| Setting | | |
|---|---|---|
| Bandwidth | 58 kHz (default), 102 kHz, 270 kHz | receiver filter. Narrow gives the best range; try a wider one if sync words are counted but no trains appear |
| Freq trim | −10 … +10 kHz | shifts the receive frequency, for a Flipper whose crystal is off |
| Sound | on / off | one beep for a new down train, two for an up train |
| Vibro | on / off | |
| Log to SD | on / off | |
| Names | Chinese (default), English | route and station names on the details screen; the log always has the Chinese route name |
| Timetable | date of the data | OK shows the QR code of the page that updates it |

A new train lights the display and blinks green; every further message blinks
blue.

## Timetable

Trains do not send where they come from or go to. The app looks that up by class
letter and number in a table on the SD card, so it shows nothing for freight
trains (they are in no public timetable), for a number still marked `?`, and for
a train whose class letter was not received: the same digits can belong to
several trains. The table is a planned timetable; diverted or shortened runs are
not in it.

Every version of the app brings the timetable of its day, so updating the app is
enough. To get a newer one between two versions, open Settings →
Timetable and scan the code, or go to
<https://shauntsung.github.io/lbj_receiver/>. In Chrome on a computer or an
Android phone the page writes the table to the Flipper over USB or Bluetooth. On
an iPhone it offers the file for download, and the file manager of the Flipper
mobile app puts it on the SD card. The app may stay open meanwhile: it uses the
newest complete `timetable*.bin` in `/ext/apps_data/lbj_receiver`, or its own if
that is newer.

The table is made by `tools/make_timetable.py` from an open dataset;
`tools/extra_trains.csv` adds the numbers that dataset lacks, looked up on 12306
at the end of December 2026. The page is in `web/`;
`tools/publish_page.sh` builds its table and publishes both on GitHub Pages.

## Names in English

With Names set to English the stations read `Beijing West` or `Harbin`, the
routes `Jingcheng Line` or `Chongqing Hub`. `tools/names_en.csv` lists every end
station of the timetable: pinyin as 12306 spells it, the direction in English,
and the usual English spelling where there is one (Urumqi, Lhasa). Anything not
on the list, which is nearly every route, is spelled in pinyin character by
character; a character with several readings can come out wrong there, and one
that was not received shows as `?`. To correct a name, change the list and run
`tools/make_names.py`.

## Log

With logging on, every received message is appended to
`/ext/apps_data/lbj_receiver/lbj_YYYY-MM-DD.csv` (date and time from the
Flipper's clock):

    date,time,direction,train,class,speed_kmh,km,loco,loco_type,loco_end,route,
    route_gb2312,longitude,latitude,rssi_dbm,fixed_bits,bad_codewords,rail_time,
    raw_info,raw_info2,train_fixed_bits

`route` is UTF-8, `route_gb2312` the same eight bytes in GB2312 (left aligned).
Longitude and latitude are in decimal degrees exactly as the locomotive sent
them. `fixed_bits` and `bad_codewords` say how clean the reception was.
`rail_time` is the time broadcast (address 1234008) when the message was one.
`raw_info` / `raw_info2` are the message digits as a pager would print them,
`?` where they could not be read. `train_fixed_bits` is the number of repaired
bits in the part that carries the train number: with 2 the number may be wrong.

A file that an older version of the app began gets the header line again in
front of the first row with the new columns.

## External radio

An external CC1101 module on the GPIO header is used when one is found at
start; the header then shows `ext`. The internal radio receives 821 MHz through
its 868 MHz path, so the antenna is not ideal for it – expect less range than on
868 MHz.

## Build and install

    ufbt                # builds dist/lbj_receiver.fap
    ufbt launch         # installs and starts it on a Flipper connected by USB

The route name font (`files/gb2312_12.bin`, all of GB2312 at 12 px) is packed
into the .fap and unpacked to the SD card the first time the app starts. It is
made from Fusion Pixel Font with `tools/make_font.py`.

## What is tested

    make -C test          # decoder and train list
    make -C test render   # screens, font file, timetable and log; needs the u8g2 sources
    node test/sync_test.mjs <folder>   # companion page; the file says what it needs

- `make -C test`: the POCSAG and LBJ decoding and the train list, on generated
  pulse trains: both polarities, timing jitter, noise between and inside
  transmissions, bit errors up to what the code can repair, lost codewords,
  cut-off transmissions; an hour of pure noise must give no train.
- `make -C test render` draws the screens with the firmware's fonts into
  `test/build/screens/*.png` and runs the font file, names, timetable and log code. The layout
  of every screen was checked by eye in these pictures.
- `sync_test.mjs` runs the companion page's connection code against a pretended
  Flipper over USB and Bluetooth, with the official message definitions.
- The test also replays messages and the whole train list of the field log
  below.
- On the device, beside the line in Beijing, 2026-12-12, 17:00 to 18:03
  (built-in radio, 58 kHz, trim 0, log on the SD card): 24 messages from nine
  trains and two time broadcasts. Train number, direction, speed, kilometre
  mark, locomotive, route name and position decoded and agree with each other
  from message to message; the time broadcasts match the Flipper's clock. All
  seven messages at −92 dBm or stronger were free of errors, from −102 dBm down
  nearly every one needed repairs, and the weakest one decoded was at
  −113 dBm. A train was heard along at most 0.6 km of line, one to five
  messages per pass. The Flipper was 50 to 100 m from the track with buildings
  and a highway around it, so this reach is that of a blocked view, not the
  limit of the radio.
- Four more logs, 21 to 26 December 2026, version 0.1: 888 train messages, half
  of them complete. They hold 19 passenger trains with a reliable number and
  class letter (C, D and one V); 18 of these are in the timetable of those days.
  The V train shows that locomotives send the letters of the renumbering of
  November 2026.
- Version 0.2 runs on the device, so far without a signal to receive.
- Not tested yet: names in English on the device, 0.2 beside a railway line, whether locomotives also send the
  numbers of the second renumbering of 28 December 2026, and the companion page
  with a real Flipper.
- Not tested: the 102 and 270 kHz bandwidths, the frequency trim, an external
  CC1101 module, and how far the reception reaches with a clear view of the
  line.

## Protocol notes

| Address | Function | Content |
|---|---|---|
| 1234000 | 1 = down, 3 = up | `TTTTT SSS KKKKK`: train number, speed (km/h), kilometre mark (0.1 km), numeric |
| 1234002 | | 50 digits: class letters, locomotive type and number, cab end, route name (GB2312), longitude `dddmm.mmmm`, latitude `ddmm.mmmm` |
| 1234008 | | time `hhmm` |

Seen in the field: a moving locomotive sends about every 200 m, one with no
speed set about every 8 s, and the time follows some of its messages. Freight
trains leave the class blank. The cab end is `0` when it is not given. The
route name is padded with spaces on the right by most locomotives and on the
left by some.

Sources: `protocol/pocsag.c` (bit recovery, sync, BCH(31,21) with two-bit
repair), `protocol/lbj.c` (messages), `lbj_store.c` (train list), `lbj_radio.c`
(CC1101), `lbj_timetable.c` (origin and destination), `lbj_names.c` (names in English),
`views/` (screens).

## Licence and credits

GPL-3.0, see `LICENSE`.

- The message layout follows what these receivers document:
  [SX1276_Receive_LBJ](https://github.com/livequr/SX1276_Receive_LBJ),
  [CC1101_Rx_LBJ](https://github.com/killeder/CC1101_Rx_LBJ),
  [LBJReceiver](https://github.com/Scorpio-yzy/LBJReceiver).
- CC1101 register set and radio selection after
  [flipper-pager](https://github.com/xMasterX/flipper-pager) (GPL-3.0).
- Origins and destinations come from
  [chinese-railway-gtfs](https://github.com/wensimehrp/chinese-railway-gtfs) by
  wensimehrp, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), reduced
  to the first and last station of each train. Trains it does not have
  (`tools/extra_trains.csv`) were looked up in the train search of
  [12306](https://www.12306.cn/); they are not covered by that licence.
- Route and station names are drawn with
  [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font), SIL Open
  Font License 1.1 (`files/gb2312_12.OFL.txt`).
- The pinyin in `files/names_en.bin` comes from
  [pypinyin](https://github.com/mozillazg/python-pinyin) (MIT).

Radio rules differ between countries; check what applies to you before
listening to railway channels.
