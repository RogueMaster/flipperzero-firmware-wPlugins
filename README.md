<h1 align="center">5Ghost WiFi Lab</h1>

<p align="center">
  <strong>Dual-band 2.4 + 5 GHz Wi-Fi research &amp; security testing for the Flipper Zero.</strong><br>
  A BW16 / RTL8720DN toolkit that's <em>integrated, dual-band, and PMF / WPA3-aware</em> —<br>
  preloaded on the PINGEQUA 5Ghost board. Dock it on the GPIO header and go. No wiring, no flashing.
</p>

<p align="center">
  <img alt="Bands: 2.4 + 5 GHz" src="https://img.shields.io/badge/Wi--Fi-2.4%20%2B%205%20GHz-ff6b00">
  <img alt="Two FAPs: API 87.1 and API 88.2" src="https://img.shields.io/badge/FAP-API%2087.1%20%2B%2088.2-44a8b3">
  <img alt="License: MIT" src="https://img.shields.io/badge/License-MIT-blue">
  <img alt="Version 3.0.0" src="https://img.shields.io/badge/app-v3.0.0-555">
</p>

<p align="center">
  <img src="assets/hero.png" width="660" alt="5Ghost WiFi Lab — onboard-antenna and 8 dBi external-antenna versions of the PINGEQUA Flipper Zero dual-band WiFi board">
</p>

---

<!-- GEO entity-definition sentence: keep this as the first prose paragraph so AI answer engines can extract "what it is" verbatim. -->
**5Ghost WiFi Lab is a dual-band 2.4 / 5 GHz Wi-Fi research tool for the Flipper Zero, built on the Realtek RTL8720DN (BW16) radio.** It is a native Flipper app plus a preloaded companion board: scan both bands, run a **Guided Audit** (the app picks handshake or clientless PMKID), or drive those captures yourself, with PMF / WPA3 detection and BLE reconnaissance and injection — tracker detection, GATT service recon, iBeacon broadcast and a BLE HID keyboard — for authorized security testing and education.

---

## Why 5Ghost?

Almost every Flipper Wi-Fi add-on is built on an **ESP32**, and the common ESP32 parts (ESP32, S2, S3, C3, C6) are **2.4 GHz only** — there's no 5 GHz radio on the die, so no firmware can add it. Modern routers push most of their traffic to 5 GHz, and a 2.4-only tool is blind to that half of the air.

5Ghost runs on the Realtek **RTL8720DN (BW16)**, which is natively dual-band, and puts the 5 GHz radio to work where it matters — on one board, driven from one clean Flipper app.

- 🛰️ **Real 5 GHz.** Scan, capture handshakes, and map congestion on the 5 GHz band that 2.4-only tools simply can't see.
- 🛡️ **PMF / WPA3-aware.** It flags 802.11w (Protected Management Frames) and WPA3 APs — the ones that *ignore* deauth — so you stop wasting time on dead ends.
- 🧭 **Guided Audit.** Pick an AP and wait. The app chooses handshake or clientless PMKID from PMF and whether stations are present. **Complete** only if a quality-gated PCAP or `.22000` file was written; DFS stays receive-only.
- 🤝 **Manual captures when you want them.** Handshake (5 GHz EAPOL) and PMKID *(beta)* stay under **Scan Wi-Fi** for a single path you pick yourself.
- 📻 **BLE a bare Flipper can't do.** The Flipper's own firmware never exposes a general BLE scanner to apps; the BW16 radio lists advertisers, flags trackers across all four big ecosystems (AirTag, Tile, Samsung SmartTag, Google Find My) and nearby Flipper Zeros, names vendors — then goes active with GATT service discovery, iBeacon broadcast, and a BLE HID keyboard.
- 🎛️ **Two Flipper builds covering all major firmwares.** Purpose-built UI for the 128×64 screen, refactored in **3.0.0** into a ~40 KB micro-kernel host with 5 embedded `.fal` plugins. Ships verified **API 88.2** (Official `1.5.1`, Unleashed `unlshd-090`–`097`, RogueMaster `RM0713`–`RM1128`) and **API 87.1** (Momentum `mntm-012`, Official `1.4.2`–`1.4.3`, Unleashed `unlshd-086`–`089`, RogueMaster `RM0620`–`RM0702`) packages.

---

## 🛒 Get the board

