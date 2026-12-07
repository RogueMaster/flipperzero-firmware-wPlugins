# CHANGELOG

All notable changes to GotchiFlip will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.2.0] — 2026-12-07

### Added
- **Captured HS screen** (`↑` from Main): lists APs with captured handshakes/PMKIDs.
- **Auto-stop PCAP**: recording stops automatically after a valid HS for the target AP.
- **PCAP filenames**: `<SSID>_DD_MM_YYYY_HH_MM.pcap` for manual attacks, `auto_DD_MM_YYYY_HH_MM.pcap` for Auto Active.
- **Blacklist SSID display**: shows SSID name when known, otherwise BSSID.
- **Target STOP button**: shows `STOP` instead of `ATTACK` when attack is already running on selected AP.
- **Circular navigation** for target actions (`ATTACK / BLACK / BACK`) and settings mode (`Off / Passive / Active`).
- **Empty PCAP auto-cleanup**: files with only a header are removed automatically.
- `docs/SCREENSHOTS.md` — screenshot checklist for the README.
- `docs/DEPLOY.md` — GitHub / GitLab / Flipper Lab release guide.

### Changed
- **Removed `Strict` and `REC` from UI**. FAP sends `STRICT OFF` automatically before each attack; ESP32 remains strict by default.
- **Removed `REC` indicator** from Main screen — PCAP is always written during an attack or Auto Active.
- **AP list order fixed at entry** (sorted by RSSI); list no longer "jumps" during use.
- **Settings**: reduced to `Mode`, `Hop`, `Channel` (1…13 circular), `Clear BL`.
- **PCAP path** changed to `/ext/apps_data/gotchiflip/pcap/`.
- **`multi_*` filenames** removed (legacy passive mode).

### Fixed
- EAPOL EtherType big-endian parsing (`0x888E`).
- EAPOL-Key `key_info` big-endian read.
- PMKID KDE offset (Key Data Length at byte 97, Key Data at byte 99).
- Deauth raw-TX override (`ieee80211_raw_frame_sanity_check`).
- FCS strip (`PWNA_STRIP_FCS=1`).
- Mood underflow protection.
- Handshake counter now counts unique `(bssid, sta)` pairs (M1+M2), not every M1.
- PCAP writer race: mutex + session_id + queue drain on stop.
- AP list target selection by BSSID (not unstable index after sort).
- UI layout overflow on 128×64.

### Known issues
- Only 2.4 GHz; WPA3/SAE not supported.
- Capture only while FAP is open.
- Max UART frame 512 bytes.

## [0.1.0] — 2026-12-04

Initial integration. ESP32 (WROOM-32) + Flipper Zero FAP.

- Promiscuous scan, EAPOL M1–M4, PMKID detection.
- UART 115200 8N1, text + base64 protocol.
- PCAP writer on Flipper SD (radiotap, linktype 127).
- Main / AP list / Target / Settings / Blacklist / Log / Confirm screens.
- Manual attack with ARM/TTL and confirm dialog.
- Auto Passive / Auto Active modes.
- Blacklist with persistence and ESP32 sync.
