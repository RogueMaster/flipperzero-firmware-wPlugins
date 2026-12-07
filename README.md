# GotchiFlip

**Flipper Zero + ESP32-WROOM-32** — WPA/WPA2 handshake & PMKID capture, deauth attack, PCAP on Flipper's SD card.

> **Status: working, tested on hardware.** Both ESP32 firmware and Flipper FAP build and run. `hcxpcapngtool` confirms PMKID and EAPOL extraction with `RC checked`.

---

## Table of Contents

- [Screenshots](#screenshots)
- [Features](#features)
- [Requirements](#requirements)
- [Hardware Wiring](#hardware-wiring)
- [Repository Layout](#repository-layout)
- [Build & Flash ESP32](#build--flash-esp32)
- [Build & Install FAP](#build--install-fap)
- [First Run & Link Troubleshooting](#first-run--link-troubleshooting)
- [Usage](#usage)
  - [Main Screen](#main-screen)
  - [Navigation](#navigation)
  - [AP List](#ap-list)
  - [Target & Attack](#target--attack)
  - [Settings](#settings)
  - [Blacklist](#blacklist)
  - [Captured HS](#captured-hs)
  - [Log](#log)
- [PCAP Workflow](#pcap-workflow)
- [Blacklist Format](#blacklist-format)
- [Troubleshooting / FAQ](#troubleshooting--faq)
- [Known Limitations](#known-limitations)
- [Legal Disclaimer](#legal-disclaimer)
- [Credits & Links](#credits--links)

---

## Screenshots

> Images are added by the author. Until then the links below show as placeholders.

| Main | Captured HS | AP List |
|---|---|---|
| ![Main screen](docs/screenshots/main.png) | ![Captured HS](docs/screenshots/hs_list.png) | ![AP list](docs/screenshots/ap_list.png) |

| Target | Confirm Attack | Settings |
|---|---|---|
| ![Target](docs/screenshots/target.png) | ![Confirm attack](docs/screenshots/confirm_attack.png) | ![Settings](docs/screenshots/settings.png) |

| Blacklist | Log | Confirm Auto |
|---|---|---|
| ![Blacklist](docs/screenshots/blacklist.png) | ![Log](docs/screenshots/log.png) | ![Confirm auto](docs/screenshots/confirm_auto.png) |

| Wiring (optional) |
|---|
| ![Wiring](docs/screenshots/wiring.png) |

---

## Features

- **WPA/WPA2 4-way handshake capture** (EAPOL M1–M4)
- **PMKID extraction** from M1 (RSN KDE)
- **Deauth attack** with confirmation, TTL, and auto-stop
- **Auto Passive** — scan/hop/capture without deauth
- **Auto Active** — auto-deauth APs with visible clients (non-blacklisted, non-WPA3)
- **PCAP on Flipper SD** — radiotap format, readable by Wireshark / `hcxpcapngtool`
- **Blacklist** — full BSSID ignore (no AP events, no PCAP, no attack)
- **Captured HS list** — quick view of all APs with handshakes/PMKIDs
- **Mood engine** — face changes based on activity
- **English UI** on Flipper, 128×64 display

---

## Requirements

| Component | Details |
|---|---|
| **Flipper Zero** | Momentum firmware recommended (tested). Official firmware may work (API 87.1). |
| **ESP32 board** | ESP32-WROOM-32 (2.4 GHz, 4 MB flash, no PSRAM needed) |
| **Wires** | 4 dupont wires: TX, RX, GND, 3.3V |
| **Power** | 3.3V from Flipper GPIO (stable, but 470–1000 µF capacitor recommended on ESP32 3.3V) |
| **PC** | Windows or Linux for building/flashing |
| **Software** | PlatformIO (ESP32), ufbt (Flipper FAP), Python 3.10+ |

---

## Hardware Wiring

> **⚠️ Important: Disconnect ESP32 USB when running the FAP.** UART0 (GPIO1/GPIO3) is shared with the USB-UART bridge.

```
  Flipper Zero                    ESP32-WROOM-32
  ┌──────────┐                   ┌──────────────┐
  │ GPIO 13  │──── TX ──────────│ GPIO 3 (RX0) │
  │  (TX)    │                   │              │
  │ GPIO 14  │──── RX ──────────│ GPIO 1 (TX0) │
  │  (RX)    │                   │              │
  │ GND      │──── GND ─────────│ GND          │
  │ 3V3      │──── 3.3V ────────│ 3.3V         │
  └──────────┘                   └──────────────┘
```

| Flipper Pin | ESP32 Pin | Purpose |
|---|---|---|
| GPIO 13 (TX) | GPIO 3 (RX0) | Flipper → ESP32 data |
| GPIO 14 (RX) | GPIO 1 (TX0) | ESP32 → Flipper data |
| GND | GND | Common ground (required) |
| 3V3 | 3.3V | Power (3.3V only!) |

**UART settings:** 115200 baud, 8N1, no flow control.

---

## Repository Layout

```text
flipper-pwnagotchi-esp32/
├── firmware/                    # ESP32 firmware (PlatformIO / Arduino)
│   ├── platformio.ini           # env: esp32dev
│   ├── include/                 # headers: config, scanner, deauth, registry, etc.
│   └── src/                     # main.cpp, wifi_scanner, ap_registry, deauth, etc.
├── flipper_app/                 # Flipper FAP (C, ufbt)
│   ├── application.fam          # app manifest
│   ├── gotchiflip_icon.png      # 10×10 icon
│   └── src/                     # pwnagotchi_app, pwn_ui, pwn_uart, pwn_pcap, etc.
├── docs/screenshots/            # UI screenshots used in this README
├── .gitignore
├── CHANGELOG.md
├── LICENSE                      # MIT
└── README.md
```

---

## Build & Flash ESP32

### Prerequisites

```bash
# Create a Python venv and install PlatformIO
python -m venv .venv
.venv\Scripts\activate        # Windows
# source .venv/bin/activate   # Linux/macOS
pip install platformio
```

### Build

```bash
.\.venv\Scripts\pio.exe run -d firmware -e esp32dev
```

### Flash (USB)

```bash
# Find COM port
.\.venv\Scripts\pio.exe device list

# Flash
.\.venv\Scripts\pio.exe run -d firmware -e esp32dev -t upload --upload-port COM4

# Serial monitor (optional)
.\.venv\Scripts\pio.exe device monitor -b 115200 -p COM4
```

> **Tip:** Before flashing via USB, disconnect UART lines to Flipper (or at least don't power Flipper simultaneously) to avoid USB-UART bridge conflicts.

---

## Build & Install FAP

### Prerequisites

`ufbt` is already in the project `.venv`:

```bash
# Verify
.\.venv\Scripts\ufbt.exe --version
```

### Build

```bash
cd flipper_app
..\..\.venv\Scripts\ufbt.exe build
```

The output is `flipper_app/dist/pwnagotchi.fap`.

### Install

**Option A: `ufbt launch` (USB-connected Flipper)**

```bash
cd flipper_app
..\..\.venv\Scripts\ufbt.exe launch
```

**Option B: Manual copy**

Copy `dist/pwnagotchi.fap` to Flipper SD card:

```
/ext/apps/GPIO/pwnagotchi.fap
```

Use qFlipper or copy the SD card.

> The Flipper Application Catalog only supports single-level categories, so the
> public build is installed under `GPIO`. On your own device you can also keep a
> copy in `/ext/apps/GPIO/ESP/` for organization; the launcher will still see it.

---

## First Run & Link Troubleshooting

1. **Wire** Flipper ↔ ESP32 per the wiring table above.
2. **Disconnect** ESP32 USB.
3. **Power on** Flipper, open **GotchiFlip** from `GPIO`.

### Expected

- Top-left shows **`LINK`** (green text).
- Center: face + mood, mode `IDLE` → `PASS` after auto-start.
- AP list populates within a few seconds.

### If you see `----` (no link)

1. **Check TX/RX swap** — Flipper TX → ESP32 RX, ESP32 TX → Flipper RX.
2. **Check GND** — common ground is required.
3. **Check power** — ESP32 must be powered (3.3V from Flipper).
4. **ESP32 USB connected?** — Disconnect it; UART0 is shared with USB-UART.
5. **ESP32 flashed?** — Verify with serial monitor at 115200.
6. **Baud rate** — must be 115200 on both sides.

---

## Usage

### Main Screen

```
+--------------------------------+
| LINK      PASS       CH1       |  <- link / mode / channel
|                                |
|             (o_o)              |  <- face
|             happy              |  <- mood (or "attacking SSID")
| AP12 C3   HS2 PK1              |  <- APs, clients, handshakes, PMKIDs
| DX5 EP12 -42dB                 |  <- deauths, EAPOL frames, RSSI
+--------------------------------+
```

**Mode indicators:** `IDLE` / `PASS` (passive) / `ACT` (active) / `ATK` (attacking)

### Navigation

| Button | From Main | Action |
|---|---|---|
| **OK** | Main | → AP List |
| **→** | Main | → Settings |
| **←** | Main | → Log |
| **↑** | Main | → Captured HS |
| **↓** | Main | → Blacklist |
| **Back** | Main | Exit app |

### AP List

- **Fixed order** (sorted by RSSI at entry — no jumping).
- **↑/↓** — scroll through APs.
- **OK** — select AP → Target screen.
- **B** — back to Main.

### Target & Attack

Shows: SSID, BSSID, channel, RSSI, security, client count.

**Actions** (navigate with **←/→**):

| Action | Description |
|---|---|
| **ATTACK** | Start deauth attack (requires confirmation) |
| **BLACK** | Add to blacklist (or **UNBL** to remove) |
| **BACK** | Return to AP List |

> The `ATTACK` button changes to **`STOP`** if an attack is already running on this AP.

#### Attack Confirmation

After pressing **OK** on `ATTACK`:

```
+--------------------------------+
|       Arm deauth? L/R          |
|                                |
|          Target:               |
|      MyNetwork                 |
|    Stop: 1st valid HS          |  <- toggle with L/R
|                                |
|      OK:Yes        B:No        |
+--------------------------------+
```

- **←/→** toggles: `Stop: 1st valid HS` ↔ `Stop: after 5 min`
- **OK** — start attack (sends `STRICT OFF`, `ARM 300`, `ATTACK bssid=...`)
- **B** — cancel

### Settings

| Row | Options | L/R Action |
|---|---|---|
| Mode | `Off` / `Passive` / `Active` | Cycle (circular) |
| Hop | `ON` / `OFF` | Toggle |
| Channel | `AUTO` / `1`…`13` | Cycle (circular, only when Hop=OFF) |
| Clear BL | — | **OK** to clear blacklist |

- **←/→** — change value
- **B** — back to Main

> **Note:** Selecting `Active` mode opens a confirmation dialog (Auto Active deauths APs with clients, TTL 5 min).

### Blacklist

- Shows SSID name if known, otherwise BSSID.
- **↑/↓** — scroll.
- **OK** — delete selected entry.
- **←** — clear entire blacklist.
- **B** — back to Main.

> **Blacklist = full ignore:** BSSID won't appear in AP list, won't be written to PCAP, won't be attacked.

### Captured HS

Shows APs with captured handshakes/PMKIDs:

| Tag | Meaning |
|---|---|
| `HS` | EAPOL handshake captured |
| `PK` | PMKID captured |
| `HS+PK` | Both captured |

- **↑/↓** — scroll.
- **OK** — select AP → Target screen (for attack).
- **B** — back to Main.

If empty: `No handshakes yet`.

### Log

Shows recent events (HS captures, errors, blacklist changes).

- **↑/↓** — scroll.
- **B** — back to Main.

---

## PCAP Workflow

### Where Files Are Stored

```
/ext/apps_data/gotchiflip/
├── blacklist.txt
└── pcap/
    ├── MyNetwork_05_12_2026_14_30.pcap    ← manual attack
    ├── auto_05_12_2026_15_00.pcap         ← Auto Active
    └── LabNet_05_12_2026_16_22.pcap       ← another attack
```

**Filename format:**
- Manual attack: `<SSID>_DD_MM_YYYY_HH_MM.pcap`
- Auto Active: `auto_DD_MM_YYYY_HH_MM.pcap`
- If the same minute collides, `_2`, `_3` is appended.
- Empty PCAPs (header only) are auto-deleted.

### Extract Hashes

```bash
# Convert PCAP to hc22000 format
hcxpcapngtool -o output.hc22000 MyNetwork_05_12_2026_14_30.pcap
```

### Crack with Hashcat

```bash
# WPA-PBKDF2 (mode 22000)
hashcat -m 22000 output.hc22000 wordlist.txt
```

---

## Blacklist Format

Stored on SD: `/ext/apps_data/gotchiflip/blacklist.txt`

```
aa:bb:cc:dd:ee:ff	MyNetwork
11:22:33:44:55:66	
```

Format: `<bssid>\t<ssid>` (tab-separated). SSID is optional (may be empty).

---

## Troubleshooting / FAQ

### `LINK` shows `----`

See [First Run & Link Troubleshooting](#first-run--link-troubleshooting).

### No APs in list

- Wait 5–10 seconds for scan.
- Check ESP32 serial monitor for errors.
- Ensure ESP32 is flashed and running (not in boot loop).

### Handshake not captured

- Ensure a client is connected to the target AP.
- Attack the AP to force reconnection (deauth).
- Check PCAP file in Wireshark — look for EAPOL frames.
- Verify with `hcxpcapngtool` on PC.

### Deauth not working

- **Auto Active** requires confirmation and TTL.
- **Manual attack** requires confirmation on the Confirm screen.
- ESP32 must be on the same channel as the target (done automatically).
- Some clients ignore unicast deauth; broadcast fallback is used.

### PCAP file is empty (24 bytes)

- Auto-deleted on next launch. If not, delete manually.
- Means no EAPOL or interesting beacons were captured.

### `ufbt: missing manifest (application.fam)`

Run `ufbt` from the `flipper_app/` directory, not the root:

```bash
cd flipper_app
..\..\.venv\Scripts\ufbt.exe build
```

### ESP32 resets during deauth

- Power issue: add 470–1000 µF capacitor on 3.3V line.
- Check wiring, especially GND.

---

## Known Limitations

- **2.4 GHz only** — 5 GHz not supported.
- **WPA3/SAE not attacked** — detected and labeled, but not cracked.
- **Capture only while FAP is open** — ESP32 has no buffer/storage.
- **Max UART frame: 512 bytes** — larger frames are dropped.
- **Deauth legality** — may be illegal in your jurisdiction.
- **PCAP timestamps** — depend on Flipper RTC accuracy.

---

## Legal Disclaimer

**This tool is for educational and authorized testing only.**

- Only use on **your own networks** or networks where you have **explicit written permission**.
- **Deauthentication attacks** may violate laws in your country/region.
- **Capturing handshakes** of networks you don't own or have permission to test is illegal.
- The authors **accept no liability** for misuse of this software.

By using this software, you agree to comply with all applicable laws and regulations.

---

## Credits & Links

- [Flipper Zero](https://flipperzero.one/)
- [Flipper Lab (apps)](https://lab.flipper.net/)
- [Momentum Firmware](https://github.com/Next-Flip/Momentum-Firmware)
- [hcxtools](https://github.com/ZerBea/hcxtools) — PCAP → hc22000 conversion
- [hashcat](https://hashcat.net/hashcat/) — WPA cracking

### Documentation

- [Changelog](CHANGELOG.md)
- [License](LICENSE)

---

## License

MIT License — see [LICENSE](LICENSE).

---

<!-- Russian summary for Russian-speaking users -->
<details>
<summary><b>Кратко на русском</b></summary>

**GotchiFlip** — связка Flipper Zero + ESP32-WROOM-32 для захвата WPA handshake и PMKID.

- **Подключение:** GPIO13/14 (Flipper) ↔ GPIO3/1 (ESP32), GND, 3.3V. USB ESP32 отключить.
- **Сборка ESP32:** `.\.venv\Scripts\pio.exe run -d firmware -e esp32dev`
- **Сборка FAP:** `cd flipper_app; ..\..\.venv\Scripts\ufbt.exe build`
- **Установка:** `/ext/apps/GPIO/pwnagotchi.fap` (каталог Flipper Lab кладёт в `GPIO`; вручную можно и в `GPIO/ESP`)
- **Режимы:** Off / Passive / Active. Атака через подтверждение, TTL 5 мин.
- **PCAP:** `/ext/apps_data/gotchiflip/pcap/`
- **Blacklist:** полное игнорирование BSSID.

</details>
