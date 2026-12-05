v2.9.0:
Lockstep release with BW16 firmware 2.9.0 and dual-SDK builds for API 88.2 (Official 1.5.1 / Unleashed / RogueMaster) and API 87.1 (Momentum mntm-012 / Official 1.4.3). Upgrades Settings -> RGB LED to RGB Pro optical telemetry (7 themes with Tactical low-glare limiter, Action FX, 3-slot Custom Colors with 16 presets + hex input, Live Showcase, and full-scene Flipper LED sync), plus SD OUI vendor lookup (oui.txt), Lab Profile multi-round scans & session folders (<scan_session_id>/), creds/ & ble/ subfolders, AP picker cursor restore (#8), Scan list wrap (#9), slower two-end SSID marquee (#10), signal-sorted PMKID picker (#16), and About board status/UID badge.

v2.8.1:
Same Official 1.5.1 build, API 88.2. Handshake and PMKID pickers use the submenu item id and restore the selected AP (#8). Scan AP list wraps at both ends (#9). Long SSID marquee is slower and pauses at both ends (#10). New captures go under type folders (scans, handshakes, pmkid, audits, creds, ble) with a sanitized SSID in the filename when possible; existing flat files stay where they are (#13). PMKID picker sorts by signal (#16). Whole-list automatic PMKID scan is not included. Latest board firmware stays 2.7.4. v2.7.8 stays the API 87.1 package.

v2.8.0:
Official 1.5.1 build, API 88.2. v2.7.8 stays the API 87.1 package for Official 1.4.3 and Momentum mntm-012. Unleashed unlshd-094 matches API major in source and was not loaded on a device. Latest board firmware is 2.7.4. An official module on older firmware, including 2.7.3, shows the update hint.

v2.7.8:
Scan Wi-Fi opens a menu and does not scan. Scan now runs the sweep. Channel Map, Guided Audit, Handshake, and PMKID are on that menu. Firmware stays 2.7.3.

v2.7.7:
Long Wi-Fi names scroll on the selected scan row and on the access-point detail title. BLE can save one scanned advertisement. Replaying it needs a later board firmware; this app does not update the board. Firmware stays 2.7.3.

v2.7.6:
App data is stored under the 5ghost_wifi_lab folder on the SD card. Existing files from the previous 5ghost folder are moved on launch. The About page links to the public GitHub repository.

v2.7.5:
Guided Audit on the main menu. Disable Expansion before opening USART so Scan does not false-report wiring. Home menu wrap. Back from About stays on About.

v2.7.4:
Guided Audit chooses handshake or clientless PMKID from PMF and whether stations are present.

v2.7.3:
Passive scan covers 2.4 GHz channels 1-13 and 5 GHz 20 MHz channels, including DFS receive-only.

v2.7.1:
Select multiple access points from the scan list in one run. Same-SSID mesh nodes are targeted together.

v2.7.0:
BLE recon, iBeacon, GATT, and BadBLE HID on the companion module, plus dual-band Wi-Fi tools.
