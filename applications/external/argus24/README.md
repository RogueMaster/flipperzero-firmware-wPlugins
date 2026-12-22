# Argus 2.4G for Flipper Zero

**Argus 2.4G** is an all-in-one 2.4 GHz RF multi-tool designed for external **nRF24L01+** GPIO modules—including plug-and-play support for the **Rabbit Labs 5V nRF24 MiniBoard** (automatically enables 5V OTG on launch and disables it cleanly on exit).

## Features
1. **Pager (Encrypted FHSS Chat)** — Clockless 16-channel frequency-hopping pager strictly inside the 2.402–2.480 GHz ISM band using ChaCha20 + SipHash-2-4 Encrypt-then-MAC, haptic/LED alerts, canned quick replies, and Dead-Drop sync requests.
2. **AirBridge (Remote Turret)** — Safely armed/locked remote receiver for vibro/LED alerts, battery telemetry, spare GPIO (`PC0`/`PC1`), NEC IR transmit, USB HID mouse/keyboard bridge, and region-checked Sub-GHz pings from companion Cardputer ADV / Cardputer Zero nodes.
3. **Pocket Fax & StreetPass** — Receive and doodle 128×64 1-bit monochrome images over 2.4 GHz (64-packet transfers) plus calling-card badge exchange.
4. **RF Geiger & 4-Power Foxhunt** — Continuous 16-bin 2.4 GHz RPD spectrum analyzer with live piezo audio clicks plus 4-power stepped (`-18 / -12 / -6 / 0 dBm`) proximity foxhunt beacon & radar.
5. **AirSynth Jam Pad** — Sub-millisecond wireless D-pad drum pad (Kick/Snare/Hat/Clap) and piezo note synth for synchronized pocket jams.
6. **Phantom 2.4G Deck** — Native non-Wi-Fi 2.4 GHz remote lab for MiLight RGBW smart bulbs, Bayang/XN297 micro-drones, and a pseudo-promiscuous 2.4 GHz raw packet hex sniffer (cleanly restores GhostPager radio state on exit).
7. **HW Self-Test (5V)** — Verifies SPI register readback (`STATUS`, `RF_CH`, `TX_ADDR`, `PWR_UP`) and renders a live 16-hop RPD bar graph—great for testing with a single nRF24 board.

## Hardware Requirements
* **External nRF24L01+ GPIO module** connected to Flipper Zero external SPI (`A7` MOSI, `A6` MISO, `B3` SCK, `A4` CSN, `B2` CE).
* Plug-and-play with the **Rabbit Labs 5V nRF24 MiniBoard** on top header Pins 1–8 (5V OTG is enabled automatically while the app runs).

## Controls
* **Up / Down**: Navigate menu or presets
* **OK**: Select / Transmit / Toggle mode
* **Left / Right**: Switch sub-views or tune channels
* **Back**: Return to Home Menu / Exit app