The **[5Ghost WiFi Devboard →](https://www.pingequa.com/products/flipper-zero-5ghost-bw16-external-antenna?utm_source=github&utm_medium=referral&utm_campaign=fz-bw16&utm_content=5ghost-wifi-lab-readme)** is a dual-band RTL8720DN (BW16) board, **preloaded with 5Ghost firmware**. Dock it on the Flipper GPIO header — no wiring, no flashing. Two antenna options:

| Variant | Best for |
|---|---|
| **Onboard antenna** | Compact and pocket-friendly — the PCB antenna keeps the same footprint as the Flipper. |
| **8 dBi external antenna** | Range — a high-gain dual-band antenna for long-range survey and capture. |

> ⚠️ **Designed for the PINGEQUA 5Ghost board.** Other BW16 / RTL8720DN boards ship different firmware, pinouts, and antennas — they are **not supported** and may not work.

---

## What it does

| | Feature | What it does |
|---|---|---|
| 📡 | **Dual-band scan** | Lists 2.4 **and 5 GHz** APs with signal, encryption, **precise PMF** (capable / required), **WPA3 detection**, same-SSID mesh markers, and the hardware vendor when the SD OUI table knows it. |
| 📊 | **Channel Map** | Congestion view across both bands with the least-busy channel highlighted — pick a clear channel, or find where the targets are. |
| 🧭 | **Guided Audit** | Pick an AP; the app chooses handshake or clientless PMKID from PMF and whether stations are present, then shows a short result. Complete only if a quality-gated PCAP or `.22000` file was written. DFS is receive-only (Unsupported). |
| 🤝 | **Capture Handshake** | Forces a reconnect and grabs the WPA/WPA2 4-way handshake, routed over **5 GHz** where it lands, written as a standard PCAP to the SD card. Drop it into hashcat (22000) or aircrack-ng. |
| 🎯 | **Clientless PMKID** *(beta)* | Captures a WPA/WPA2 **PMKID** via AUTHPROBE association — no client needed. On-device target picker across 2.4 + 5 GHz, a capture-quality gate, and export to `.22000` (hashcat mode 22000) + a `.json` record. |
| 👥 | **Station recon** | Lists clients associated to a chosen AP, with the vendor next to the MAC when it fits, then targeted **deauth** and focused handshake capture on that client (2.4 + 5 GHz). |
| 📻 | **BLE** | Passive BLE sweep with multi-round accumulation and cross-scan de-dup — lists advertisers with RSSI + **vendor**, flags **trackers across all four big ecosystems** (Apple AirTag, Tile, Samsung SmartTag, Google Find My) and **nearby Flipper Zeros**, per-device detail, CSV export, and save of one scanned advertisement. |
| 🔎 | **GATT Recon** | Actively connects to a chosen BLE device, enumerates its **GATT services**, and reads the **Device Information** profile (manufacturer / model / firmware) — detail passive scanning can't reach. |
| 🔵 | **iBeacon Spoof** | Broadcasts a spec-compliant Apple **iBeacon** with a UUID / major / minor you set (or a built-in demo identity), for a 30 / 60 / 120 s window — proximity-beacon and detector testing. |
| ⌨️ | **BadBLE HID** | Advertises a BLE **keyboard**; once the target pairs, types a keystroke payload — a built-in preset or your own script from the SD card, with manual start / stop / re-send. |
| 🪤 | **Evil Portal** | Captive-portal page for authorized testing — built-in pages, bundled demo portals, or **load your own HTML** from the SD card. Auto-opens on iOS. |
| 📶 | **Create AP · Multi-SSID Beacon** | Stand up a real joinable soft AP, or emit multiple named / multi-BSSID beacons for lab work and detector testing. |
| 🚫 | **PMF-aware Deauth** | Deauth on 2.4 + 5 GHz that **tells you** when a target is 802.11w / WPA3-protected (deauth-immune) instead of failing silently. **Select any mix of APs across different SSIDs from the scan list and deauth them together**, or hit every same-SSID mesh node in one pass from its detail page. |
| 💾 | **Evidence to SD** | Lab Profile scan sessions (`<scan_session_id>/session.json`, `scan.csv`, captures, PMKIDs, audits), credentials (`creds/`), BLE exports (`ble/`), and `bleadv.txt` save under `/ext/apps_data/5ghost_wifi_lab/` with atomic writes + on-screen save confirmation. |

---

## What makes it different

- **Real dual-band on one board.** 5 GHz isn't a checkbox — scan, Channel Map, handshake, PMKID *(beta)*, Guided Audit, and deauth all work on 5 GHz, not just 2.4.
- **A capture task, not two extra buttons.** **Guided Audit** picks handshake vs clientless PMKID from PMF and station presence, then a short result: Complete / Partial / Unsupported / Timeout / Blocked. Handshake and PMKID remain for manual use.
- **PMF / WPA3 awareness.** By parsing each beacon's RSN IE, it labels WPA3-SAE and 802.11w-required APs as **deauth-immune** up front — so you don't burn time attacking something that ignores you.
- **Clientless PMKID** *(beta).* Grabs a crackable PMKID via AUTHPROBE without waiting for a client to connect — with an on-device capture-quality gate before it claims success. Guided Audit can take this path when there are no stations (or PMF required).
- **BLE recon + injection a bare Flipper can't do.** Flipper's official firmware never exposes a general BLE scanner to apps ([issue #2906](https://github.com/flipperdevices/flipperzero-firmware/issues/2906), closed unimplemented); the BW16 lists every advertiser, flags trackers across all four big ecosystems (AirTag, Tile, Samsung SmartTag, Google Find My) and other Flipper Zeros, names vendors — then goes active with GATT service discovery, iBeacon broadcast, and a BLE HID keyboard.
- **Two FAP builds covering all major firmwares.** **3.0.0** ships verified **API 88.2** (Official `1.5.1` / `dev`, Unleashed `unlshd-090`–`097` / `dev`, RogueMaster `RM0713`–`RM1128` / `420`) and **API 87.1** (Momentum `mntm-012` / `dev`, Official `1.4.2`–`1.4.3`, Unleashed `unlshd-086`–`089`, RogueMaster `RM0620`–`RM0702`). All 224 host + embedded `.fal` symbols are audited across 19 upstream firmware versions (`0` missing, `0` disabled).
- **Browser-based recovery.** If the module firmware ever gets corrupted, it re-flashes from a desktop Chromium/Firefox browser over USB — no toolchain to install. See [flash.pingequa.com](https://flash.pingequa.com/devices/bw16-5ghost).

---

## Screens

| Home — recon | Scan Wi-Fi — tools |
|:---:|:---:|
| ![Home menu — Scan Wi-Fi, BLE, iBeacon, BadBLE](assets/screenshots/home.png) | ![Scan Wi-Fi tools — Channel Map, Guided Audit, Handshake, PMKID. This shot is the pre-2.7.8 home page; 2.7.8 keeps these four under Scan Wi-Fi.](assets/screenshots/home-capture.png) |
| **Scan** | **AP detail** |
| ![Scan list — lock, SSID, RSSI, mesh markers](assets/screenshots/scan-list.png) | ![AP detail — encryption, channel, band, MAC + Edit / Deauth / Evil](assets/screenshots/ap-detail.png) |
| **Channel Map** | **Guided Audit** |
| ![Channel Map — band congestion + best 2.4 / 5 GHz channels](assets/screenshots/channel-map.png) | ![Guided Audit AP picker](assets/screenshots/audit-pick.png) |
| **Audit running** | **Handshake picker** |
| ![Guided Audit run — PMKID path, Back=stop](assets/screenshots/audit-run.png) | ![Pick 5G AP for handshake](assets/screenshots/handshake-pick.png) |
| **BLE scan** | **BLE detail** |
| ![BLE scan — devices with vendor names and a tracker alert chip](assets/screenshots/ble-scan.png) | ![BLE device detail — kind, MAC, RSSI, vendor](assets/screenshots/ble-detail.png) |

---

## How it compares

5Ghost is a **preloaded board + native Flipper app**; the three tools below are **firmwares** you flash onto ESP32 hardware you supply. All are for authorized testing, and all are legitimate projects with active communities. Capabilities evolve fast — versions and sources are dated so you can re-check.

| Capability | **5Ghost** (RTL8720DN) | ESP32 Marauder | Bruce | GhostESP |
|---|:---:|:---:|:---:|:---:|
| Latest version *(2026-12-19)* | 3.0.0 | v1.18.0 | 1.16.1 | v2.2.1 |
| Radio | RTL8720DN **dual-band** | ESP32 ¹ | ESP32 ¹ | ESP32 ¹ |
| **5 GHz** scan | ✅ native | C5 hardware only ¹ | C5, experimental ¹ | C5 hardware only ¹ |
| 2.4 GHz toolkit | ✅ | ✅ mature | ✅ | ✅ |
| Guided capture (auto handshake / PMKID) | ✅ Guided Audit | — | — | — |
| Handshake → PCAP | ✅ *(5 GHz routed)* | ✅ | ✅ | ✅ |
| **Clientless** PMKID *(self-associate)* | ✅ beta ² | — passive / deauth ² | — none ² | — passive ² |
| PMF / WPA3 deauth-immunity flagged | ✅ | — | — | ✅ *(on C5 / C6)* |
| BLE scan + tracker / Flipper detect | ✅ | ✅ | ✅ | ✅ |
| Native Flipper app | ✅ purpose-built | via companion FAP | — standalone (M5 / CYD) | ✅ companion app |
| Ships preloaded, no flashing | ✅ | — | — | — |
| License | app MIT · fw closed | MIT | AGPL-3.0 | GPL-3.0 |

¹ **The 5 GHz reality (2026).** The classic ESP32 / S2 / S3 / C3 / C6 have no 5 GHz radio, so on that hardware Marauder, Bruce and GhostESP are 2.4 GHz only. Since Espressif's dual-band **ESP32-C5** (Wi-Fi 6, 2024), these firmwares can reach 5 GHz **on C5 boards** — GhostESP documents C5 5 GHz scan + deauth, and Marauder runs on C5 modules like Apex 5 — but 5 GHz *attacks* are early, with deauth crashes / no-ops tracked in their own issue trackers. There are also add-on RTL8720DN modules (e.g. Double Barrel 5G) that reach 5 GHz with the **same chip 5Ghost uses**. **5 GHz is no longer unique to any one tool** — 5Ghost's focus is 5 GHz link *reliability* + PMF awareness on native dual-band hardware, not chip exclusivity.

² **PMKID nuance.** Marauder and GhostESP *can* obtain a PMKID, but by passive sniffing or by deauthing an existing client — not by self-associating to the AP; Bruce has no dedicated PMKID feature. 5Ghost's **clientless** PMKID actively associates (AUTHPROBE) to elicit the AP's PMKID with no client present. It is marked **beta**.

**Baselines.** A **bare Flipper Zero** has no Wi-Fi radio at all (Wi-Fi needs an add-on board), and its official firmware doesn't expose a general BLE scanner to apps. The official **Flipper Wi-Fi Dev Board** is an **ESP32-S2** (2.4 GHz only) that ships as a wireless debugger and runs Marauder only after you flash it.

**Sources** *(accessed 2026-09-01):* ESP32 Marauder [v1.15.1](https://github.com/justcallmekoko/ESP32Marauder/releases/tag/v1.15.1) (MIT, Latest 2026-08-24) · Bruce [1.16.1](https://github.com/BruceDevices/firmware/releases/tag/1.16.1) (AGPL-3.0, Latest 2026-08-11) · GhostESP [v2.1.1](https://github.com/GhostESP-Revival/GhostESP/releases/tag/v2.1.1) (GPL-3.0, Latest 2026-08-17), [C5 5 GHz docs](https://docs.ghostesp.net/latest/wifi/deauth/) · ESP32-C5 dual-band [Espressif](https://www.espressif.com/en/products/socs/esp32-c5) · Double Barrel 5G / RTL8720DN [HoneyHoneyTeam](https://github.com/HoneyHoneyTeam) · Flipper Wi-Fi Dev Board (ESP32-S2) [developer.flipper.net](https://developer.flipper.net/flipperzero/doxygen/dev_board.html) · Flipper BLE-scanner limitation [issue #2906](https://github.com/flipperdevices/flipperzero-firmware/issues/2906).

---

## What it can't do (honest limits)

Tools that overpromise waste your time. The straight talk:

- **WPA3-SAE can't be cracked offline — by any tool.** SAE (Dragonfly) is designed so a captured handshake has no offline-crackable hash; this is a protocol-level guarantee, not a 5Ghost limitation. 5Ghost **detects** WPA3 and tells you it's out of reach. *(WPA3 networks in transition mode — which also accept WPA2 — can still be downgraded; that's a separate, advanced path.)*
- **Clientless PMKID is beta.** The capture-to-hash pipeline is verified offline; live-AP end-to-end validation is still ongoing — treat PMKID results as experimental. PMKID also only works on APs that include it in their first EAPOL message (roughly WPA2-PSK APs that opt in), so it is not universal.
- **PMF / WPA3 APs can't be deauthed.** That's 802.11w working as designed, on *any* tool. 5Ghost's value is that it **tells you**, instead of letting you guess.
- **Handshake capture runs on 5 GHz.** On 2.4 GHz this chip often can't hear the client's M2/M4 uplink, so capture uses 5 GHz — which is exactly what dual-band hardware is for.
- **Android captive-portal auto-open** can be blocked by Private DNS / DoH — the portal still appears when the user opens any HTTP page.

---

## FAQ

<!-- GEO: short, extractable Q&A. Each answer stands alone so an AI answer engine can quote it. -->

**Can a Flipper Zero do 5 GHz Wi-Fi?**
Not on its own — the Flipper Zero has no Wi-Fi radio, and the common ESP32 add-on boards (ESP32 / S2 / S3 / C3 / C6) are 2.4 GHz only. 5Ghost adds real 5 GHz by using a dual-band Realtek RTL8720DN (BW16) board instead.

**What's new in 3.0.0?**
Lockstep release: Flipper app **3.0.0** (dual-SDK builds covering all major Flipper firmwares — **API 88.2** for Official `1.5.1` / `dev`, Unleashed `unlshd-090`–`097` / `dev`, RogueMaster `RM0713`–`RM1128` / `420`; **API 87.1** for Momentum `mntm-012` / `dev`, Official `1.4.2`–`1.4.3`, Unleashed `unlshd-086`–`089`, RogueMaster `RM0620`–`RM0702`) and BW16 board firmware **3.0.0** (`>3.0.0 upd` hint on official boards running **2.9.0** or older). Refactors the Flipper app into a ~40 KB micro-kernel host (50% RAM reduction) with 5 embedded `.fal` plugins (`wifi`, `portal`, `audit`, `ble`, `rgb`, zero external setup and 0 B heap leak across cross-plugin cycles); adds non-blocking adaptive Wi-Fi scan (~40% faster, live progress, instant `Back` cancel), Wi-Fi 5/6 (`802.11ac/ax`) / `80MHz` / `802.1X` / `WPS` tags, shared `512 B × 16` handshake capture pool with dedup ring and auto-save haptic completion, 3-in-1 RF Geiger **Signal Radar** (10 Hz RSSI waveform, Max-Hold, audio/vibro/RGB cadence, Home and detail shortcuts), live Evil Portal funnel dashboard (`Clients / Opened / Submitted`, 4-slot HTTP, `POST` capture, DHCP Option 114), and symmetric `<hidden>` AP detail controls (`◀ Radar ◎ Deauth STA ▶`) with live `Hits / SAQ` telemetry.

**What's new in 2.9.0?**
Lockstep release: Flipper app **2.9.0** and BW16 board firmware **2.9.0**. Upgrades **Settings → RGB LED** to **RGB Pro** optical telemetry (7 themes including `Tactical` low-glare limiter and `Stealth` blackout, `Action FX`, 3-slot `Custom Colors` with 16 presets + `#RRGGBB` hex input, `Live Showcase`, and full-scene Flipper LED sync), plus SD OUI vendor lookup (`oui.txt`) across scan rows, station lists, and AP detail cards; Handshake / PMKID picker cursor restore (#8); Scan AP list wrapping (#9); slower two-end SSID marquee (#10); signal-sorted PMKID picker (#16); `creds/` and `ble/` subfolders; Lab Profile session grouping (`<scan_session_id>/`); and About board status / UID badge.

**What's new in 2.8.0?**
Both the Flipper app and board firmware advance to **2.8.0**. Adds **Settings → RGB LED** (themes, brightness, reactive feedback, and Flipper LED sync), multi-round Wi-Fi scan merge and region settings, hardware auth / UID display in **About**, and hardened Flipper memory/teardown stability. Reflash the board at [flash.pingequa.com](https://flash.pingequa.com/devices/bw16-5ghost) to unlock all 2.8.0 board features.

**Board firmware 3.0.0 (current)**
**3.0.0** is the current board firmware on [flash.pingequa.com](https://flash.pingequa.com/devices/bw16-5ghost). It unlocks **Signal Radar** (`R` capability, 10 Hz Wi-Fi AP / STA / BLE RSSI tracking), non-blocking adaptive dual-band scan (`SCANPROG:`), Wi-Fi 5/6 / `80MHz` / `802.1X` / `WPS` IE parsing, shared `512 B × 16` handshake capture pool, 4-slot Evil Portal funnel telemetry (`POST` + DHCP Option 114), and live deauth `Hits / SAQ` counts on top of **2.9.0** RGB Pro (`P`) and BLE advertisement replay (`2.7.4+`). Boards on **2.9.0** or older remain compatible and gracefully hide `3.0.0`-only features. The Flipper app does not reflash the board.

**What's new in 2.7.8?**
Install the Flipper app **2.7.8** from [GitHub Releases](../../releases). **Scan Wi-Fi** opens a menu and does not scan. **Scan now** runs the passive sweep. After that scan, **AP list N** reopens the list. Channel Map, Guided Audit, Handshake, and PMKID are on this menu. That app works on board firmware 2.7.3. Replaying a saved BLE advertisement needs board firmware **2.7.4**.

**What's new in 2.7.7?**
Install the Flipper app **2.7.7** from [GitHub Releases](../../releases). A long Wi-Fi name scrolls on the selected scan row and on the access-point detail title. BLE can save one scanned advertisement. Replaying it needs board firmware **2.7.4**. This app release does not reflash the board.

**What's new in 2.7.6?**
Captures save under `/ext/apps_data/5ghost_wifi_lab/` (existing files are moved on launch). The About page links to this GitHub repository. That change is included in 2.7.7; there is no separate 2.7.6 download. Firmware stays 2.7.3.

**What's new in 2.7.4?**
The Flipper app adds **Guided Audit** on the main menu. Firmware stays 2.7.3 — update the app from [Releases](../../releases); you do not need to reflash the board. Full steps: [How to run a guided audit](#how-to-run-a-guided-audit).

**What's new in 2.7.3?**
Passive scan now covers 2.4 GHz channels 1–13 and 5 GHz 20 MHz channels 36–48, 52–64, 100–144, 149–165, so EU 5 GHz APs on DFS and channel 165 show up in the list. Transmit (deauth / AP / beacon / handshake / PMKID) stays off DFS — those channels are receive-only. Channel 14 is not included (Japan 802.11b-only; EU 2.4 GHz is 1–13). **Update both the board firmware and the Flipper app** — the 2.7.1 app can time out on the longer scan.

**How do I run a guided audit?**
Open **Scan Wi-Fi → Guided Audit**, pick an AP, wait. The app chooses handshake or clientless PMKID from PMF and whether stations are present. Complete only if a quality-gated PCAP or `.22000` file was written. DFS channels are receive-only (Unsupported). Update the Flipper app from GitHub Releases; firmware 2.7.3 is enough. Full steps: [How to run a guided audit](#how-to-run-a-guided-audit).

**How do I read Channel Map?**
Open **Scan Wi-Fi → Channel Map**. Bars are AP counts per channel; Left/Right pans. Footer is **Best 2.4G** (among 1 / 6 / 11) and **5G** (least-busy 5 GHz channel actually seen). With no finished scan the screen says to run Scan first. Full steps: [How to read Channel Map](#how-to-read-channel-map).

**How do I deauth more than one AP?**
In the scan list, **Left** ticks APs (any mix of SSIDs). **Left-long** deauths every ticked AP together. From an AP detail page, **OK** deauths every same-SSID mesh node. Full steps: [How to scan, deauth, and list stations](#how-to-scan-deauth-and-list-stations).

**How do I spoof an iBeacon?**
Open **iBeacon Spoof**, pick 30 / 60 / 120 s, enter UUID / major / minor (or keep the demo identity). The radio stops itself when the window ends. Full steps: [How to spoof an iBeacon](#how-to-spoof-an-ibeacon).

**How does BadBLE HID work?**
Open **BadBLE HID**, pick a built-in payload or a `.txt` from the SD card, pick duration, Start. Pair the Flipper as a BLE keyboard; it types once the host enables the keyboard report. Full steps: [How to use BadBLE HID](#how-to-use-badble-hid).

**What's the difference between Send Beacon and Create AP?**
**Send Beacon** only broadcasts names — phones see SSIDs they cannot join. **Create AP** starts a real joinable access point, optionally with a captive portal. Full steps: [How to send beacons vs create an AP](#how-to-send-beacons-vs-create-an-ap).

**How do I capture a WPA handshake / EAPOL?**
Open **Scan Wi-Fi → Handshake**, pick a **5 GHz WPA2** AP, reconnect a client when the screen says so, then Back to save the PCAP under `/ext/apps_data/5ghost_wifi_lab/`. Full steps: [How to capture handshake and PMKID](#how-to-capture-handshake-and-pmkid).

**What is clientless PMKID capture?**
It grabs a WPA/WPA2 PMKID by associating to the AP (AUTHPROBE) instead of waiting for a client's 4-way handshake, then exports a hashcat-mode-22000 file. It's marked **beta** — the capture-to-hash path is verified offline, but live-AP end-to-end validation is ongoing. Full steps: [How to capture handshake and PMKID](#how-to-capture-handshake-and-pmkid).

**How do I capture a PMKID?**
Open **Scan Wi-Fi → PMKID**, pick a WPA2 AP (any band), wait a few seconds. Only **Valid PMKID** writes a `.22000` file. It is still beta. Full steps: [How to capture handshake and PMKID](#how-to-capture-handshake-and-pmkid).

**Can 5Ghost crack WPA3?**
No — and neither can any other tool offline. WPA3-SAE is designed so a captured handshake has no offline-crackable hash. 5Ghost detects WPA3 / PMF and tells you it's out of scope rather than pretending otherwise.

**Can a bare Flipper Zero scan Bluetooth LE?**
No. Flipper's official firmware doesn't expose a general BLE scanner to third-party apps (feature request #2906 is closed, unimplemented). 5Ghost's BW16 radio does the BLE sweep — listing advertisers, flagging trackers across all four big ecosystems (Apple AirTag, Tile, Samsung SmartTag, Google Find My) and other Flipper Zeros, and naming vendors. It can also actively connect for GATT recon, broadcast an iBeacon, and act as a BLE HID keyboard.

**Which Flipper firmware does it need?**
Two **3.0.0** packages on [GitHub Releases](../../releases) — match your firmware version:

- **API 88.2** (`5ghost_wifi_lab-official-api88.2.fap`) — **Official `1.5.1` / `dev`** (API `88.2`–`88.5`), **Unleashed `unlshd-090` – `unlshd-097` / `dev`** (API `88.2`–`88.39`), and **RogueMaster `RM0713` – `RM1128` / `420`** (2026-07-14+, API `88.0`–`88.37`).
- **API 87.1** (`5ghost_wifi_lab-momentum-api87.1.fap`) — **Momentum `mntm-012` / `dev`** (API `87.1`), **Official `1.4.2` – `1.4.3`** (API `87.1`), **Unleashed `unlshd-086` – `unlshd-089`** (API `87.6`–`87.8`), and **RogueMaster `RM0620` – `RM0702`** (API `87.3`–`87.10`).

Older API `86.0` firmwares (such as Momentum `mntm-011` and earlier, Official `1.3.x`, or Unleashed `<= unlshd-085`) are not supported — please update your Flipper firmware first. Both builds share identical features and bundle all 5 `.fal` plugins inside the single `.fap` file.

**Does 5Ghost work on any BW16 board?**
It's designed for the PINGEQUA 5Ghost board, which ships preloaded with matching firmware, pinout, and antenna. Other BW16 / RTL8720DN boards are not supported and may not work.

---

## Compatibility

Two **3.0.0** `.fap` builds (verified against 19 upstream firmware symbol tables — `0` missing / `0` disabled symbols across host + all 5 embedded `.fal` plugins; checked 2026-12-19):

| Asset | Build API | Supported Flipper firmware versions | Firmware API range |
|---|---|---|---|
| `5ghost_wifi_lab-official-api88.2.fap` | `88.2` | **Official** `1.5.0-rc` – **`1.5.1`** / `dev`<br>**Unleashed** **`unlshd-090` – `unlshd-097`** / `dev`<br>**RogueMaster** **`RM0713` – `RM1128`** (2026-07-14+) / `420` | `88.0` – `88.39` |
| `5ghost_wifi_lab-momentum-api87.1.fap` | `87.1` | **Momentum** **`mntm-012`** / `dev`<br>**Official** **`1.4.2` – `1.4.3`**<br>**Unleashed** **`unlshd-086` – `unlshd-089`**<br>**RogueMaster** **`RM0620` – `RM0702`** (2026-06 – 2026-07-02) | `87.1` – `87.10` |

> **Older API `86.0` firmwares** (Momentum `mntm-011` or older, Official `1.3.x`, Unleashed `<= unlshd-085`) are unsupported — update Flipper firmware to an API 87 or API 88 release above before installing.

It's a companion app **for Flipper Zero**, designed for the PINGEQUA 5Ghost dual-band board (RTL8720DN / BW16) over the GPIO UART.

---

## Install

1. Download the **3.0.0** `.fap` matching your Flipper firmware version from [**Releases**](../../releases) (or install directly from your browser with auto-detection at [flash.pingequa.com](https://flash.pingequa.com/devices/flipper-pingequa)):
   - Official `1.5.1+`, Unleashed `unlshd-090`–`097`, or RogueMaster `RM0713`–`RM1128` — `5ghost_wifi_lab-official-api88.2.fap` (API 88.2)
   - Momentum `mntm-012`, Official `1.4.2`–`1.4.3`, Unleashed `unlshd-086`–`089`, or RogueMaster `RM0620`–`RM0702` — `5ghost_wifi_lab-momentum-api87.1.fap` (API 87.1)
2. Copy it to your Flipper SD card under `/ext/apps/GPIO/`. (All 5 `.fal` plugins are embedded inside the single `.fap` — no extra files to copy.)
3. Dock your PINGEQUA 5Ghost board and open **Apps → GPIO → 5Ghost WiFi Lab**.

The board ships **preloaded**. Latest board firmware is **3.0.0**. Guided Audit still runs on **2.7.3**; app **3.0.0** shows the update hint (`>3.0.0 upd` in **About**) on an official board running **2.9.0** or older. Replaying a saved BLE advertisement needs **2.7.4+**, base **Settings → RGB LED** needs **2.8.0+**, **RGB Pro** needs **2.9.0+**, and **Signal Radar**, adaptive scan progress, Wi-Fi 5/6 badges, and the live Evil Portal funnel need **3.0.0**. Update at [flash.pingequa.com](https://flash.pingequa.com/devices/bw16-5ghost) (picker **3.0.0**).

---

## How to run a guided audit

**Start here for a capture.** Pick an AP and wait. The app chooses handshake or clientless PMKID from PMF and whether stations are present. Handshake and PMKID stay under Scan Wi-Fi if you want to run one path yourself — [steps below](#how-to-capture-handshake-and-pmkid).

Only test networks you **own** or have **written permission** to test.

1. **Apps → GPIO → 5Ghost WiFi Lab → Scan Wi-Fi → Guided Audit**. Needs app **3.0.0** (or 2.7.8+) from [GitHub Releases](../../releases); firmware **2.7.3** or later is enough (board firmware **3.0.0** enables Signal Radar, adaptive scan, Wi-Fi 5/6 telemetry, live Evil Portal funnel, and RGB Pro).
2. Wait for the scan if the list is empty. The list is titled **Pick AP (audit)** and includes **both bands**. DFS rows are selectable. **Rescan** repeats the sweep.

   ![Pick AP (audit)](assets/screenshots/audit-pick.png)
3. Pick the AP. Do not pick Handshake vs PMKID yourself.
4. Wait. The screen shows `STA` / `HS` / `PMKID`, then a short result. **Back** stops.

   ![Guided Audit running](assets/screenshots/audit-run.png)

| Screen | Meaning |
|---|---|
| **Complete** | A quality-gated `capture_*.pcap` or `pmkid_*.22000` was written, plus `audit_*.json` |
| **Partial** | Metadata only — not a crackable capture |
| **Unsupported** | Channel is receive-only (DFS / non-TX). Nothing was transmitted |
| **Timeout** | Scan, station sweep, or capture did not finish |
| **Blocked** | PMF / AP policy refused the path |

Files land under `/ext/apps_data/5ghost_wifi_lab/` with the same session id. Complete is the only success word — a progress counter is not Complete.

The PMKID branch is still **beta** (same limits as Capture PMKID). Pure WPA3-SAE has no offline-crackable hash.

## How to capture handshake and PMKID

These are **two different tools**. Handshake captures the WPA/WPA2 4-way EAPOL exchange from a reconnecting client. PMKID *(beta)* makes the board associate itself and pulls a PMKID from EAPOL message 1 — no client required.

Only test networks you **own** or have **written permission** to test.

### Capture Handshake (EAPOL 4-way)

This is the stable path.

1. **Apps → GPIO → 5Ghost WiFi Lab → Scan Wi-Fi → Handshake.**
2. Wait for the scan. The list is titled **Pick 5G AP (handshake)** — 2.4 GHz rows are hidden because this radio often cannot hear the client's M2/M4 uplink on 2.4 GHz.

   ![Pick 5G AP (handshake)](assets/screenshots/handshake-pick.png)
3. Pick a **5 GHz WPA2** AP. Skip pure WPA3-SAE. APs tagged **P!** (PMF required) ignore deauth, so they usually will not yield a handshake this way.
4. Keep a phone or other client associated to that network. If the screen says **Reconnect a client**, reconnect it.
5. Watch `EAPOL:N` climb. When you see **Valid M1M2** or **Valid M2M3**, press **Back** to stop and save.
6. Files land on the Flipper SD under `/ext/apps_data/5ghost_wifi_lab/`:
   - `capture_<session>.pcap` — written only when the capture is valid
   - `capture_<session>.json` — metadata sidecar
7. On a computer, open the PCAP in Wireshark (`eapol` filter), or convert with `hcxpcapngtool` and crack with `hashcat -m 22000`.

If nothing lands: no client on the AP, too far, WPA3 / PMF-required, or you left before a valid pair.

### Capture PMKID *(beta, clientless)*

Still **beta** — the capture-to-hash path is verified; treat live-AP results as experimental.

1. **Apps → GPIO → 5Ghost WiFi Lab → Scan Wi-Fi → PMKID.**
2. The list is titled **Pick AP (PMKID)** and includes **both bands**.
3. Pick a **WPA2-PSK** (or WPA2/WPA3 transition) AP. Pure WPA3-SAE has no offline-crackable hash.
4. Leave it. A run finishes in a few seconds. No client needed.
5. Only **Valid PMKID** writes a hash file:
   - `pmkid_<session>.22000` — one hashcat `WPA*01` line, only on Valid
   - `pmkid_<session>.json` — written for every outcome
6. Crack: `hashcat -m 22000 pmkid_<session>.22000 wordlist.txt`

| Screen | Meaning |
|---|---|
| **Valid PMKID** | Hash written — crack it |
| **Duplicate** | Already captured this BSSID this session |
| **Wrong target** | Reply was not for the AP you picked — retry |
| **AP refused** | Auth/assoc rejected — try handshake instead |
| **No response** | Timed out — move closer, rescan |
| **No PMKID (unfit AP)** | AP answered but M1 has no usable PMKID. Roughly 10–20% of WPA2 APs do this. That is the AP, not a bug. |

PMKID does **not** write a PCAP. If you want EAPOL frames in Wireshark, use **Capture Handshake**.

## How to scan, deauth, and list stations

1. Open **Scan Wi-Fi**. This menu does not scan. **Scan now** runs a passive dual-band sweep, then the list. After that scan, **AP list N** reopens the same list and does not scan. The selected row scrolls a long name. Any other row that does not fit ends with `...`. Short names and `<hidden>` stay as they are. A known vendor is drawn in front of the signal when the row has room.
2. **OK** opens AP detail (encryption, channel, band, MAC, vendor when known). The detail title scrolls when the name does not fit.
3. On the detail page: **Left** = Edit attack options · **OK** = Deauth / Stop (every same-SSID mesh node) or **RX only** on DFS · **Right** = Evil Portal on that AP · **Down** = station list (`STASCAN`).
4. On the station list, the row is the client MAC plus the vendor when both fit. **OK** deauths **that one client** (not a broadcast). DFS is still receive-only.
5. Back on the scan list: **Left** ticks APs across SSIDs · **Left-long** deauths every ticked AP together · **Right** re-scans in place · **Back** while a multi-deauth is running stops it.

PMF-required / WPA3 APs ignore deauth. The app flags them instead of failing silently.

### OUI vendor names

Scan rows, the station list, and the AP detail card look up the first three MAC octets in `/ext/apps_data/5ghost_wifi_lab/oui.txt`. The repo copy is `fap/files/oui.txt`. On launch the app copies that asset onto the SD path when the file is not already there. Edit the SD file, then restart the app. The table is display-only.

One record per line: `OUI vendor`. The OUI is six hex digits, with or without colons (`14:CC:20` or `14CC20`). A full MAC is accepted and only the first three octets are used. `#` starts a comment. The vendor is printable ASCII; 12 characters are kept. The loader reads at most 32KB and keeps the first 384 records. A later line with the same OUI replaces the name. An unknown prefix shows nothing. If the file is missing or unreadable, the lists still show the SSID and MAC.

The starter file is a curated 24-bit subset, not the full IEEE registry. Source: Wireshark `manuf`, fetched 2026-10-21 from <https://www.wireshark.org/download/automated/data/manuf> (file header: TShark 5.1.0rc0-112-g8594a9a0).

## How to read Channel Map

Uses the last finished **Scan Wi-Fi** list (no extra radio command). With no finished scan the screen says to run Scan first.

1. Open **Scan Wi-Fi → Channel Map**. Header is AP count. Each bar is how many APs sit on that channel.
2. **Left / Up** pans toward 2.4 GHz; **Right / Down** pans into 5 GHz (`>` when more channels are off-screen).
3. Footer: **Best 2.4G** among channels **1 / 6 / 11** (fewest overlapping neighbours); **5G** is the least-busy 5 GHz channel **actually seen**.
4. DFS channels can appear here (receive-only). Transmit tools will not use them.

![Channel Map](assets/screenshots/channel-map.png)

## How to use BLE and GATT recon

A bare Flipper cannot run a general BLE scanner. This path uses the BW16. The home item is **BLE**. Opening it does not scan.

1. Open **BLE**.
2. **Scan nearby** clears the list and runs one sweep. After that sweep, **Nearby n** opens the same list and does not scan. **Saved** opens the library and does not scan.
3. On the device list: name or MAC, RSSI, vendor. `!Track N` means Find My / AirTag / Tile / SmartTag / FMDN hits this round. **OK** opens device detail. **Right** runs another sweep and merges it into the same list (de-dup by MAC). **Left** has no filter.
4. On detail: **OK** = GATT recon (connect, list known services, read Device Information) · **Right** = raw advert bytes.
5. CSV lands under `/ext/apps_data/5ghost_wifi_lab/ble/` after a successful scan.

GATT needs a connectable peripheral. `Not connectable` / `Discovery timeout` means the device refused or went away — that is not a crash.

## How to save a BLE advertisement

Saving uses this app (2.7.7 or later). It does not need new board firmware.

1. Open **BLE → Scan nearby** and wait for the list. **Nearby n** reopens that list.
2. **OK** on a device, then **Right** for the raw bytes.
3. **OK** saves. The screen says **Saved**. The file is `/ext/apps_data/5ghost_wifi_lab/bleadv.txt`.

To replay later: **BLE → Saved**, pick one entry, then **30 / 60 / 120** seconds. The board sends those saved bytes from its own address and does not accept a connection. **Back** leaves Replay TX and stops the broadcast.

Replay needs board firmware **2.7.4** or later. On **2.7.3** that page shows **Firmware too old**. Reflash at [flash.pingequa.com](https://flash.pingequa.com/devices/bw16-5ghost). Saving still works on 2.7.3, and the app does not reflash the board.

## How to spoof an iBeacon

Authorized detector testing only.

1. Open **iBeacon Spoof**.
2. Pick **30 / 60 / 120 sec**.
3. Enter a 16-byte UUID + 2-byte major + 2-byte minor, or keep the built-in demo identity.
4. The board broadcasts a spec-compliant Apple iBeacon for that window, then stops itself. **Back** leaves the status screen; the firmware already ended the advert when time is up.

## How to use BadBLE HID

Authorized pairing tests only. The built-in payloads are a short demo line and a banner — not attack scripts.

1. Open **BadBLE HID**.
2. **Payload**: `Demo text`, `Banner`, or **Custom (SD)** (a `.txt` from the SD card, max 512 bytes).
3. **Duration**: 30 / 60 / 120 s.
4. **Start**. The Flipper advertises a BLE keyboard.
5. On the target, pair it. Typing starts when the host enables the keyboard report (CCCD). The run screen counts injects; **OK** after finish starts another window.

If nothing types: the host never completed pairing / HID notifications. Back, pair again, Start.

## How to send beacons vs create an AP

**Send Beacon** is broadcast-only. Phones see SSIDs they **cannot join**.

1. Open **Send Beacon**.
2. **Custom AP Beacon** — one SSID you type (screen says `Broadcast only - not joinable`).
3. **Random AP Beacon** / **Ghost AP Beacon** — flood many fake names until **Back** (sends STOP).

**Create AP** is a real joinable soft-AP, optionally with a captive portal.

![Create AP](assets/screenshots/create-ap.png)

1. Open **Create AP**. Set **AP Name**, security / password, **Channel** (TX table only — not DFS), **Portal Type**.
2. **Load Custom Portal** / **Portal File** uploads HTML from the SD card. Custom will not Start until the upload ACKs.
3. **Start**. Clients can associate. Submitted credentials show on screen and save under `/ext/apps_data/5ghost_wifi_lab/creds/`.
4. From an AP **detail** page, **Right (Evil)** runs a portal using that AP's name — same idea, cloned SSID.

iOS usually auto-opens the portal. Android may need an HTTP page if Private DNS / DoH is on.

### Missing menu items

If **Guided Audit** is missing under **Scan Wi-Fi**, the Flipper is still on app 2.7.3 or older — install the **3.0.0** `.fap` from [Releases](../../releases). If **Handshake** / **PMKID** / **Guided Audit** are all missing there, reflash the board from [flash.pingequa.com](https://flash.pingequa.com/devices/bw16-5ghost). If **Signal Radar** / **iBeacon Spoof** / **BadBLE HID** / **BLE** / **Create AP** / **RGB LED** are missing, the board firmware is too old (or unauthenticated `Unofficial`) — check **About** page 4 (`>3.0.0 upd`) and update via the flasher (picker **3.0.0**).

---

## Legal

For **authorized testing and education only.** Only test networks and devices you **own** or have **explicit written permission** to test. You are responsible for complying with all applicable laws and radio regulations (e.g. **FCC Part 15** in the US). "Flipper Zero", "ESP32", "ESP32 Marauder", "Bruce", "GhostESP" and other names are referenced for compatibility and comparison only; PINGEQUA is independent and not affiliated with or endorsed by their respective owners. Provided **as-is, with no warranty.**

---

## License &amp; credits

The Flipper app is distributed as a compiled `.fap` under the **MIT License** (see [LICENSE](LICENSE)). Third-party attributions are in [NOTICE.md](NOTICE.md).

<p align="center">
  <sub><strong>PINGEQUA</strong> · <a href="https://www.pingequa.com/?utm_source=github&utm_medium=referral&utm_campaign=brand&utm_content=5ghost-wifi-lab-readme">pingequa.com</a></sub>
</p>
