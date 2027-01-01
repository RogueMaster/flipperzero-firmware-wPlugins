# NLP-BUS Analyzer for Flipper Zero

**Version 1.7 | Created by Georgios Kourtidis**

A passive GPIO monitor for the open-source [NLP-BUS](https://github.com/DolceVii/From-Prompt-to-Silicon) microcontroller network. It receives 3.3 V digital signals, decodes NLP-BUS frames, checks CRC, displays digital pulse traces and reads synchronized time and temperature broadcast by the network RTC. It does not transmit on the bus.

## Real device screenshots

| Received frames | Digital pulses | Network RTC |
| :---: | :---: | :---: |
| ![RX at 48 kbit/s](screenshots/rx_48k.png) | ![Digital pulses at 48 kbit/s](screenshots/pulses_48k.png) | ![Network RTC](screenshots/rtc_48k.png) |

These are unmodified qFlipper screenshots of version 1.5 on the actual prototype, captured on 31 December 2026. The receiver is set to 48 kbit/s. The statistics screen shows the observed bus identifiers and CRC checks, not a census of all network nodes.

## Wiring

| NLP-BUS | Flipper Zero |
| --- | --- |
| 3.3 V shared data line (D8 on the AVR prototype) | GPIO pin 2, PA7 |
| GND | GND |

Connect only to a compatible 3.3 V digital bus that you own or are authorized to observe. Do not connect any power pin. The app uses PA7 as an input without an internal pull-up and does not drive the bus. This is a digital trace, not an analog oscilloscope.

## Features

- Passive hardware input capture on TIM17 CH1/PA7 with circular DMA.
- CRC-16/CCITT-FALSE frame validation and local SD-card logging while the receiver is active.
- Manual receive rates of 12, 24, 36 and 48 kbit/s, plus automatic detection. Earlier Analyzer versions were physically validated at 12 and 48 kbit/s on the prototype; 24 and 36 kbit/s are options, not independently validated. V1.7 adds automatic page rotation, with a native C regression test in tests/test_page_rotation.c.
- Network RTC time, date and temperature from NLP-BUS synchronization frames.
- Live digital pulse display.
- A dedicated diagnostics view separates stop-bit, DMA, parity, stall, SD drop and SD operation errors.
- Automatic receive-rate detection begins at 48 kbit/s. The screen backlight stays on while the Analyzer is open and returns to the device setting on exit.

Press OK to start passive reception. Use Left or Right to choose a manual receive rate, Up to toggle automatic detection, and Down to advance immediately through RTC, received frames, pulses and diagnostics. The four pages rotate every 8 seconds by default while reception is active. Hold Down to pause or resume page rotation without changing the receive rate, resetting capture or interrupting logging. Press OK again to reset receive and capture counters; Back saves the log and exits.

The frame and byte counters describe the current receive-rate interval. Stop counts rejected low stop-bit samples at the selected receive rate and may rise during wrong-rate scans or stale-lock reacquisition. It does not measure confirmed physical framing errors or application losses. DMA, parity and stall counters track capture continuity. All remain cumulative across rate changes until an explicit reset. The SD counters describe the entire open log session. SD drop combines records rejected by the queue and records abandoned after a storage failure; SD errors counts failed storage operations. A completed write is not a guarantee of persistence if synchronization fails. The application stops adding rows to a log after an incomplete write or failed periodic synchronization.

## Build and installation

Version 1.7 is built using official uFBT 0.2.6 and SDK Release 1.5.1 (target f7, API 88.2). The manifest selects the C source explicitly, excluding metadata such as `CITATION.cff` from the linker.

1. Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) following its official documentation.
2. Run `ufbt` in the repository root.
3. Copy the resulting FAP to `/ext/apps/GPIO/` using qFlipper. The [prebuilt FAP](dist/nlp_bus_analyzer.fap?raw=true) is provided for compatible firmware.

Open Apps, GPIO, NLP-BUS Analyzer on your Flipper Zero.

The application is prepared for the Flipper Apps Catalog; it has not yet been accepted or listed there.

## Documentation and license

- [Catalog description](catalog-description.md)
- [Changelog](docs/changelog.md)
- [Main NLP-BUS project and research evidence](https://github.com/DolceVii/From-Prompt-to-Silicon)
- [Flipper Zero GPIO documentation](https://docs.flipper.net/zero/gpio-and-modules)
- [MIT License](LICENSE)

Copyright (c) 2026 Georgios Kourtidis.

## Sources and attribution

The original Analyzer source and its associated documentation retain the MIT license. The separate device firmware and uFBT use the [Flipper Devices GPL-3.0 license](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/LICENSE). STM32WB HAL/LL headers use the [BSD-3-Clause license](licenses/STM32WB-LICENSE.txt). Those terms remain applicable to third-party portions of the compiled application. The original icon, screenshot and experimental image material created by Georgios Kourtidis is available under [CC BY 4.0](licenses/CC-BY-4.0.txt). Third-party interface elements, trademarks and other third-party rights are excluded. Reuse requires appropriate attribution, a link to the license and an indication of changes.

- Flipper Devices, [FAP application format](https://developer.flipper.net/flipperzero/doxygen/apps_on_sd_card.html) and [uFBT build tool](https://github.com/flipperdevices/flipperzero-ufbt).
- STMicroelectronics, [RM0434 STM32WB reference manual](https://www.st.com/resource/en/reference_manual/rm0434-stm32wb-series-advanced-armbased-32bit-mcus-stmicroelectronics.pdf) and [STM32WB HAL/LL drivers](https://github.com/STMicroelectronics/stm32wbxx-hal-driver).
- Georgios Kourtidis, *NLP-BUS Analyzer*, version 1.7. [Citation metadata](CITATION.cff), [main project bibliography](https://github.com/DolceVii/From-Prompt-to-Silicon/blob/main/docs/BIBLIOGRAPHY_EN.md) and [experimental evidence](https://github.com/DolceVii/From-Prompt-to-Silicon/blob/main/docs/EVIDENCE_INDEX.md). Cite the exact Git revision when referring to measurements or code.

## Separate D8 application transfer example

The Analyzer 1.7 FAP was transferred over the prototype's D8 bus to a separately prepared receiver, with authenticated chunks and identical SHA-256 readback. The USB connection was used for receiver setup and verification, not the FAP payload. This is a separate application-transfer experiment, not a feature of this passive Analyzer. [Source, observations and actual screenshot](https://github.com/DolceVii/From-Prompt-to-Silicon/tree/47905a27605501b6f6be6f053a997bca524ffcc6/experiments/d8-flipper-fap).
