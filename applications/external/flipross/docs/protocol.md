# The Meross 434 MHz radio protocol

What is known about the sub-GHz radio link between Meross hubs and their battery-powered sensors,
valves and timers, for anyone who wants to write a receiver or to investigate further. It is unofficial.
No public documentation of this link was found, neither by Meross nor by others.

This document was created as part of the [Flipross app for Flipper Zero](../README.md) and is a
**work in progress**: parts are incomplete and may turn out to be wrong. Only one device type,
the leak sensor MS400, was actually received so far.

Each statement has a mark for how sure it is:

- **[C]** certain: measured or decoded many times
- **[L]** likely: several facts agree
- **[G]** guess: a single hint
- **[P]** published by others, not checked here (see [Sources](#12-sources))

The measurements come from two MS400 leak sensors and one MSH300HK hub (hardware 4.0.0, firmware 4.5.53 after
the upgrade) in Europe, recorded with a Flipper Zero on
31 December 2026 and 1 January 2027: more than 400 valid frames, before and after a firmware upgrade of the hub. All IDs in this document are
invented, except those quoted from published sources.

Contents: [1 Overview](#1-overview) · [2 Radio](#2-radio-layer) · [3 Frame](#3-frame) ·
[4 Addresses](#4-addresses) · [5 Messages](#5-messages) · [6 Timing](#6-timing-and-exchange) ·
[7 Application layer](#7-application-layer) · [8 Devices](#8-devices) ·
[9 Similar protocols and other brands](#9-similar-protocols-and-other-brands) ·
[10 Receiver](#10-writing-a-receiver) · [11 Open questions](#11-open-questions) ·
[12 Sources](#12-sources) · [13 Test frames](#13-test-frames)

## 1. Overview

- A sensor sends a short **report** when its state changes, and about every 5 minutes as a heartbeat [C]. The hub answers with an **acknowledgement**. [C]
- The hub was never heard polling a sensor. [C] for the recorded time, about 30 minutes
- Header, addresses and checksum are readable. The payload looks lightly scrambled, but it does not change
  from message to message, so it is not encrypted with a counter or a random number. [L]
- The hub passes the state on to the cloud, HomeKit or Matter over Wi-Fi or Ethernet. That side is
  documented by others, see [section 7](#7-application-layer). [P]

## 2. Radio layer

| Property | Value | |
| --- | --- | --- |
| Modulation | 2-FSK, bits sent directly (NRZ), highest bit first | [C] |
| Bit rate | 9600 bit/s (104.17 µs per bit) | [C] |
| Deviation | about ±37 kHz | [L] |
| Occupied bandwidth | 91 kHz (20 dB), 105 kHz (99 %) for the MS400 | [P] |
| Preamble | alternating bits: about 140 for sensors, 80 for the hub | [C] |
| Sync word | `2D D4` | [C] |
| Whitening, FEC, Manchester | none | [C] |
| Transmit power | at most 10 mW (10 dBm) in the EU manuals | [P] |

At 10 kbit/s, a receiver gains bits in the long run of zeros in the header, and the checksum fails.

**Channels.** The FCC reports list five channels, 250 kHz apart. [P]

| MHz | Filed for | Heard here |
| --- | --- | --- |
| 433.75 | SSR01 | nothing, in 15 minutes |
| 434.00 | all | pairing: broadcasts of the sensor and answer of the hub [C] |
| 434.25 | MS200, MST100, SSR01 | reports, after the hub upgrade until pairing again [C] |
| 434.50 | MS200, MST100, SSR01 | nothing |
| 434.75 | MS200, MST100, SSR01 | acknowledgements [C]; reports before the hub upgrade, and after pairing again [C] |

The hub API has the fields `workChl`, `curChl` and `nvdmChl`; published values are 1, 2 and 7. [P] So the
channel probably depends on the hub and can change. [L] How these numbers map to MHz is unknown.

**Chips.** The MS400 and MS200H contain an AMICCOM A9129, a sub-GHz radio with an 8051 processor. [P] The MST100
has a separate radio module with a 15.360 MHz crystal, exactly 1600 × 9600 Hz, which fits the same bit rate. [L]
The FCC report of the MS400 names the MS100, MS200, MS300, GS559A and MA100 as having the same circuit and
radio module. [P]

## 3. Frame

After the sync word. Numbers are big-endian, values in hexadecimal.

| Offset | Size | Meaning | |
| --- | --- | --- | --- |
| 0 | 1 | L: length without this byte and the checksum, so total - 2 | [C] |
| 1 | 1 | always `33` | [C], meaning unknown |
| 2 | 4 | destination ID, `FFFFFFFF` = everyone | [C] |
| 6 | 4 | source ID | [C] |
| 10 | 6 | always zero; perhaps for repeaters | [C] / [G] |
| 16 | 1 | L again | [C] |
| 17 | 1 | message type | [C] |
| 18 | 1 | flags, `0F` in most frames, see [below](#byte-18-settings-from-the-hub) | [C] for bit 0 in acknowledgements |
| 19 | L - 18 | payload | [C] |
| L + 1 | 1 | CRC-8, polynomial `07`, initial value `00`, not reflected, over all bytes before it | [C] |

### Byte 18: settings from the hub

| Frame | Byte 18 |
| --- | --- |
| report, broadcast | always `0F` [C] |
| acknowledgement | `0F` = the buzzer of the sensor is on, **`0E` = off** [C], two sensors |
| pairing answer | `0D` in the only one whose header was recorded, meaning unknown |

So bit 0 is the buzzer setting ("Sound alarm" in the Meross app), and the other bits may be further settings. [G] The hub does
not send a command: the setting is in every acknowledgement, as a state. [C] As a sensor seems to listen only after its own
report, a new setting reaches it at the next report, after up to 5 minutes. The sensor confirms it in
[byte 6](#report-of-the-ms400) of the report after that. [C]

Other changes in the app had no effect on any byte: name, room, location, time zone, and the notifications for wet, dry
and low battery. [C]

## 4. Addresses

Every device has a 32-bit ID.

- **Hub**: the last four bytes of its MAC address. [C] for the hub received here, [L] for others: in published data five of six `hubId` values begin with `E9` and one with `AE`. Two known Meross MAC
  prefixes are `48:E1:E9` and `C4:E7:AE`. [P] The same `hubId` is reported by the hub API as a decimal number. [L]
- **Sensor**: the last 8 digits of its 12-digit sub-device ID. [C] The Meross app puts the sub-device ID in the name of an
  exported history file: `1500` followed by the radio ID, for both MS400 here. A published MS400 has `1500 10206190`. [P]
- The first four digits of the sub-device ID give the model, see [section 8](#8-devices). They are **not** in the radio
  ID, so the model cannot be read from the header.

## 5. Messages

| Type | Direction | Payload | |
| --- | --- | --- | --- |
| `64` report | sensor to hub | 7 bytes (MS400) | [C] |
| `65` acknowledgement | hub to sensor | 1 byte, always `CD`; settings are in [byte 18](#byte-18-settings-from-the-hub) of the frame | [C] |
| `66` broadcast | sensor to everyone | 3 bytes, `CD D7 7D` or `CD D7 7E`; the last one is byte 5 of the reports of the same sensor | [C], two sensors |
| `67` pairing answer | hub to sensor | 1 byte, `CC` | [C], two sensors |

The names are ours, from direction and timing.

### Report of the MS400

| Payload byte | Seen | Meaning | |
| --- | --- | --- | --- |
| 0 | `D0`-`D3`, `D6`, `E9`, `EC`-`EF`; `ED` on both sensors at different times | with the mask `CD` a number that changes slowly, 27-36 so far; probably the battery, see [below](#byte-0-the-battery) | [L] |
| 1 | `D4`, `D5` | **`D4` = wet, `D5` = dry** | [C] |
| 2-4 | `79 82 AD` | same on both sensors; perhaps contains the type | [G] |
| 5 | `7D`, `7E` | constant for each sensor, also in its broadcasts | [C], meaning unknown |
| 6 | `AE`, `AF` | **`AE` = buzzer on, `AF` = off**, other bits unknown | [C], two sensors |

### Is the payload scrambled?

The first byte of every payload seems to be XORed with `CD`. [L] An acknowledgement is then 0, a pairing answer 1, and byte 0
of the reports turns from values that jump (`D3`, `D2`, `ED`) into a smooth series (30, 31, 32). For the other bytes the mask is
unknown. With `D5` for byte 1, dry would be 0 and wet 1, but one mask byte per position can always be chosen to fit a constant.
For byte 6, the mask
`A1` would turn `AE` and `AF` into `0F` and `0E`, the values of byte 18 in the acknowledgement. [G]
Common LFSR sequences of 5 to 9 and 15 to 16 bits (selected polynomials) gave no convincing match.

### Byte 0: the battery

Byte 0 XOR `CD`, here called the level, is probably a battery reading. [L]

| Sensor | Level in heartbeats, over 24 hours | Battery in the Meross app |
| --- | --- | --- |
| A | 30, 31, then 32 | 65 % |
| B | 34, 35, then 36 | 85 % |

- The sensor with the higher percentage has the higher level.
- The level drops by about 2 when a sensor repeats a message at once, and is back at the next heartbeat. It was lowest, 27, while a
  sensor sent a lot without an answer. During an outage of the hub it went from 34 to 32, and from 32 to 29, within each group of repeats. After 115 s of being wet it fell from 36 to 33; the beeper
  and the LED run for the first 30 to 60 s of that, as the owner observed. It rose slowly over a quiet night. A battery voltage behaves like this under load and at rest.
- Unit and conversion to percent are unknown. The app may show an older value than the one received. Two sensors are not enough to
  exclude something else, such as a temperature.

## 6. Timing and exchange

- **Airtime**: about 39 ms for a report, 27 ms for an acknowledgement. [C]
- **Acknowledgement**: starts about 20 ms after the report ended (hub before the upgrade), or 35-50 ms (after). [C]
- **Without an answer**: with the hub unplugged for 25 minutes, both sensors sent each report three times, about 1 s apart, and
  then nothing until the next heartbeat. They stayed on 434.75 MHz. The first heartbeat after the hub was back was
  acknowledged at once. [C]
- **Repeats**: after the hub upgrade, each change was sent up to three times, 0.6-1 s apart, even if the first one was
  acknowledged. [C] Before the upgrade only 434.75 MHz was recorded, so repeats elsewhere would have been missed.
- **Broadcast**: every 3.1 s for more than a minute on 434.00 MHz, while the LED of the sensor flashes rapidly, which is pairing
  mode. [C] It starts when the probes are bridged three times within 5 s. [P] Without a hub in pairing mode, one
  sensor left it after about 80 s and kept its hub. [C]
- **Pairing**: with the hub in pairing mode, it answers a broadcast on 434.00 MHz with type `67`, addressed to the sensor, within
  0.1 s. [C], two sensors. About 6 s later, one sensor sent its state on 434.75 MHz, and the hub acknowledged it. [C] Nothing
  else was heard on the five channels in between. So the ID of the hub in this answer may be all that a sensor
  needs. [L] How it learns the channel is unknown.
- **Heartbeat**: a sensor repeats its state without a change, in groups of up to three reports. Both MS400 did so every
  303 to 305 s. [C] `lastActiveTime` of published MS400s
  advanced by 304 s, or about 4 × 304 s. [P] Heartbeats are not skipped: in two recordings
  of about 40 minutes all 29 were received and acknowledged, and both sensors kept their rhythm over the hour in between. [C]
  Gaps in other recordings came with a weaker signal, so the receiver most likely missed those messages. [L] On
  434.75 MHz, where the hub answered at once, each heartbeat was a single report. [C]
- **After a change** the next heartbeat comes after either about 304 s or half of that, about 152 s. [C] This explains all cases: the
  sensor wakes every 152 s and sends a heartbeat at every second wake. A change is sent at once and restarts the 152 s, but the count
  of wakes goes on. So if it had woken once since the last heartbeat, the next one comes 152 s after the change. [L] There is one
  exception: after 26 minutes of being wet, a sensor became dry 122 s after a heartbeat, and the next one came after 153 s instead of 304 s.
- **While wet** a sensor goes on with its heartbeats, which then say wet. [C] The first came 213 s after the change,
  perhaps because the 152 s started only after about 60 s of beeping [G], the others every 302 to 306 s. So an alarm is not lost when
  the hub is off: in the test it reached the app with the first heartbeat after the hub was back, 19 minutes late. A sensor that
  has become dry by then would report only that. [L]
- When a heartbeat was repeated, the [level](#byte-0-the-battery) in the first report was usually 2 higher than in the repeats. An
  earlier version of this document took this for a heartbeat flag; later heartbeats disproved that. [C]
- **From the hub to the app**: the history of the Meross app shows a change 1 or 2 seconds after the report on the radio. [C]
  It lists only changes: no heartbeats, and a report that was sent twice appears once. An alarm that the hub did not acknowledge is
  missing there, and so is the acknowledged "dry" after it, as for the hub nothing had changed.

**Two ways of working.** [C] for what was seen, [G] for the explanation:

| | Reports on 434.75 MHz | Reports on 434.25 MHz |
| --- | --- | --- |
| When | before the hub upgrade; both sensors again after pairing | both sensors after the hub upgrade |
| Reports per change | one | up to three |
| Acknowledged | every change that was recorded | often not; some changes never reached the app |

So 434.75 MHz may be the working channel of this hub, and 434.25 MHz a fallback that sensors use after they lost
the hub, for example during its upgrade. An outage of 25 minutes did not cause it. [C] Pairing again brought both sensors back, and all of their five
reports since then were acknowledged at once. So the upgrade itself may have
changed something, or sensors normally find their way back by themselves. [G]

## 7. Application layer

What the hub offers on its local HTTP and MQTT API, as documented by the projects
[meross_lan](https://github.com/krahabb/meross_lan) and
[MerossIot](https://github.com/albertogeniola/MerossIot). [P] The radio payload has to carry this information in
some form, so it is a guide to what the unknown bytes may contain. How the two are related is mostly unknown.

| API | Content |
| --- | --- |
| `Appliance.System.All` | digest of the hub: `hubId`, channel fields, list of sub-devices with `id`, `status`, `lastActiveTime` |
| leak sensor | `latestWaterLeak` (0/1), `latestSampleTime`, `syncedTime`, `sample`: the last changes with their times |
| `Appliance.Hub.Battery` | `value`, apparently in % |
| MS100 | also `voltage`, about 2162-2624, probably mV |
| `Appliance.Hub.PairSubDev` | exists, content unknown |
| valves, timers | also commands: target temperature, mode, on/off |

| API value (MS400) | On the radio |
| --- | --- |
| `latestWaterLeak` | payload byte 1 [C] |
| times | not in the frame; probably added by the hub [L] |
| battery | probably payload byte 0, see [section 5](#byte-0-the-battery) [L] |
| buzzer setting | byte 18 of the acknowledgement, payload byte 6 of the report [C] |
| `hubId`, `id` | see [section 4](#4-addresses) |

## 8. Devices

Meross products with this radio, as far as known. "Use" is what the function requires; only the
MS400 was received.

| Model | Function | Type code | Evidence for 433/434 MHz | Use of the protocol |
| --- | --- | --- | --- | --- |
| MSH300, **MSH300HK** | hub | - | product data; MSH300HK **received** | receives, acknowledges, answers pairing [C] |
| MSH400, MSH400HK, MSH420HK, MSH430MA, MSH450, MSH450MA | hub | - | FCC (MSH24): 434 MHz | receives, acknowledges [L] |
| MSH450P | hub, also Bluetooth | - | product data | as above [G] |
| **MS400**, MS400H | leak | `1500` | FCC: 434 MHz; **received** | report on change [C], heartbeat [C] |
| MS405, MS405H | leak | `1510` | product data | probably as MS400 [G] |
| MS200, MS200H, MS200P, MS200PH | door, window | `1600` | FCC: 4 channels | report on change [L] |
| MS300, MS300H | motion | ? | named in the MS400 report | report on change [G] |
| MS100, MS100H | temperature, humidity | `1200` | named in the MS400 report | reports of values [L] |
| MS100F | temperature, humidity | `3900` | named in the MS400 report | on ±0.3 °C or ±5 %, else every 10 min [P] |
| MS130, MS130H | temperature, humidity, display | `1A00` | manual | reports; perhaps settings from the hub [G] |
| SSR01 | temperature, humidity | ? | FCC: 5 channels | reports of values [L] |
| GS559A, GS559AH | smoke | `2800` | named in the MS400 report | alarm; linked alarms, so probably also commands [G] |
| MA100, MA100H | smoke, probably | ? | named in the MS400 report | unknown |
| MA151, MA151H | smoke | `1800` | product data | alarm; linked alarms [G] |
| MTS100 | radiator valve | `0100` | product data | **two-way**: values and target temperature [L] |
| MTS150 | radiator valve | `0300` | product data | **two-way** [L] |
| MTS150P | radiator valve | `1300` | only from its hub | **two-way** [G] |
| MST100 | sprinkler timer | `1B00` | FCC: 4 channels | **two-way**: on/off [L] |
| MST200 | double sprinkler timer | `1B10` | product data | **two-way** [L] |

FCC reports give the range, not the protocol. That all of these share the frame of section 3 is likely for those with
the same radio module, and a guess for the others.

**Not this radio**: MS120, MS220, MS420, MS700 (Bluetooth), MTS155, MTS220B, MS605 (Thread), MS600 (Wi-Fi), and
all plugs, lamps and garage door openers with only Wi-Fi.

## 9. Similar protocols and other brands

**No match was found.** [C] for the places searched: the decoders of rtl_433, the firmware and apps of the Flipper
Zero, GitHub repository names, and public code for AMICCOM radios.

- The sync word `2D D4` is a common default of radio chips, and CRC-8 `07` is a standard checksum. Many unrelated devices
  use them, so they prove nothing. The rtl_433 decoder with the same bit rate, sync word and polynomial (ThermoPro
  TP86xB) has a different frame.
- The closest structure is **TI SimpliciTI**: length without itself and the checksum, then a 4-byte destination, a
  4-byte source and further header fields, also at 9600 bit/s in one product. It has another sync word, a CRC-16 and neither
  `33` nor the repeated length. So it is a similar design, but not the same protocol. [L]
- Published example code for AMICCOM radios uses another sync word. No SDK for the A9129 was found.

**Brands.** The FCC reports of the MS400 and MS200 name three brands for the same hardware: **Meross, Refoss and
Flysocks**. [P] The last two appear to belong to Meross. No Refoss or Flysocks sensor or hub for 433 MHz was found on sale. No
other maker's product that uses this protocol or pairs with a Meross hub was found. That does not rule one out:
a recording of a suspected device would settle it.

## 10. Writing a receiver

1. Receive 2-FSK at 9600 bit/s with about 100-160 kHz bandwidth. A CC1101 fits well.
2. Search for `2D D4` after alternating bits. Read L (19 to 62 is a sensible range), then L + 1 more bytes.
3. Check byte 1 = `33`, byte 16 = L, and the CRC.
4. With one radio, go through all channels in less than the 14.6 ms preamble of a sensor. The
   preamble of the hub is only 8.3 ms, so wait on 434.75 MHz for about 150 ms after a report.
5. Expect repeats, and use the change of state rather than the number of frames.
6. Treat unknown types and payload lengths as unknown. Do not apply the meaning of MS400 bytes to other models.

## 11. Open questions

| Question | What would help |
| --- | --- |
| Payload byte 0: is it the battery, in which unit? | the percentage in the app and the level at the same time, best with a new battery |
| Payload bytes 2-6: type, version? | frames of other models and more MS400s |
| Is the payload scrambled, and how? | a frame whose values are known, best a temperature |
| Channel numbers 1, 2, 7 in MHz; who chooses the channel? | `workChl` of a hub whose radio was recorded |
| Is 434.25 MHz a fallback, and when does a sensor change to it or back? | recording all channels during an upgrade of the hub |
| Pairing: how does a sensor learn the channel, and is any key used? | pairing with a hub that has another `workChl` |
| Meaning of `33`, the six zeros and the other bits of byte 18 | frames of other models, or with a repeater, if one exists |
| Two-way devices: does a sleeping valve get its commands in the acknowledgement, like the buzzer setting? | recording a valve or sprinkler timer |
| Do MSH400 and MSH450 behave like the MSH300HK? | recordings with them |
| Firmware updates of sensors | recording during one |
| Do other models or brands use this frame? | any recording |

**Security.** No counter or random number was seen that changes with each message, so a recorded message might be accepted
again. [G] This was not tried.

## 12. Sources

- FCC reports and photos: [MS400](https://fccid.io/2AMUU-MS400), [MS200](https://fccid.io/2AMUU-MS200),
  [MSH24](https://fccid.io/2AMUU-MSH24) (covers MSH400 to MSH450), [SSR01](https://fccid.io/2AMUU-SSR01),
  [MST100](https://fccid.io/2AMUU-MST100)
- [meross_lan](https://github.com/krahabb/meross_lan): hub API, type codes, traces with `hubId` and channels;
  issues [332](https://github.com/krahabb/meross_lan/issues/332) and
  [773](https://github.com/krahabb/meross_lan/issues/773) for the MS400
- [MerossIot](https://github.com/albertogeniola/MerossIot): cloud and local API
- [Teardown of the MS200H](https://smarthomescene.com/reviews/meross-door-and-window-sensor-ms200h-review-and-home-assistant-integration/)
- [Reporting of the MS100F](https://tech.scargill.net/meross-ms100f-temperature-humidity-sensor/), quoting Meross support
- [Pairing of the MS400](https://hometechhacker.com/meross-ms400-smart-leak-sensor-review/)
- Product data: [Meross shop](https://shop.meross.com), [MSH300 manual](https://manuals.plus/Meross/msh300-smart-wi-fi-hub-manual)
- [rtl_433](https://github.com/merbanan/rtl_433), [SimpliciTI](https://github.com/x893/SimpliciTI),
  [A7129 example](https://github.com/ryanchao2012/sub1g-a7129), for comparison

## 13. Test frames

Real frames with invented IDs and a new checksum, starting after the sync word.
Hub `E9000001`, sensor `10200001`.

```text
wet        19 33 e9 00 00 01 10 20 00 01 00 00 00 00 00 00 19 64 0f d6 d4 79 82 ad 7d ae 11
dry        19 33 e9 00 00 01 10 20 00 01 00 00 00 00 00 00 19 64 0f d6 d5 79 82 ad 7d ae 38
ack        13 33 10 20 00 01 e9 00 00 01 00 00 00 00 00 00 13 65 0f cd 2d
broadcast  15 33 ff ff ff ff 10 20 00 01 00 00 00 00 00 00 15 66 0f cd d7 7d 93
ack, off   13 33 10 20 00 01 e9 00 00 01 00 00 00 00 00 00 13 65 0e cd 38   (buzzer off)
paired     13 33 10 20 00 01 e9 00 00 01 00 00 00 00 00 00 13 67 0d cc d6
```
