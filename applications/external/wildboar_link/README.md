<p align="center">
  <img src="docs/images/wildboar-link-mark.png" width="164" height="164" alt="WildBoar Link mark">
</p>

<h1 align="center">WildBoar Link</h1>

<p align="center">Wi-Fi, Bluetooth LE and network diagnostics on Flipper Zero with an external ESP32-S3.</p>

<p align="center">
  <a href="https://github.com/WildBoar-Lab/WildBoar-Link/releases/tag/v1.0.0-rc.1">Download 1.0.0-rc.1</a> ·
  <a href="https://wildboar-lab.github.io/WildBoar-Hub/apps/wildboar-link#downloads">Install over USB</a> ·
  <a href="docs/install.md">Installation guide</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="docs/ru/README.md">Русский</a>
</p>

## Install

- **Flipper Zero.** Use **Install via USB** on WildBoar Hub in desktop Chrome or Edge. You can also download the FAP directly and copy it to `apps/Tools/wildboar_link.fap` using qFlipper. Choose Official 1.5.1 (API 88.2) or Momentum mntm-012 (API 87.1).
- **ESP32-S3.** Download the complete ZIP or a separate BIN, or use **Flash ESP32 via USB** on the Hub. The primary target is **Freenove FNK0085 N8R8**. A separate experimental BIN is available for **Espressif DevKitC-1 v1.0 N8**. The browser checks the chip, flash, built-in PSRAM and security state before asking to erase and write the firmware.
- **Updates.** Keep `apps_data/wildboar_link/` on the Flipper microSD to preserve Wi-Fi credentials, profiles and logs. The clean ESP32 installation erases the board's entire flash. The installer guide explains compatibility and backup options.

## Wire the module

With power disconnected, connect **Flipper pin 13 TX → ESP32 GPIO21 RX**, **Flipper pin 14 RX ← ESP32 GPIO47 TX**, and **Flipper pin 8 GND ↔ ESP32 GND**. UART uses 3.3 V logic at 115200, 8N1.

For the first test, power the ESP32 separately over USB. For a four-wire module, disconnect ESP32 USB and run **Flipper pin 1 (+5 V) → the board's documented 5 V input**. On battery power, open **Home → Down: 5V** to control the output. When Flipper is powered over USB, USB supplies pin 1 directly. See the [wiring, adapter designs and board profiles](docs/hardware/assembly.md).

## Use Link

- **Tabs.** Left and Right select Home, Wi-Fi, BLE, Saved and Hardware. OK opens the tab. Back returns to the tab bar.
- **Wi-Fi.** Scan nearby 2.4 GHz networks, select a result and press OK to join. Open and saved networks start immediately. For a new secured network, enter its password. WPA/WPA2 Personal uses WPA2. Right opens channel analysis, saved password controls and rescan. Left opens Signal Tracker.
- **Network Tools.** Once connected, press OK on the IP screen. Choose gateway ping, local IPv4 ping range, DNS, TCP, mDNS or server profiles. HTTP and HTTPS checks are available through the TCP workflow on supported modules.
- **Bluetooth LE.** Scan advertisements and open device details or GATT services from the action menu. Use a fresh scan when requesting services.
- **Hardware.** Open **Hardware → Flipper UART → OK** for a link ping. Hardware also shows the ESP32 firmware, memory, UART counters, LED identification and a self-test.

Scan results remain available when returning to the list. If the module clears its results, Link can display previously loaded records from the first 48 entries.

## Build from source

- `flipper/` contains the FAP. Build with `ufbt` from that directory using the SDK that matches the target firmware.
- `firmware/` contains the ESP32-S3 firmware. Run `pio run -d firmware -e freenove-n8r8` or choose a matching [board profile](docs/hardware/assembly.md#board-profiles). DevKitC-1 N8R8 and XIAO ESP32S3 have source-build profiles, and custom ESP32-S3 boards can set UART GPIOs and disable LED Identify with build flags.
- `protocol/` contains the [WBLP UART specification](protocol/specification.md) and shared codec.
- `tools/` contains the UART client, module simulator and release tooling. Run `bash tools/release/host-tests.sh` for host checks.

The current download is the 1.0 release candidate. The web USB workflow and the DevKitC-1 profile still need an end-to-end hardware check.
