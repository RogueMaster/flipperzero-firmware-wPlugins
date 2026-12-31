v3.0.1:
Lockstep Evil Portal & SoftAP reliability hotfix with BW16 firmware 3.0.1 and dual-SDK builds (API 88.2 and API 87.1). Rebuilds BW16 SoftAP, DHCP, DNS, and HTTP lifecycle directly on lwIP tcpip_thread callbacks: fixes IPv6-enabled lwIP DHCP OFFER/ACK drop (uninitialized ip_addr_t type), syncs custom AP MAC across 802.11 BSSID and lwIP netif, adds APMAC DEFAULT reset, fixes AmebaD MSG_DONTWAIT ABI value and linker strchr mismatch in HTTP parsing, and enforces clean station disconnect + INFRA teardown so Wi-Fi scanning works immediately after exiting Evil Portal. Upgrades Flipper portal plugin to a deterministic start/stop/upload FSM with explicit OPEN password clearing and OK:STOP synchronization (zero host .fap RAM growth).

v3.0.0:
Lockstep release with BW16 firmware 3.0.0 and dual-SDK builds for API 88.2 (Official 1.5.1+ / Unleashed unlshd-090..097 / RogueMaster RM0713..RM1128) and API 87.1 (Momentum mntm-012 / Official 1.4.2-1.4.3 / Unleashed unlshd-086..089 / RogueMaster RM0620..RM0702). Older API 86 builds (e.g. Momentum mntm-011, Official 1.3.x) are unsupported. Refactors the Flipper app into a micro-kernel host (~40 KB, 50% smaller) with 5 embedded .fal plugins (Wi-Fi, Portal, Audit, BLE, RGB) for zero-leak long-uptime stability. Adds non-blocking adaptive Wi-Fi scan with live progress and instant Back cancel, Wi-Fi 5/6/80MHz/802.1X/WPS tags, shared 512 B handshake capture pool with dedup ring and auto-save haptic completion, 3-in-1 RF Geiger Signal Radar (10 Hz RSSI waveform, Max-Hold, audio/vibro/RGB cadence, Home and detail shortcuts), live Evil Portal funnel dashboard (4-slot HTTP, POST capture, DHCP Option 114), and symmetric hidden-AP detail controls with live deauth Hits/SAQ telemetry.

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
