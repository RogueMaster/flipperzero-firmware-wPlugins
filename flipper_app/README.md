# GotchiFlip

GotchiFlip turns a Flipper Zero and an ESP32-WROOM-32 into a portable
WPA/WPA2 handshake and PMKID capture tool with a live mood and status UI.

The Flipper displays the scan, the target AP list, captured handshakes and
PMKIDs, and writes every captured frame to a PCAP file on its SD card. The
PCAP can be converted with hcxpcapngtool and used with hashcat.

## Features

- Passive and active 2.4 GHz Wi-Fi scanning.
- Captures WPA/WPA2 4-way handshakes (M1-M4) and RSN PMKID.
- Manual attack on a selected AP, or Auto Active mode.
- Captured HS screen with the list of networks that produced a handshake or PMKID.
- Per-network blacklist, stored on the Flipper SD card.
- PCAP files are written directly to the Flipper SD card and are ready for hcxpcapngtool.
- Event log and live counters for APs, clients, handshakes and PMKIDs.

## Requirements

- Flipper Zero with a firmware that supports external apps.
- ESP32-WROOM-32 (2.4 GHz, 4 MB flash).
- A companion ESP32 firmware from this repository, flashed separately with PlatformIO.
- Wiring: Flipper GPIO13/14 and GND to the ESP32 UART0, plus 3.3 V power from the Flipper.
- The ESP32 USB cable must be disconnected while the FAP is running, because UART0 is shared with the USB-UART bridge.

## Quick start

1. Flash the ESP32 firmware from the repository with PlatformIO.
2. Install the FAP on the Flipper.
3. Wire the ESP32 to the Flipper and disconnect the ESP32 USB.
4. Open GotchiFlip, wait for LINK, select an AP and start an attack.
5. Copy the PCAP from the Flipper SD card and convert it with `hcxpcapngtool`.

Full build, wiring, usage and troubleshooting instructions are in the
repository README and documentation:
https://github.com/kyotoplaya/gotchiflip

## Legal

Use this tool only on networks that you own or have explicit permission to
test. Deauthentication and capture of third-party traffic may be illegal in
your country. The authors are not responsible for misuse.
