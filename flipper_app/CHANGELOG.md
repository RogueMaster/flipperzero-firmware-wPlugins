# Changelog

## 0.2.0

- Added Captured HS screen with the list of captured networks.
- Added configurable Auto Active per-AP timeout (15/30/60 s) and automatic skip.
- Added circular navigation for settings values and target actions.
- Added network names to the blacklist display.
- Added PCAP auto-stop after a valid capture and empty-file cleanup.
- Added SSID-based PCAP filenames.
- Fixed EAPOL EtherType and key-info parsing.
- Fixed PMKID key-data offset.
- Fixed deauth raw frame transmission.
- Fixed FCS handling in captured frames.
- Fixed mood and handshake counter behaviour.
- Removed Strict and REC from the UI.

## 0.1.0

- Initial ESP32 and Flipper integration.
- Passive scan, EAPOL, PMKID detection and PCAP writer.
- Main, AP list, Target, Settings, Blacklist, Log and Confirm screens.
- Manual attack with ARM and TTL.
- Auto Passive and Auto Active modes.
