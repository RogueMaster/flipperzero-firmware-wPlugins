# Changelog

All notable changes to Trident are documented here.

## [1.4] — 2026-12-21

Full Marauder command coverage — every documented command now has a menu entry.

### ESP32
- **20+ new Marauder commands**: `scanall`, `info`, `led`, `save`/`load`,
  `sniffsae`, `remoteid` (drone detection), `recon`, `foxhunt`, `pingscan`,
  `mactrack`, `csimotion`, `join`, `spoofat`, `blespam flipper`/`applejuice`,
  `stopscan`, `select -s all`.
- New **Remote ID** scene — scan for drones, list detected, clear.
- New **Tools** scene — recon, fox hunt, ping scan, MAC tracker, CSI motion
  detect, join network.
- Updated menus: ESP32 (Scan All, Remote ID, Tools), Wi-Fi (Scan All,
  Sniff SAE), Bluetooth (Spoof AirTag), BLE Spam (Apple Juice, Flipper),
  Device (Info, LED, Save/Load), Targets (Select All STA, SSID list/clear).
- About screen now lists every capability across all three radios.

## [1.3] — 2026-12-21

ESP32 console overhaul, flattened menus, and bug fixes.

### ESP32
- **Console shortcuts**: `◀` = quick stop, `▶` = rerun last command,
  long-press `OK` = save log to SD card. Footer shows live line count.
- **Auto-list on stop**: press `◀` after a scan and results list automatically
  (footer shows `<List` when a follow-up is staged).
- **Flattened ESP32 menu**: Scan APs, Scan Stations, Targets, Attacks, Sniff
  Deauth, Channel Analyzer, BLE Spam are all one click from the top ESP32
  menu; full Wi-Fi / Bluetooth sub-menus available as "(more)".
- **Live board status** in the ESP32 menu header (`LIVE` / `idle`), with UART
  auto-start on entry.

### Bug fixes
- Fixed crash in the Send scene: navigating from inside the `text_input`
  result callback (the other input scenes correctly defer via custom event).
  Now uses `TridentCustomEventSendDone`.
- Fixed NRF24 sniffer promiscuous address: `SETUP_AW=0x01` means 3-byte
  address, but only 2 bytes were written. Now writes the full 3-byte
  `0xAA` preamble match.
- Defensive `nrf24_radio_stop` / `subghz_radio_stop` on the Start scene so no
  radio lingers if navigation skips an `on_exit`.

### CC1101
- **Band cycling** (`◀` / `▶`) on the Sub-GHz spectrum scan — cycle through
  300–348, 387–464 and 779–928 without leaving the analyzer screen.

### App
- **Expansion service disabled** for the app lifetime, preventing Flipper
  reboots when the board is plugged/unplugged on the GPIO header.
- About screen documents every shortcut.

## [1.2] — 2026-12-21

Code-review fixes — no new features, just correctness.

- Fixed Send-scene crash (deferred navigation via custom event).
- Fixed NRF24 sniffer 3-byte address write.
- Added defensive radio stops on the Start scene.
- Added Sub-GHz spectrum band cycling (`◀` / `▶`).
- Cleaned up NRF register comments.

## [1.1] — 2026-07-13

Feature release — a mode for every radio, plus polish.

### NRF24 (2.4 GHz)
- New **Channel Finder**: camp one channel and read its RPD hit-rate on an
  analog signal meter, with Geiger-style audio feedback.
- New **Sniffer** (experimental): promiscuous capture on a channel (CRC off,
  preamble-as-address) streaming captured frames to a scrolling log.
- NRF24 now opens a submenu (Spectrum / Finder / Sniffer).

### CC1101 (Sub-GHz)
- New **Frequency Finder**: camp any frequency on the meter, tune with ◀ ▶,
  change step (10 kHz … 10 MHz) with ▲ ▼, and one-touch presets for
  315 / 390 / 418 / 433.92 / 868.35 / 915 MHz.

### ESP32
- Added **Evil Portal** to the gated attack menu.

### App
- New shared **meter view** (segmented gauge + big readout + peak) powering both
  finders.
- **Settings now persist across runs** (saved to `/ext/apps_data/trident`).
- Console view generalised to also render the NRF24 sniffer log.
- `OK` resets peak-hold on every analyzer and finder.
- Refreshed About text and UI mockups (finder + sniffer screens).

## [1.0] — 2026-07-11

Initial release.

### ESP32 (Wi-Fi / Bluetooth / GPS)
- Full ESP32 Marauder controller over the GPIO UART (115200 8N1).
- Wi-Fi: scan APs/stations, channel analyzer, set channel, targeting/select,
  sniffers (beacon/probe/deauth/PMKID/pwnagotchi/ESP/raw).
- Attacks gated behind a confirmation: deauth, beacon spam (list/random/AP),
  probe flood, Rickroll.
- Bluetooth: sniff, skimmer detect, AirTag scan, BLE Spam (Apple/Samsung/Google/Windows/all).
- GPS: live data and AP/station wardrive.
- Device: help, board settings, clear lists, SD update, reboot.
- Live serial console for any raw Marauder command.
- Selectable UART pins (13/14 or 15/16).

### NRF24 (2.4 GHz)
- Read-only nRF24L01+ spectrum analyzer over the external SPI bus.
- 126-channel sweep (2400–2525 MHz) using the Received Power Detector, with a
  decaying activity accumulator and peak marker.

### CC1101 (Sub-GHz)
- RSSI sweep analyzer over 300–348 / 387–464 / 779–928 MHz.
- Internal or external CC1101, selectable in Settings (external uses the
  firmware's `cc1101_ext` device when available, with fallback to internal).

### App
- Unified home screen, shared spectrum view with peak-hold, settings and about.
- Branded assets: app icon, banner, social preview, UI mockups.
- CI builds the FAP on the release and dev SDK channels.
