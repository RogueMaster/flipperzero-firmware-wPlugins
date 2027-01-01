# The Netatmo radio protocol

What is known about the sub-GHz radio link between Netatmo base stations and their modules,
for anyone who wants to write a receiver or to investigate further. It is unofficial, and
there is no public documentation by Netatmo. The protocol has no public name: Netatmo only speaks of
"long-range radio" and says that it developed the protocol itself. [P]

This document was created as part of the [Flipatmo app for Flipper Zero](../README.md) and is
still a **work in progress**: parts may be incomplete or turn out to be wrong.

Each statement has a mark for how sure it is:

- **[C]** certain: measured or decoded many times, or compared with Netatmo's own values
- **[L]** likely: several facts agree
- **[G]** guess: a single hint
- **[P]** published by others, not checked here (see [Sources](#12-sources))

Most of it comes from one weather station (base hardware v5, firmware 300; one outdoor and two
indoor modules with firmware 53; Europe, bought in 2022), recorded with a Flipper Zero in December
2026. Heating systems nearby and published frames of other stations were compared with it.
IDs in the examples are invented.

Contents: [1 Overview](#1-overview) · [2 Radio](#2-radio-layer) · [3 Frame](#3-frame) ·
[4 Addresses](#4-addresses) · [5 Timing](#5-timing) · [6 Weather](#6-weather-frames) ·
[7 Heating](#7-heating-frames) · [8 Values](#8-from-raw-values-to-readings) ·
[9 Receiver](#9-writing-a-receiver) · [10 Related products](#10-related-products) ·
[11 Open questions](#11-open-questions) · [12 Sources](#12-sources) · [13 Test frames](#13-test-frames)

## 1. Overview

- The base sends a short **poll** at a fixed interval. Every module answers in its own **time
  slot**, either with a short **status** or with a **data** frame. [C]
- Modules decide by themselves when to send data. The poll only gives the rhythm. [L]
- No encryption, only a checksum. [C]
- Weather stations and heating systems share radio, frame, addresses and slots, but use
  another cycle length and other data. [C] for the frame, [L] for the slots

## 2. Radio layer

| Property | Value | |
| --- | --- | --- |
| Modulation | 2-FSK (GFSK in the FCC reports), bits sent directly (NRZ), highest bit first, no whitening | [C] |
| Frequency, Europe | best reception at 868.99 MHz [C], so probably 869.0; often given as 868.95 | [L] |
| Transmit power, Europe | 16 mW | [P] |
| Frequency, US | 916.0 MHz; second channel for pairing, see below | [P] |
| Deviation | about ±50 kHz works well; others measured ±38 and ±50 kHz | [C] / [P] |
| Bit rate | about 100 kbit/s, see below | [C] |
| Preamble | alternating bits, probably 4 bytes `AA` | [L] |
| Sync word | 16 bits, differs between stations | [C] |

**Chip.** Teardowns of 2016 name a TI CC110L in both the base and the outdoor module, with an
STM32L in the module and an STM32F103 in the base. [P] The frame below is what this chip family
does by itself: preamble, 16-bit sync word, length byte, CRC-16. A CC1101 fits well as a receiver.
So a correct CRC alone does not prove that a frame is from Netatmo. The addresses, slots and data are what makes the protocol.

**Bit rate.** Sources give 97.6, 100 and 117.6 kbit/s. With a CC1101, 100.8 kbit/s was best:
at 100.4 it lost, and at 101.4 it gained a bit in the long runs of zeros in data frames. Short
frames also survive a wrong rate, so check the setting with data frames. The spectrum in the FCC report of
the wind gauge has lines 50 kHz apart, which is what alternating bits at 100 kbit/s give. So the nominal rate
is 100 kbit/s. [L]

**Sync word.** Known values: `E712`, `8E4B`, `8C6E` [P] and one more here. All devices of a
station use the same one. [C] How it is chosen is unknown: a CRC-16 of the station byte (section 4)
was ruled out for every polynomial. A receiver can accept any sync word and rely on
the checksum.

**US channels and batteries** from the FCC test reports: [P]

| Device | Year | Channels, MHz | Supply |
| --- | --- | --- | --- |
| Base and outdoor module NWS01 | 2012 | 916.0 | outdoor: 4 AAA |
| Base and outdoor module NWS02 | 2013 | 916.0, 916.9 | outdoor: 3 V |
| Rain gauge NWS02RG | 2014 | 916.0, 922.0 | 3 V |
| Wind gauge NWA01 | 2015 | 916.0, 922.0 | 6 V |
| Thermostat THM01, its gateway TPG01 | 2015 | 916.0 (gateway also 916.8) | 3 AAA |
| Base and outdoor module NWS03 | 2016 | 916.0, 916.8 | outdoor: 3 V |
| Thermostats THM02, OTM02, their gateways | 2020 | 916.0, 916.8 | 4.5 V |

- The NWS03 reports call 916.0 MHz "Operating" and **916.8 MHz "Pairing"**. The second channel of the other devices
  probably has the same use. [L]
- The signal is 170 to 240 kHz wide (20 dB), so a receive filter of about 270 kHz fits.

**Channels in Europe.** There is no public database of test reports as in the US, but Netatmo publishes its EU
declarations of conformity (EN 300 220-1 and -2). All give 16 mW: [P]

| Device | Range, MHz |
| --- | --- |
| Thermostat NTH01, valve NRV01 | 868.9-869.1 and 869.7-869.9 |
| Weather station NWS03, outdoor module NWS01OUT, wind gauge NWA01 | 868.9-869.9 |

- The first range fits the measured 868.99 MHz: the channel is probably 869.0 MHz. [L]
- The middle of the second one, 869.8 MHz, is 0.8 MHz higher, like 916.8 and 916.0 MHz in the US. So it is probably the
  channel for pairing. [G]

## 3. Frame

```
AA AA AA AA | sync (2) | LEN (1) | body (LEN bytes) | CRC (2)
```

- `LEN` counts the body only. [C]
- **CRC-16**: polynomial `0x8005`, start `0xFFFF`, not reflected, no final XOR, over `LEN` and body,
  high byte first. Over the whole frame including the CRC the result is 0. [C]
- **Offsets in this document count from `LEN` = byte 0.**
- Numbers are little-endian, except for the CRC and the ID as written here. [C]

| LEN | From | Content | |
| --- | --- | --- | --- |
| `06` | module | status | [C] |
| 4 + 2n | base | poll for n modules, e.g. `08`, `0A` | [C] |
| `19` | outdoor, indoor | temperature, humidity | [C] |
| `1E` | indoor | the same and CO2 | [C] |
| `24` | indoor | the same as `19` and constants, rare | [C] |
| `29` | indoor | the same as `1E` and constants | [C] |
| `17` | rain gauge | battery and a count | [C] length, [L] device |
| `31` | wind gauge | wind and constants | [P] |
| `36`, `38`, `3B`, `3C` | radiator valves | blocks, see section 7 | [C] length, [L] device |
| `39` | thermostat | the same | [C] length, [L] device |
| 4 + 2n + data | heating base | poll with data, e.g. `17`, `1B`, `3A` | [C] |

Polls can have the length of a module frame, such as `06` with a single module, so look at the ID as well.

## 4. Addresses

The four ID bytes follow `LEN` and look like this in every station seen so far (eight weather
stations and eight heating systems): [C] for the pattern, [L] for the meaning

| Device | Byte 1 | Byte 2 | Byte 3 | Byte 4 |
| --- | --- | --- | --- | --- |
| Base | `00` | station | `90` | `7E` |
| Module | `01` | station | `91` | module number, from `02` |

- Module numbers are not always without gaps: one station has 02, 03, 04, 05 and 07. [P]
- The number does not tell the type: 03 was an indoor module, a wind gauge and probably a
  rain gauge in different stations. In the known sets 02 is the outdoor module. [C]
- **The ID is not the serial number** in Netatmo's app (`h…` outdoor, `i…` indoor), nor
  related to it or to the base's MAC address in any simple way (sums, XOR, common CRCs). [C] The base
  probably assigns the ID at pairing, so it might change after pairing again. [G]
- Only the station byte differs, so two stations can have the same IDs. The sync word helps
  to tell them apart.

### Pairing

No frame of the pairing is known, neither published nor recorded here.

- **Frequency, US:** 916.8 MHz in the reports of the NWS03. The first generation (2012) only lists 916.0 MHz, so it
  probably paired on the normal channel. [P] for the frequencies, [G] for the first generation
- **Frequency, Europe:** probably 869.8 MHz, see [section 2](#2-radio-layer). [G]
- **Steps:** started in Netatmo's app. The batteries go into the module only when the app asks for them, with the
  module near the base. To replace a module, the old one has to stay without batteries. [P] So the module
  probably calls when it gets power, and the base only listens for it after the start in the app. [G]
- **Radio and frame:** probably as in normal use, as the same chip handles sync word, length and checksum. [G]
- **Sync word:** a new module cannot know the one of the station, so pairing probably starts with a common one, and
  the module then receives sync word, ID and slot. [G]
- **Unknown:** the messages, whether they are encrypted, and whether the second channel is also used
  after a change of batteries or a restart of the base.

To record it, accept any sync word and listen at 869.8 MHz (US: 916.8), then once more on the normal channel.
Pairing a module again might change its ID.

## 5. Timing

### Cycle and slots

Weather station, measured over 40 minutes with 1 ms resolution: [C]

| Event | Time in the cycle |
| --- | --- |
| Poll of the base | 0 |
| Module 02 | 697 ms |
| Module 03 | 738 ms |
| Module 04 | 781 ms |
| Next poll | **6408.7 ms** |

- Times are the ends of frames as received. A slot is about 42 ms; data frames end about 3 ms later.
- 378 of 380 polls were heard, all within 1.4 ms of the regular time. Modules were as precise.
- rtl_433 users measured 6.41 s and 42 ms at another station. [P]
- The FCC report of the first base (2012) shows a transmission every 6.408 s (read from a plot, about ±0.02 s), so the
  cycle is the same since the first generation and in the US. [P] It lasted 2.4 ms there, about twice as long
  as a poll here; the reason is unknown.
- Every module sends in every cycle. In its data cycle, the data frame replaces the status.
- **Heating:** the cycle is about 10.76 s: 10.757 s in two systems, 10.760 s in a third. [C] Devices answer in the
  order of their numbers, module 02 about 0.7 s after the poll, as here (CSV times with 1 s resolution). [L]

### Data frames of the weather modules

- **Temperature and humidity:** every 8th cycle, 51.3 s. Each module has its own position among
  the eight, which rarely changes. [C]
- **CO2:** a pattern of 128 cycles, 13 min 40 s, with CO2 in cycles 0, 48 and 96. The gaps are 48, 48
  and 32 cycles: 5:08, 5:08 and 3:25 minutes. Nearly all of about 480 gaps in five days fit. [C]
- **Constants** (block `11`): once in 128 cycles, with the CO2 after the short gap, so `LEN` is `29`.
  Seen 4 times in the 40 minutes. [L] `24` is probably the same frame when CO2 is missing. [G]
- **Wind gauge:** data every 6 s, so in every cycle. [P] Two gaps heard here were 9 and 54 cycles, which
  fits. **Rain gauge:** every second cycle: all 12 gaps heard from three gauges were even, from 4 to 396 cycles. [C]
- **Heating:** the devices send data in every cycle. Valves send their blocks in turn: all of them take three cycles. [C]

### Is data requested?

No sign of it. [L]

- The poll does not differ before data frames.
- The outdoor module sent data on time in 5 cycles in which it reported not having heard the base.
- No other transmission at a fixed time in the cycle was found, so no visible confirmation.
- After 4 data frames that the base probably missed, there was no repeat, only the next regular one.

What modules do while the base is off was not tested.

## 6. Weather frames

### Poll of the base

```
LEN | 00 station 90 7E | number, value | number, value | ... | CRC
```

One pair for each paired module. Most bases seen so far, for weather and heating, only send two values:

- `AA`: the base heard the module. [L] It is not a level: it stayed the same for modules whose own link was
  between -66 and -104 dB.
- `88`: the base did not hear it, as in byte 6 below. [L] Only the outdoor module had it, 33 times. 27 of them came
  within 6 minutes, when the link of that module fell from about -88 to -97 dB; in the same minutes it often missed the
  poll as well.
- Other values are how the base hears the module: signed, dB, like the link in byte 6 below. [L] One weather base sends them for
  all its modules, for example `AE B4 B3 AE AE` = -82, -76, -77, -82 and -82 dB, and they moved by 1 dB between polls. The last two
  modules reported -80 to -76 and -84 to -82 dB for the other direction. One poll of a
  heating base had `BF BB B0` = -65, -69 and -80 dB, while these modules reported -61, -68 and -80 dB for the other
  direction. `B0` and `B1` in rtl_433's sample would be -80 and -79 dB. `88` = -120 fits as well.

### Status and data of modules

| Byte | Content | |
| --- | --- | --- |
| 0 | `LEN` | [C] |
| 1-4 | ID | [C] |
| 5 | `7D` in all frames, heating too; only `00` in the published wind frame | meaning unknown |
| 6 | how the module hears the base: signed, dB; `88` = -120 = not heard | [L] |
| | *a status frame ends here* | |
| 7-8 | battery, mV | [C] |
| 9-16 | zeros | unknown |
| 17 | firmware version; `35` = 53, as in Netatmo's app | [C] |
| 18-20 | zeros | unknown |
| 21 | `00`, the block type of temperature | [L] |
| 22-23 | temperature, signed, 0.1 °C | [C] |
| 24 | `01`, probably the block type of humidity | [L] |
| 25 | humidity, % | [C] |
| 26 | `0E`: CO2 follows (`1E`, `29`); or `11`: constants (`24`) | [C] |
| 27-30 | raw CO2, 32 bits | [C] |
| 31 | `11`: constants follow (`29`) | [C] |
| 32-41 | constants, 10 bytes | unknown |

**Blocks.** From byte 21 the frame looks like a list of blocks: a type byte and data of a
length that is fixed for each type. The rain gauge has the same first 21 bytes and then another type. [L]

| Type | Bytes | Content |
| --- | --- | --- |
| `00` | 2 | temperature |
| `01` | 1 | humidity |
| `02` | 8 | wind |
| `04` | 2 | count of the rain gauge |
| `0E` | 4 | raw CO2 |
| `11` | 10 indoor, 16 wind gauge | constants of the module |

**Constants of indoor modules.** Read as 32, 32 and 16 bits, two modules had about 164000 and 171000,
twice about 18.17 million (3000 apart), and 10051 and 10040. They never change and are not the serial number. The first is about as
large as raw CO2 values and the third close to 10000, so perhaps they are calibration data of the CO2
sensor. [G] But the first is not simply the offset of the raw value: the module where it is 7000 higher has a raw value about 10000
lower at the same CO2. [C] The outdoor module never sends them.

**Outdoor or indoor?** The frame does not say. Two cells or four can be told apart by the voltage (limit
here: 3.5 V). Only the first outdoor module (2012) has four cells. CO2 or constants mean indoor.

### Wind gauge, `31` [P]

Speed and direction were checked with a real gauge: 2.9, 4.9 and 8.9 km/h from 216, 224 and 242° within 7 minutes, while Netatmo's app
showed 5 km/h from 214°. [C]

| Byte | Content |
| --- | --- |
| 7-8, 17 | battery (four cells), firmware |
| 24 | `02`, block type of wind [L] |
| 25-26, 27-28 | two components along 315°, signed, 0.1 km/h |
| 29-30, 31-32 | two components along 45°, the same |
| 33 | `11`: constants [L] |
| 34-49 | four 32-bit numbers, 2760590, 2760590, 2731623 and 2731972 in the only sample |

```
a = b25 + b27,  b = b29 + b31        (signed 16-bit numbers)
speed     = sqrt(a² + b²) * 0.05 km/h
direction = atan2(b, a) + 315°, modulo 360°
```

How gusts are sent is not known. Perhaps one number of each pair is the average and the other the gust. [G]

### Rain gauge, `17`

From 16 frames of three gauges heard here, one of them confirmed with Netatmo's app, and the published ones of
another gauge. [C]

| Byte | Content | |
| --- | --- | --- |
| 0-6 | as in other weather frames | [C] |
| 7-8 | battery, mV: 2313 to 3389, so two cells | [C] |
| 9-16, 18-20 | zeros | unknown |
| 17 | firmware version: 14 in all four | [L] |
| 21 | `04`, block type | [L] |
| 22-23 | a count: 0, 186, 290 and 297 seen | unknown |

- **It is not a running total.** One gauge had 186 for 9 minutes, and 0 two and a half days later, with the same batteries. [C]
  Another one also had 0, while Netatmo showed no rain for both.
- It is not simply the number of tips of about 0.1 mm either: 186 would be 19 mm, but the public map showed 1.2 mm then. [L]
- It is not the rain of the last hour: one gauge had 290 while Netatmo showed 0 mm. [P]
- So it probably has to do with recent rain and goes back to 0 after a dry time. [L] Perhaps the last shower in a finer unit, or the
  time between the last two tips. [G]
- The published frames seem to have the length `1F`, but in them a single 0 between two 1s was received as 1. With that
  undone, one of them passes the checksum. [C]

## 7. Heating frames

From eight systems heard by chance, so the devices themselves are not confirmed: 392 frames of 21 radiator valves in
five systems and 159 frames of five other devices, probably thermostats. All fit this structure to the last byte. [C]

| Byte | Content |
| --- | --- |
| 0-6 | as in weather frames, also `7D` and link |
| 7-8 | `FF 00`; weather modules have the battery here |
| 9- | blocks: type, **length**, data |

Unlike in weather frames, each block has a length byte. The clock is the easiest way to recognise them.

| Block | Length | From | Content |
| --- | --- | --- | --- |
| `0D` | 8 | all, always | clock [C] |
| `0E` | 19 | valve, always | temperatures, demand [L] |
| `29` | 13 | valve | motor [L] |
| `30` | 6 | valve | battery [L] |
| `20` | 7 | valve | `04 66 00 xx xx xx 00`, unknown |
| `1F` | 10 | valve | page 1 to 3, see below |
| `0E` | 16 | thermostat, always | see below |
| `1F` | 9 | thermostat | constant, perhaps an identifier [G] |
| `22` | 8 | thermostat | bytes 3-4: 3528 to 4487, battery in mV [L]; 5-6: 19 to 31, not related to the battery; 7: 0, but 100 in one that was heating; the rest nearly constant |

A valve sends `29` in one frame, then two frames with `30`, `20` and `1F` in changing pairs. [C]

**Clock `0D`:** bytes 0-3 Unix time (UTC), 4 second, 5 minute, 6 hour in local time, 7 weekday (0 = Sunday). [C]
It is right within about 13 seconds, except in one thermostat: 46 days behind, in its only frame. The number from its base was 0. Perhaps
that base had no internet connection. [G]

### Radiator valves

Offsets within the data. Main values, `0E`:

| Byte | Content |
| --- | --- |
| 0 | `03` |
| 5-6 | 142 to 260, fixed for each valve: unknown |
| 7-8 | room temperature as the valve sees it, 0.01 °C [L] |
| 9-10 | target temperature, 0.1 °C [L] |
| 11-12 | temperature at the valve, 0.1 °C: up to 4 °C more near a hot radiator [L] |
| 13 | heating demand in %: 0, 40, 85, 88 and 100 seen: 100 with the room 0.2 to 0.5 °C below its target, 40 also with the room at its target [L] |
| 14 | `10` or `00`, a state of the system: unknown. It can change and return within minutes, in each valve at another time, once right after the command `27` of the base, see below. Not simply "boiler on": with a demand of 100, one system had `10` and another `00`. Bit `08` of byte 3 in block `20` is its opposite: `10` with `10`, and `18`, `1C` or `08` with `00`; it can change a few frames earlier or later [L] |
| 15-16 | number from the base, the same for all valves, see the poll below |
| 17-18 | temperature of the room, 0.01 °C [L]: the average of two valves in the same room [C] |

**Motor `29`:** bytes 1-2 and 3-4 are the open and the closed end, 809 to 1543 apart. They
stay the same for days, but one valve had new ones after two days, so it probably measures them again now and then. [L] Bytes 5-6 are the position between them, equal to 3-4 when closed. A valve that was closed
without demand was 20 to 22 % open with a demand of 40, and so were four others. A demand of 88 went with 60 %, and 100 with
fully open. [L] Bytes 7-8 are the opening in 0.1 %: 200, 225 and 1000 where the position gives 20.0,
22.5 and 100.0 %. [C] One valve, 4.5 % open without demand, always had `00 D0` there: unknown. Bytes 9-12 only changed together with the ends: unknown.

**Battery `30`:** bytes 1-2 (2869 to 3459) and 3-4 (1835 to 2576) are probably the voltage of two cells in mV, idle and
with the motor running. Byte 5 grows with the difference, like an internal resistance. [L]

**Pages `1F`:** `01`, page number, four bytes equal in the whole system, four bytes of the page. The last ones differ
per valve on page 1 and are zero on page 3. On page 2 they are equal in all valves of one system, but not in two others. Checksums of settings or the schedule? [G]

### Thermostat

The main values, `0E` with 16 bytes, are a list of type and value without lengths, as in weather frames: [L]

```
00 82 00 | 12 82 00 | 15 00 | 14 00 00 00 00 | 16 51 00     room 13.0, target 13.0, demand 0
00 CC 00 | 12 D2 00 | 15 64 | 14 00 00 00 00 | 16 00 00     room 20.4, target 21.0, demand 100
```

| Type | Bytes | Content |
| --- | --- | --- |
| `00` | 2 | room temperature, 0.1 °C, the same type as in weather frames [C] |
| `12` | 2 | target temperature, 0.1 °C [L] |
| `15` | 1 | demand for heat, % [L] |
| `14` | 4 | zeros, unknown |
| `16` | 2 | the number from the base, as in bytes 15-16 of the valves [C] |

- One thermostat rose from 20.3 to 20.4 with a target of 20.5 and a demand of 100. Another one had 22.5 with a target of 22.0 and no demand.
- In two devices without demand, room and target were exactly equal, in one of them for 3.5 hours. Why is unknown.
- It has none of the motor blocks, and 3.53 to 4.49 V suits the three cells of a thermostat better than the two of a valve.

### Poll with data

After the usual pairs, a heating base can send data to its devices:

```
.. | 02 AA | 03 88 | 04 AA | 06 AA | 25 | 09 01 03 | 1B 02 9E 07 | 09 01 04 | 1B 02 9E 07
.. | 02 AA | 20 04 51 00 00 00 | 09 67 00 00 00 22 09 00 00 00 FF
```

- After `25`, each `09 01 number` names a module, followed by a block for it: type, length, value. [C]
- `1B` is the room temperature in 0.01 °C, which the valve then has in bytes 17-18. [C]
- `15` is the number that the valves then have in bytes 15-16. [C] Its meaning is unknown.
  Seen: 61 to 181, and 0 in one system. It was the same in two systems and different in others at the same time. It stays the same for an hour or
  more and then jumps, on one day 101, 123, 145, 113, and 93 and 105 the next morning. So it is no counter. It is not the outdoor temperature in 0.1 °C or its
  forecast: it was 3.8 to 7.4 °C above the real one, on a day without sun. It did not follow the demand of the valves,
  the wind or the air pressure either.
- All ten values of this number except 0 are odd: 61, 81, 87, 93, 101, 105, 113, 123, 145 and 181. So its lowest bit is probably a flag, and the
  value is the rest: 30 to 90. [L] 40 came from four separate systems, like a default setting. That would fit the temperature of the
  heating water in °C, but nothing confirms it. [G]
- `27` was sent once to all valves, but not to the thermostat, each time with the value `24 00` = 36. In the next frames of
  the valves byte 14 of `0E` went from `10` to `00`, and a valve that was still closed with a demand of 100 was open within a
  minute. [L] The meaning is unknown.
- A poll probably has data for five modules at most. The others follow in the next cycle, in a poll that lists only
  the first three modules. Seen twice in a system with nine. [L]
- The second form was seen once: probably block `20` with the same number, 81. [L] The rest is unknown.
- The first type byte (`20`, `25`) is far above any module number seen (up to `0C`), which shows where the list ends.

## 8. From raw values to readings

- **Battery:** Netatmo's app matched 4.2 V = 0 % and 6.0 V = 100 %, linear, for four cells, and half of it for two.
  [L] Older decoders showed twice the outdoor voltage by mistake.
- **CO2:** the raw value falls when CO2 rises, and each module has another offset. With one known pair:

  ```
  ppm = (known_ppm + 2000) * exp(-0.0000451 * (raw - known_raw)) - 2000
  ```

  Found by fitting. Typically 25 to 45 ppm off Netatmo's values between 500 and 1900 ppm. The base probably does
  the real calculation, with calibration it keeps for each module. [L]
- **Link levels:** Home Assistant uses -90, -76 and -60 dB as limits for low, medium, high and full. [P]
- **Not sent by modules:** pressure and noise, which the base measures itself. The base's own readings do not appear
  on the radio. [C]

## 9. Writing a receiver

1. Tune to 868.99 MHz, 2-FSK, ±50 kHz, 100.8 kbit/s, filter about 270 kHz.
2. Do not wait for a certain sync word. Look at every bit position for 12 to 16 preamble bits, any 16 bits,
   and a plausible `LEN`, then check the CRC. Known lengths first.
3. Once a station's sync word is known, accept it also with less preamble and other lengths.
4. A 16-bit CRC lets noise pass now and then. Ignore impossible values, and new IDs until heard twice.
5. Data frames have long runs of zeros, where receivers lose a bit. If the CRC fails, insert a single zero into
   each long run and test again.
6. Keep automatic frequency correction off, as these runs pull it away.
7. Beware of shifted copies. A receiver that accepts any sync word can start a frame some bits too early or too late. The
   length is then wrong and noise follows the real frame, but about one in 65536 passes the CRC. Five "unknown devices" here
   were such copies of known ones. [C] Signs of one bit too late: length `0C` or `14` (twice `06` and `0A`), and `FB` where `7D`
   should be. Shift the frame by one to seven bits and test the CRC again before looking for a new device.
8. With the cycle known, a receiver can sleep between the slots, and longer gaps can be recognised as lost frames.

CC1101 registers that work are in [`app_radio.c`](../app_radio.c), the decoder in
[`netatmo_protocol.c`](../netatmo_protocol.c). The latter has no Flipper code and also runs on a PC.

rtl_433 has a decoder as well (`netatmo_thw.c`). To see the bits of unknown frames with it:

```bash
rtl_433 -f 868.95M -s 1024k -R 0 -X 'n=netatmo,m=FSK_PCM,s=10,l=10,r=800,preamble=aaaa'
```

(From the example in rtl_433, with 10 µs for 100 kbit/s; not tried here.)

## 10. Related products

Products that may use the same or a similar radio. None was recorded knowingly:

| Product | Radio in Europe | |
| --- | --- | --- |
| Netatmo door and window sensors DTG01, see below | 868.9-869.1 and 869.7-869.9 MHz, 16 mW, as the thermostat | [P] |
| Netatmo indoor camera NSC01, which receives those sensors | 868.7-869.2 MHz, 16 mW; older manuals 869.3-869.5 | [P] |
| Netatmo outdoor camera NOC01 | older manuals 869.3-869.5 MHz, 16 mW; the current declaration only Wi-Fi. Use unknown | [P] |
| Bubendorff shutters with the iDiamant gateway | 868.95 MHz, 16 mW; perhaps Bubendorff's own protocol | [P] |
| Velux Active: climate sensor NXS01, departure switch NXD01 | 863-870 MHz, 15 mW, besides io-homecontrol for the windows | [P] |
| Vaillant vSMART, Saunier Duval and Bulex MiGo | 868 MHz, 10 mW; users call them rebranded Netatmo thermostats | [P] |

**Door and window sensors** are the closest relatives, but no frame of one is known:

- They send to Netatmo's indoor camera, up to 12 per camera. A teardown found a CC110L in the camera for this. [P]
- **Channel in Europe:** the current declarations of sensor and camera both include 869.0 MHz, the channel of the weather
  station. But the older camera manuals give 869.4 MHz, and in the US sensors and cameras use 916.4 MHz where the
  weather station uses 916.0. [P] So they may be 0.4 MHz higher, or were at first. A receiver at 869.0 MHz with a
  filter of 270 kHz would then miss them: hearing none proves nothing. [L]
- US channels 916.4 and 922.4 MHz, as both cameras; GFSK, with lines 50 kHz apart in the spectrum, so the same 100 kbit/s. [L]
- Two AAA cells for up to 2 years. They report opening, movement and vibration. Bluetooth is only for the setup. [P]
- Netatmo's servers know battery, firmware (58 in one sample) and signal level of a sensor. In that sample it was last seen 22
  hours after its last activity, so it also reports without an event. [P] How often is unknown.
- Likely signs of one: `7D` and a link level as in other frames, about 2300 to 3200 mV in bytes 7-8, few changing
  bytes, and extra frames when a door moves. [G]

**Other security products use only 2.4 GHz**, so a receiver for this protocol cannot hear them: [P]

| Product | Radio |
| --- | --- |
| Smoke alarm NSD01, carbon monoxide alarm NCO01 | Wi-Fi and Bluetooth |
| Indoor siren NIS01 | Bluetooth |
| Video doorbell NDB01 | Wi-Fi and Bluetooth |
| Alarm sensor NAS01 (2022) | Bluetooth and IEEE 802.15.4 |

**Not the same:** wireless M-Bus of utility meters has nearly the same radio settings (868.95 MHz, 100 kbit/s, ±50 kHz),
but another coding and checksum. Legrand and Intuis products "with Netatmo" use 2.4 GHz.

## 11. Open questions

The most useful ones first:

| Question | What would help |
| --- | --- |
| **Wind gusts:** which bytes, or are they only worked out by the base? ([wind gauge](#wind-gauge-31-p)) | raw frames in changing wind, together with speed and gust in Netatmo's app |
| **Rain:** what is the count, and when does it go back to 0? ([rain gauge](#rain-gauge-17)) | frames during and after rain, together with the rain per hour and day in Netatmo's app |
| **Door and window sensors:** do they use this protocol, and on which channel? Does the indoor camera poll them like a base? ([related products](#10-related-products)) | recording near a known sensor and its camera while it is opened, at 869.0, 869.4 and 869.8 MHz (US: 916.0, 916.4 and 922.4) |
| **Valves and thermostats:** are room, target, demand and opening read correctly? ([heating](#7-heating-frames)) | frames of a known device, together with Netatmo's app, while its target changes and while it heats |
| **Number `15`** of a heating base: the temperature of the heating water? ([poll with data](#poll-with-data)) | recording for a day, or the boiler settings in Netatmo's app of such a system |
| **State of a valve**, byte 14: what is it, and does command `27` change it? ([valves](#radiator-valves)) | polls and valve frames from before and after the command, also with another value than 36 |
| **CO2 without calibration:** can it be calculated from the constants of an indoor module? ([constants](#status-and-data-of-modules)) | constants of more modules, each with raw CO2 and the value in Netatmo's app at the same time |
| **Pairing:** which frames, and is it at 869.8 MHz in Europe? ([pairing](#pairing)) | recording there while adding a module, changing its batteries or restarting the base |
| **Sync word and station byte:** random, or made from the MAC address? Do they change after pairing again? ([addresses](#4-addresses)) | both for more stations with known MAC address, and before and after pairing |
| **`AA` in a poll:** why do some bases send it, and others a level in dB? ([poll](#poll-of-the-base)) | polls of more bases with known age and firmware |
| **Status bytes:** when is byte 5 not `7D`, and are the bytes that were always 0 ever used? ([status and data](#status-and-data-of-modules)) | frames of other models and firmware versions, and of a module with low batteries |
| **Without a base:** do modules still send, and how do they find it again? ([timing](#is-data-requested)) | recording while the base is unplugged and after it is back |
| **US:** is everything the same there? | any recording of a US station |
| **Other related products:** does any of them use this protocol? ([related products](#10-related-products)) | recording near a known one |

## 12. Sources

- Own recordings, compared with Netatmo's app and data exports.
- rtl_433: [decoder](https://github.com/merbanan/rtl_433/blob/master/src/devices/netatmo_thw.c),
  [pull request 3396](https://github.com/merbanan/rtl_433/pull/3396) (first version, wind),
  [issue 3649](https://github.com/merbanan/rtl_433/issues/3649) (other sync words, slots, rain gauge).
- Teardowns by Fictiv: [outdoor module](https://www.fictiv.com/teardowns/netatmo-weather-station-teardown-part-1-outdoor-module),
  [base](https://www.fictiv.com/teardowns/netatmo-weather-station-teardown-part-2-indoor-module).
- EU declarations of conformity: [weather station](https://www.netatmo.com/document/191db7a3-c444-4e54-b9be-d0b765a20306.pdf),
  [outdoor module](https://static.netatmo.com/declaration/reg_statements/nim_reg_statements.pdf),
  [wind gauge](https://static.netatmo.com/declaration/reg_statements/nwa_reg_statements.pdf),
  [thermostat](https://www.netatmo.com/declaration/nth),
  [valve](https://netatmostatic.blob.core.windows.net/static/declaration/reg_statements/nvp_reg_statement.pdf)
- FCC test reports: base [2012](https://fccid.io/N3A-NWS01IN/Test-Report/DXX-Report-1733778) (cycle on page 18),
  [2013](https://fccid.io/N3A-NWS02IN/Test-Report/Test-Report-1932384),
  [2016](https://fccid.io/N3A-NWS03IN/Test-Report/Test-Report-3148408); outdoor module
  [2012](https://fccid.io/N3A-NWS01OUT/Test-Report/Test-Report-1710772),
  [2013](https://fccid.io/N3A-NWS02OUT/Test-Report/Test-Report-1932310),
  [2016](https://fccid.io/N3A-NWS03OUT/Test-Report/Test-Report-3149064);
  [rain gauge](https://fccid.io/N3A-NWS02RG/Test-Report/TEST-REPORT-2258197);
  [wind gauge](https://fccid.io/N3A-NWA01/Test-Report/Test-Report-2573951); thermostat
  [2015](https://fccid.io/N3A-THM01/Test-Report/Test-Report-2590205),
  [2020](https://fccid.io/N3A-THM02/Test-Report/Test-Report-5046454); all [Netatmo filings](https://fccid.io/N3A).
  Schematics and descriptions of operation are not public.
- Netatmo on its protocol: [help centre](https://helpcenter.netatmo.com/hc/en-us/articles/5603907477266-How-do-the-Relay-and-the-Smart-Thermostat-communicate)
  (read only as a search result);
  [adding modules](https://helpcenter.netatmo.com/hc/en-us/articles/4403784693522-I-cannot-add-my-modules-to-my-Weather-Station)
  (likewise).
- Related products: door sensors: [declaration](http://www.netatmo.com/declaration/dtg),
  [test report](https://fccid.io/N3A-DTG01/Test-Report/Test-Report-2674758),
  [manual](https://fccid.io/N3A-DTG01/User-Manual/User-Manual-2674756),
  [teardown of the camera](https://www.fictiv.com/teardowns/netatmo-welcome-indoor-security-camera-teardown),
  [server data](https://community.home-assistant.io/t/netatmo-expose-nacamdoortag-as-sensors/544614);
  indoor camera: [declaration](https://www.netatmo.com/declaration/nsc), [FCC](https://fccid.io/N3A-NSC01),
  [older manual](https://www.manualslib.de/manual/1121010/Netatmo-Nsc01-Eu.html?page=23);
  outdoor camera: [declaration](https://www.netatmo.com/declaration/noc), [FCC](https://fccid.io/N3A-NOC01),
  [older manual](https://www.manualslib.es/manual/201957/Netatmo-Noc01.html?page=53);
  [smoke alarm](https://www.netatmo.com/declaration/nsd), [carbon monoxide alarm](https://www.netatmo.com/declaration/nco),
  [siren](https://fccid.io/N3A-NIS01), [doorbell](https://fccid.io/N3A-NDB01), [alarm sensor](https://fccid.io/N3A-NAS01);
  [iDiamant](https://www.manualslib.com/manual/1593174/Bubendorff-Idiamant-With-Netatmo.html?page=10),
  [Velux Active](https://www.veluxsolutions.com/apps/LPI.nsf/0/24A939C1520BBBCD852582B2004C772E/$file/KIX%20300%20Installation%20instruction.pdf),
  [Vaillant](https://github.com/john30/ebusd/discussions/832);
  [wireless M-Bus](https://www.analog.com/en/resources/app-notes/an-0987.html).
- [Home Assistant](https://github.com/home-assistant/core/blob/dev/homeassistant/components/netatmo/sensor.py): link levels.

No other description of this protocol was found, and none at all for the heating devices.

## 13. Test frames

From `LEN` to CRC, all with a correct checksum.

Based on own recordings, with invented IDs, constants and times, and the CRC calculated again:

| Frame | Meaning |
| --- | --- |
| `0A0012907E02AA03AA04AA1F15` | poll for modules 02, 03, 04 |
| `06011291027DAA78FB` | status of module 02, link -86 dB |
| `19011291027DAA5F0A000000000000000035000000003500015CDD07` | outdoor: 5.3 °C, 92 %, 2655 mV, firmware 53 |
| `1E011291037DB5991500000000000000003500000000C90001380E1E6202005C3D` | indoor: 20.1 °C, 56 %, 5529 mV, raw CO2 156190 |
| `29011291037DB3831500000000000000003500000000B20001350E7D6802001111223344556677880102AA82` | indoor: 17.8 °C, 53 %, 5507 mV, raw CO2 157821, constants |
| `17011291067DB1880900000000000000000E00000004BA002D49` | rain gauge (likely): count 186, 2440 mV, firmware 14 |
| `39011291027DB9FF000E10008200128200150014000000001651000D080000006B200809051F0900112233445566778822080250023B101B0000CE46` | thermostat (likely), clock 2026-11-20 08:08:32 UTC, 09:08:32 local |
| `39011291027DB9FF000E10007C00128200156414000000001651000D080000006B200809051F0900112233445566778822080250023B101B00004A3E` | the same while it heats: room 12.4, target 13.0 °C, demand 100 % |
| `170012907E02AA20045100000009670000002209000000FF2FF6` | poll of a heating base with data |
| `1B0012907E02AA038804AA06AA250901031B029E070901041B029E07450B` | poll with a room temperature of 19.50 °C for 03 and 04 |
| `36011291037DB5FF000E130300000000C6009207C800DF0064005F009E070D0807F7FF6A0F1E0805290D01BC029E077206B400AC0DA406A605` | valve: 19.38 °C, room 19.50, target 20.0, 100 %, motor |
| `38011291037DB5FF000E130300000000C6009207C800DF0064005F009E070D0807F7FF6A0F1E0805300600EA0B6608522007046600182800009507` | the same, battery |
| `3C011291037DB5FF000E130300000000C6009207C800DF0064005F009E070D0807F7FF6A0F1E08051F0A0101112233445566778820070466001828000049CC` | the same, page 1 of `1F` |

Published by rtl_433 or its users:

| Frame | Meaning |
| --- | --- |
| `08005A907E02B003B18003` | poll for modules 02 and 03 |
| `06018491047DB14249` | status, sync word `8C6E` |
| `0601FE91027D88D714` | status, base not heard, sync word `8E4B` |
| `19015A91027DAD570D0000000000000000350000000076000158693C` | outdoor: 11.8 °C, 88 %, 3415 mV |
| `17018491037DB9090900000000000000000E000000042201B447` | rain gauge: count 290, 2313 mV; bit errors undone |
| `31015A910300BF161800000000000000001B000000000000022900E4FFD2FFF0FF118E1F2A008E1F2A0067AE2900C4AF2900A152` | wind; byte 5 is `00` here |
