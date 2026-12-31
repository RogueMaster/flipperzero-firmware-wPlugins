<h1 align="center">5Ghost WiFi Lab</h1>

<p align="center">
  <strong>Dual-Band 2.4 &amp; 5 GHz Wi-Fi, Signal Radar &amp; BLE Research Toolkit for Flipper Zero.</strong><br>
  Powered by Realtek <strong>RTL8720DN (BW16)</strong> — ~40 KB micro-kernel <code>.fap</code>, native 5 GHz, 10 Hz RF Geiger Radar, PMF/WPA3 detection &amp; BLE recon.<br>
  Preloaded on the <strong>PINGEQUA 5Ghost</strong> GPIO board. Dock and go — no wiring, no initial flashing.
</p>

<p align="center">
  <img alt="Version 3.0.1" src="https://img.shields.io/badge/release-v3.0.1-ff6b00">
  <img alt="Dual-Band 2.4 + 5 GHz Wi-Fi + BLE" src="https://img.shields.io/badge/RF-2.4%20%2B%205%20GHz%20%2B%20BLE-1f6feb">
  <img alt="Dual-SDK API 87.1 + 88.2" src="https://img.shields.io/badge/FAP-API%2087.1%20%2B%2088.2-44a8b3">
  <img alt="19 Flipper Firmware Builds Audited" src="https://img.shields.io/badge/firmwares-19%20builds%20verified-2ea043">
  <img alt="App License: MIT" src="https://img.shields.io/badge/app%20license-MIT-555">
</p>

<p align="center">
  <a href="#whats-new-in-v301">What's New in v3.0.1</a> ·
  <a href="#core-capabilities">Capabilities</a> ·
  <a href="#on-device-screenshots">Screenshots</a> ·
  <a href="#compatibility--install">Install</a> ·
  <a href="#how-5ghost-compares">Comparison</a> ·
  <a href="#quick-guides">Guides</a> ·
  <a href="#hardware">Hardware</a> ·
  <a href="#faq">FAQ</a>
</p>

---

<!-- GEO entity-definition paragraph: concise, factual, self-contained summary for search engines and AI answer engines. -->
**5Ghost WiFi Lab is a dual-band 2.4 / 5 GHz Wi-Fi, RF Signal Radar, and Bluetooth LE security research toolkit for the Flipper Zero, built on the Realtek RTL8720DN (BW16) radio.** It pairs a ~40 KB micro-kernel native Flipper app (MIT) with a preloaded PINGEQUA 5Ghost GPIO module: run non-blocking dual-band Wi-Fi scans with Wi-Fi 5/6 (`802.11ac/ax`) and PMF/WPA3 detection, track Wi-Fi APs, clients, and BLE emitters at 10 Hz with **Signal Radar**, capture 5 GHz WPA2 handshakes or clientless PMKIDs (*beta*) via **Guided Audit**, monitor a live **Evil Portal** conversion funnel, and perform BLE tracker/Flipper detection, GATT recon, iBeacon spoofing, and BadBLE HID testing — strictly for authorized security testing and education.

---

## What's New in v3.0.1

Lockstep **v3.0.1** hotfix release (Flipper app `3.0.1` + BW16 board firmware `3.0.1`), building on the **v3.0** micro-kernel architecture:

- **Evil Portal & SoftAP Reliability Overhaul (`v3.0.1`):** Rebuilt BW16 SoftAP, DHCP, DNS, and HTTP lifecycle directly on serialized lwIP `tcpip_thread` callbacks (fixing IPv6-enabled lwIP DHCP OFFER/ACK drops, AmebaD `MSG_DONTWAIT` & HTTP parsing faults, custom AP MAC BSSID/ARP split, and post-exit `Scan Wi-Fi` recovery without rebooting), paired with a deterministic Flipper `portal` plugin FSM (`OK:APSTART` / `OK:STOP` synchronization, explicit `OPEN` password clearing, `APMAC DEFAULT`, `0 B` host RAM growth).
- **Micro-Kernel `.fal` Architecture (~50% Less Flipper RAM):** Refactored into a ~40 KB core host (`SHF_ALLOC = 40,932 B`) plus 5 embedded `.fal` plugins (`wifi`, `portal`, `audit`, `ble`, `rgb`) inside a single `.fap` file — zero extra files to copy and verified `0 B` heap leak across repeated cross-plugin cycles.
- **3-in-1 RF Geiger Signal Radar (`Signal Radar`):** 10 Hz real-time RSSI foxhunt for **Wi-Fi APs, Stations, and BLE devices** with a 60-second scrolling waveform, Max-Hold dashed peak line, decoupled audio/vibration/mute cadence, RGB intensity sync, top-level Home entry, and one-key shortcuts from AP/BLE detail screens.
- **~40% Faster Adaptive Scan + Modern Wi-Fi Telemetry:** Non-blocking adaptive dual-band sweep with live channel progress (`SCANPROG:`) and instant `Back` cancel; parses **Wi-Fi 5/6 (`802.11ac/ax`)**, **80 / 160 MHz** channel width, **802.1X Enterprise**, and **WPS** IEs right on the AP detail card.
- **Live Evil Portal Funnel & Upgraded Capture Pool:** 4 concurrent HTTP slots, `POST` credential capture, DHCP Option 114 captive-portal hint, and a live `Cli > Open > Sub` dashboard on Flipper; shared `512 B × 16` capture pool with SPSC dedup ring and auto-save haptic completion on M1–M4 handshakes.
- **19 Upstream Firmware Builds Audited (`0` Missing Symbols):** Dual-SDK `.fap` builds (`API 88.2` + `API 87.1`) verified across **Official, Momentum, Unleashed, and RogueMaster** (224 host + embedded plugin symbols checked), plus symmetric `<hidden>` AP controls (`◀ Radar | ◎ Deauth | STA ▶`) and live deauth `Hits / SAQ` telemetry.

> Full version history (`v2.2.0` – `v3.0.1`): see [CHANGELOG.md](CHANGELOG.md).

---

## Core Capabilities

Most Flipper Wi-Fi boards use classic **ESP32** chips (ESP32 / S2 / S3 / C3 / C6) that have **no 5 GHz radio on silicon**. 5Ghost uses the natively dual-band **Realtek RTL8720DN (BW16)** so 5 GHz recon, capture, foxhunting, and BLE all live on one plug-in board.

| Category | Feature | What it does |
|---|---|---|
| **Wi-Fi Recon** | **Dual-Band Adaptive Scan** | Non-blocking 2.4 GHz (ch 1–13) + 5 GHz (ch 36–165, DFS RX-only) sweep with live progress, Wi-Fi 5/6 & 80/160 MHz tags, **PMF / WPA3** flags, 802.1X/WPS detection, Mesh markers, and SD **OUI vendor lookup**. |
| | **Dual-Band Channel Map** | Live AP congestion histogram across 2.4 + 5 GHz highlighting the cleanest 2.4 GHz (1/6/11) and 5 GHz channels. |
| | **Station Recon** | Enumerates clients associated to a target AP with OUI vendor tags for targeted single-client deauth or focused capture. |
| **Capture & Audit** | **Guided Audit** | Pick an AP and wait — automatically selects 5 GHz Handshake or clientless PMKID from PMF + client presence, returning **Complete** only after a quality-gated PCAP or `.22000` hash is written. |
| | **5 GHz Handshake → PCAP** | Shared `512 B × 16` capture pool with dedup ring and auto-save haptic alert on valid WPA/WPA2 M1–M4 pairs (Wireshark / `hashcat -m 22000`). |
| | **Clientless PMKID** *(beta)* | Active AUTHPROBE self-association across 2.4 + 5 GHz with capture-quality gate; exports `.22000` + `.json` without needing a connected client. |
| **RF Foxhunt & Active** | **3-in-1 Signal Radar** | 10 Hz RSSI Geiger tracker for Wi-Fi APs, stations, and BLE devices with 60 s waveform, Max-Hold peak line, and sound/vibro/RGB proximity feedback. |
| | **Live Evil Portal Funnel** | Joinable soft-AP + captive portal (built-in, demo, or custom SD HTML), 4 HTTP slots, `POST` login capture, DHCP Option 114, and live `Cli > Open > Sub` counts. |
| | **PMF-Aware Deauth & Beacon** | Flags deauth-immune 802.11w / WPA3 APs up front; supports multi-AP tick-select deauth, same-SSID Mesh deauth with live `Hits / SAQ` telemetry, and Multi-SSID Beacon broadcast. |
| **BLE Suite** | **BLE Recon & Tracker Detect** | Passive BLE sweep a bare Flipper cannot run ([firmware #2906](https://github.com/flipperdevices/flipperzero-firmware/issues/2906)): flags **AirTag, Tile, Samsung SmartTag, Google Find My**, and **nearby Flipper Zeros**, resolves vendors, exports CSV, and saves/replays raw advertisements. |
| | **GATT · iBeacon · BadBLE HID** | Active GATT service & Device Information enumeration; configurable Apple iBeacon broadcast (30/60/120 s); BLE HID keyboard injection (presets or SD `.txt`). |
| **Hardware & Logs** | **RGB Pro Telemetry & SD Lab** | 7 LED themes (`Tactical`, `Stealth`, custom `#RRGGBB`), 22 semantic radio states synced with Flipper LED; structured atomic SD evidence under `/ext/apps_data/5ghost_wifi_lab/`. |

---

## On-Device Screenshots

Captured directly from Flipper Zero hardware running **5Ghost WiFi Lab v3.0.0**:

| Home Menu (v3.0.0) | Scan Wi-Fi Hub |
|:---:|:---:|
| ![5Ghost WiFi Lab v3.0.0 Home Menu showing Scan Wi-Fi, Signal Radar, BLE, and iBeacon Spoof](assets/screenshots/home.png) | ![Scan Wi-Fi hub menu with Scan now, cached AP list count, Channel Map, Guided Audit, Handshake, and PMKID](assets/screenshots/scan-hub.png) |
| **Adaptive Dual-Band Scan Progress** | **Dual-Band AP List (Mesh + RSSI)** |
| ![Non-blocking dual-band Wi-Fi scan progress bar showing live channel, AP count, and Back to stop](assets/screenshots/scan-progress.png) | ![Dual-band Wi-Fi scan list displaying encrypted networks, hidden SSIDs, same-SSID Mesh indices, and RSSI](assets/screenshots/scan-list.png) |
| **AP Detail (Wi-Fi 6 · 160M · Radar/STA)** | **3-in-1 Signal Radar (10 Hz Geiger)** |
| ![AP detail screen displaying WPA2-PSK, Channel 48 WiFi 6 160M, RSSI, BSSID, country code, and Radar/STA shortcuts](assets/screenshots/ap-detail.png) | ![Signal Radar 10 Hz RF foxhunt screen with live dBm readout, Max-Hold peak line, and 60-second scrolling RSSI waveform](assets/screenshots/signal-radar.png) |
| **Dual-Band Channel Map (2.4 + 5 GHz)** | **Evil Portal Live Funnel Dashboard** |
| ![Dual-band Channel Map histogram across 2.4 GHz and 5 GHz with recommended cleanest channels](assets/screenshots/channel-map.png) | ![Evil Portal live funnel dashboard showing Clients, Opened, and Submitted counters](assets/screenshots/evil-funnel.png) |
| **BLE Scan (Flipper & Vendor Detect)** | **RGB Pro Optical Telemetry** |
| ![BLE scanner listing nearby Flipper Zero with alert chip and Bluetooth SIG vendor labels](assets/screenshots/ble-scan.png) | ![RGB Pro LED settings menu showing Tactical theme, brightness, Pro Semantic Action FX, and Reactive telemetry](assets/screenshots/rgb-pro.png) |

<details>
<summary><strong>More v3.0.0 screens</strong> — Splash, Hidden AP symmetric controls, Guided Audit, Handshake, BLE Detail &amp; Create AP</summary>

| Startup Splash (v3.0.0) | Hidden AP Symmetric Controls |
|:---:|:---:|
| ![5Ghost WiFi Lab v3.0.0 pixel-art splash screen](assets/screenshots/splash.png) | ![Hidden AP detail screen with symmetric Radar, Deauth, and STA action buttons](assets/screenshots/ap-detail-hidden.png) |
| **Guided Audit Target Picker** | **Guided Audit Active Run** |
| ![Guided Audit AP picker with Wi-Fi 6 tags](assets/screenshots/audit-pick.png) | ![Guided Audit running automatic PMKID branch with Back to stop](assets/screenshots/audit-run.png) |
| **5 GHz Handshake Picker** | **BLE Detail (GATT + Radar)** |
| ![5 GHz Handshake target picker](assets/screenshots/handshake-pick.png) | ![BLE device detail showing Flipper Zero classification, MAC, RSSI, GATT recon, and Signal Radar shortcut](assets/screenshots/ble-detail.png) |
| **Create AP Configuration** | |
| ![Create AP configuration view with SSID, security, channel, and portal selector](assets/screenshots/create-ap.png) | |

</details>

---

## Compatibility & Install

### 1. Pick the Matching v3.0.1 `.fap`

All 5 `.fal` plugins are embedded inside each single `.fap` binary. Audited across **19 upstream firmware symbol tables** (`224/224` symbols present, `0` missing, `0` disabled; verified `2026-12-19`):

| Release Asset | Build API | Supported Flipper Zero Firmware Versions | API Range |
|---|---|---|---|
| **`5ghost_wifi_lab-official-api88.2.fap`** | `88.2` | **Official** `1.5.0-rc` – **`1.5.1`** / `dev`<br>**Unleashed** **`unlshd-090` – `unlshd-097`** / `dev`<br>**RogueMaster** **`RM0713` – `RM1128`** (2026-07-14+) / `420` | `88.0` – `88.39` |
| **`5ghost_wifi_lab-momentum-api87.1.fap`** | `87.1` | **Momentum** **`mntm-012`** / `dev`<br>**Official** **`1.4.2` – `1.4.3`**<br>**Unleashed** **`unlshd-086` – `unlshd-089`**<br>**RogueMaster** **`RM0620` – `RM0702`** (2026-06 – 2026-07-02) | `87.1` – `87.10` |

> [!NOTE]
> **Older API `86.0` firmwares** (Momentum `mntm-011` or earlier, Official `1.3.x`, Unleashed `<= unlshd-085`) are unsupported — update Flipper firmware to an API 87 or API 88 build above first.

### 2. Install in 3 Steps

1. **Install the Flipper app** — download the matching `v3.0.1` `.fap` from [**GitHub Releases**](../../releases) and copy it to `/ext/apps/GPIO/5ghost_wifi_lab.fap` (or one-click browser install with firmware auto-detection at **[flash.pingequa.com/devices/flipper-pingequa](https://flash.pingequa.com/devices/flipper-pingequa)**).
2. **Update board firmware to `3.0.1` (recommended)** — boards ship preloaded; update or recover any 5Ghost board in Chrome/Edge/Firefox over USB at **[flash.pingequa.com/devices/bw16-5ghost](https://flash.pingequa.com/devices/bw16-5ghost)** (picker **`3.0.1`**). Boards on `3.0.0` or older still connect safely and show `>3.0.1 upd` in **About** (older `<= 2.9.0` firmware gracefully hides `3.0+` features such as Signal Radar).
3. **Launch** — dock your 5Ghost board and open **Apps → GPIO → 5Ghost WiFi Lab**.

---

## Hardware

The **[PINGEQUA 5Ghost Dual-Band WiFi Board →](https://www.pingequa.com/products/flipper-zero-5ghost-bw16-external-antenna?utm_source=github&utm_medium=referral&utm_campaign=fz-bw16&utm_content=5ghost-wifi-lab-readme)** is built on the Realtek **RTL8720DN (BW16)** dual-band radio and ships **preloaded with PINGEQUA's 5Ghost firmware** — dock it on the Flipper Zero GPIO header with no wiring or initial flashing.

All official PINGEQUA 5Ghost boards run the **identical `v3.0.1` BW16 board firmware and Dual-SDK Flipper app** with full ongoing updates via GitHub Releases and [flash.pingequa.com](https://flash.pingequa.com/devices/bw16-5ghost).

> [!IMPORTANT]
> **Designed exclusively for PINGEQUA 5Ghost hardware.** Generic third-party BW16 / RTL8720DN boards use different pinouts, antennas, and firmware — they are **not supported**.

---

## How 5Ghost Compares

5Ghost is a **preloaded dual-band board + native Flipper app**; Marauder, Bruce, and GhostESP are **firmwares** you flash onto ESP32 hardware you source yourself. All are active projects for authorized testing — versions and capabilities below are dated so you can verify them directly.

| Capability | **5Ghost** (RTL8720DN) | ESP32 Marauder | Bruce | GhostESP |
|---|:---:|:---:|:---:|:---:|
| Latest release *(competitors checked 2026-12-19)* | **v3.0.1** | v1.21.1 | 1.17 | v2.2.2 |
| Radio silicon | RTL8720DN **native dual-band** | ESP32 ¹ | ESP32 ¹ | ESP32 ¹ |
| **5 GHz** Wi-Fi support | ✅ native | C5 hardware only ¹ | C5, experimental ¹ | C5 hardware only ¹ |
| **2.4 GHz** toolkit | ✅ | ✅ mature | ✅ | ✅ |
| **Guided capture** (auto Handshake / PMKID) | ✅ Guided Audit | — | — | — |
| **Handshake → PCAP** | ✅ *(5 GHz routed)* | ✅ | ✅ | ✅ |
| **Clientless PMKID** *(self-associate)* | ✅ beta ² | passive / deauth ² | — | passive ² |
| **PMF / WPA3 deauth-immunity flagged** | ✅ | — | — | ✅ *(on C5 / C6)* |
| **10 Hz RF Signal Radar** (AP / STA / BLE) | ✅ 3-in-1 Geiger | — | — | — |
| **BLE scan + tracker / Flipper detect** | ✅ | ✅ | ✅ | ✅ |
| **Native Flipper Zero app** | ✅ micro-kernel `.fap` | companion FAP | standalone (M5 / CYD) | companion app |
| **Ships preloaded (plug & play)** | ✅ | — | — | — |
| License | app MIT · fw closed | MIT | AGPL-3.0 | GPL-3.0 |

¹ **5 GHz reality (2026):** Classic ESP32 / S2 / S3 / C3 / C6 chips lack a 5 GHz radio. Espressif's dual-band **ESP32-C5** enables 5 GHz on Marauder, Bruce, and GhostESP when paired with C5 hardware, and other RTL8720DN add-ons exist. 5Ghost focuses on plug-and-play dual-band link reliability, PMF/WPA3 awareness, and Flipper-native workflows rather than chip exclusivity.

² **PMKID nuance:** Marauder and GhostESP capture PMKIDs passively or by deauthing an existing client; 5Ghost's **clientless** PMKID (*beta*) actively associates (`AUTHPROBE`) to elicit a PMKID with no client present.

**Baselines:** A **bare Flipper Zero** has no Wi-Fi radio and does not expose a general BLE scanner to apps. The official **Flipper Wi-Fi Dev Board** uses an **ESP32-S2** (2.4 GHz only) shipped as a wireless debugger.

**Sources** *(verified 2026-12-19):* ESP32 Marauder [v1.21.1](https://github.com/justcallmekoko/ESP32Marauder/releases/tag/v1.21.1) (MIT, 2026-12-03) · Bruce [1.17](https://github.com/BruceDevices/firmware/releases/tag/1.17) (AGPL-3.0, 2026-11-12) · GhostESP [v2.2.2](https://github.com/GhostESP-Revival/GhostESP/releases/tag/v2.2.2) (GPL-3.0, 2026-10-15) & [C5 5 GHz docs](https://docs.ghostesp.net/latest/wifi/deauth/) · [Espressif ESP32-C5](https://www.espressif.com/en/products/socs/esp32-c5) · [Flipper Wi-Fi Dev Board](https://developer.flipper.net/flipperzero/doxygen/dev_board.html) · [Flipper BLE scanner issue #2906](https://github.com/flipperdevices/flipperzero-firmware/issues/2906).

---

## Honest Limits

- **WPA3-SAE cannot be cracked offline by any tool.** SAE (Dragonfly) prevents offline dictionary cracking by protocol design. 5Ghost labels WPA3 clearly so you don't waste cycles. *(WPA2/WPA3 transition networks still accept WPA2.)*
- **802.11w PMF-required APs ignore deauth.** That is the standard working as designed; 5Ghost flags `PMF` up front instead of failing silently.
- **DFS 5 GHz channels are strictly receive-only.** Passive scan, Channel Map, and Signal Radar observe DFS channels (`52–64`, `100–144`), while all TX tools block transmission on DFS.
- **Handshake capture routes over 5 GHz.** On 2.4 GHz, the RTL8720DN often misses client M2/M4 uplink frames; 5 GHz is far more reliable.
- **Clientless PMKID is beta.** The capture-to-hash pipeline is verified offline; roughly 10–20% of WPA2 APs omit PMKID from EAPOL M1 (`No PMKID (unfit AP)` is normal AP behavior).
- **Android captive-portal auto-open** may be blocked when Private DNS / DoH is enabled — opening any HTTP page still loads the portal.

---

## Quick Guides

Expand any workflow below for exact on-device button controls and SD output paths. Only test networks and devices you **own** or have **written permission** to test.

<details>
<summary><strong>1. Signal Radar (3-in-1 RF Geiger Foxhunt)</strong></summary>

1. Launch from **Home → Signal Radar** (picks a Wi-Fi AP) or press **`▲ Up`** on any **AP Detail** screen, **`▶ Right`** on a **Station** row, or **`▲ Up / ◀ Left`** on any **BLE Device Detail** screen. Works on `<hidden>` APs too (`◀ Radar`).
2. Watch the live 10 Hz EMA RSSI (`dBm`), Max-Hold peak (`PK:` + horizontal dashed line), level bar, and 60-second scrolling waveform.
3. Controls: **`OK`** cycles `SND` (audio Geiger) → `VIB` (haptic) → `MUTE` · **`▼ Down`** resets Max-Hold peak · **`Back`** stops radar and returns.
4. Requires BW16 board firmware **3.0.0+** (`R` capability). Purely passive receive — safe on DFS channels.

</details>

<details>
<summary><strong>2. Dual-Band Scan, AP Detail, Multi-AP Deauth &amp; OUI Lookup</strong></summary>

1. Open **Scan Wi-Fi → Scan now** for a non-blocking dual-band sweep (live progress + **`Back`** to stop early). Reopen cached results via **AP list N**.
2. **AP List controls:** **`OK`** opens AP detail · **`◀ Left`** ticks multiple APs across SSIDs · **`◀ Left-long`** multi-deauths all ticked APs · **`▶ Right`** rescans in place.
3. **AP Detail controls (visible SSID):** **`◀ Left`** Edit attack options · **`OK`** Deauth / Stop (hits every same-SSID mesh node, shows live `Hits / SAQ` telemetry) · **`▶ Right`** Evil Portal on that AP · **`▲ Up`** Signal Radar · **`▼ Down`** Station list (`STASCAN`, where **`OK`** deauths a single client and **`▶ Right`** tracks it in Radar).
4. **Hidden AP Detail (`<hidden>`):** symmetric action bar **`◀ Radar`** · **`◎ Deauth`** · **`STA ▶`**.
5. **Custom OUI vendors:** edit `/ext/apps_data/5ghost_wifi_lab/oui.txt` (seeded from `fap/files/oui.txt`, up to 32 KB / 384 records, format `14:CC:20 VendorName`, based on Wireshark `manuf` 2026-10-21) and restart the app.

</details>

<details>
<summary><strong>3. Guided Audit, 5 GHz Handshake &amp; Clientless PMKID (beta)</strong></summary>

- **Guided Audit (`Scan Wi-Fi → Guided Audit`):** Pick an AP on either band and wait. The app inspects PMF and station presence to choose 5 GHz Handshake or clientless PMKID, reporting **Complete** (valid `.pcap` or `.22000` + `audit_*.json` written), **Partial**, **Unsupported** (DFS), **Timeout**, or **Blocked**.
- **Manual Handshake (`Scan Wi-Fi → Handshake`):** Pick a **5 GHz WPA2** AP (skip pure WPA3-SAE / `P!` PMF-required). Reconnect a client; the app auto-vibrates and saves `capture_<session>.pcap` + `.json` once a valid M1–M4 pair lands. Open in Wireshark (`eapol`) or convert with `hcxpcapngtool` for `hashcat -m 22000`.
- **Manual Clientless PMKID (`Scan Wi-Fi → PMKID`, *beta*):** Pick any WPA2-PSK AP (sorted by signal). Only **Valid PMKID** writes `pmkid_<session>.22000` (crack with `hashcat -m 22000 pmkid_<session>.22000 wordlist.txt`). Outcomes: `Valid PMKID`, `Duplicate`, `Wrong target`, `AP refused`, `No response`, `No PMKID (unfit AP)`.
- All session artifacts save atomically under `/ext/apps_data/5ghost_wifi_lab/<scan_session_id>/`.

</details>

<details>
<summary><strong>4. Channel Map</strong></summary>

1. Open **Scan Wi-Fi → Channel Map** (uses the latest finished scan without extra radio traffic).
2. **`◀ Left / ▲ Up`** pans toward 2.4 GHz; **`▶ Right / ▼ Down`** pans into 5 GHz.
3. Footer displays **Best 2.4G** (cleanest among non-overlapping channels `1 / 6 / 11`) and **5G** (least-busy 5 GHz channel observed).

</details>

<details>
<summary><strong>5. Evil Portal Live Funnel, Create AP &amp; Multi-SSID Beacon</strong></summary>

- **Create AP / Evil Portal:** Open **Create AP** (or press **`▶ Right (Evil)`** on an AP detail screen). Configure SSID, security, non-DFS channel, and **Portal Type** (built-in, bundled demo HTML, or custom SD HTML via **Portal File**). Press **Start** to monitor the live **`Cli:N > Open:N > Sub:N`** conversion funnel (4 concurrent HTTP slots, `POST` login capture, DHCP Option 114). Captured submissions save to `/ext/apps_data/5ghost_wifi_lab/creds/`.
- **Send Beacon:** Broadcast-only (not joinable) via **Custom AP Beacon**, **Random AP Beacon**, or **Ghost AP Beacon** until **`Back`**.

</details>

<details>
<summary><strong>6. BLE Recon, Tracker Detection, GATT, Advertisement Replay, iBeacon &amp; BadBLE HID</strong></summary>

- **BLE Recon (`Home → BLE → Scan nearby`):** Lists advertisers with RSSI and Bluetooth SIG vendors; header chip flags **`!Flip N`** (nearby Flipper Zeros) and **`!Track N`** (AirTag, Tile, Samsung SmartTag, Google Find My). **`▶ Right`** merges another sweep (de-dup by MAC). Exports CSV to `/ext/apps_data/5ghost_wifi_lab/ble/`.
- **BLE Detail:** **`OK`** = active GATT service discovery + Device Information read · **`▲ Up / ◀ Left`** = Signal Radar · **`▶ Right`** = raw advertisement bytes (press **`OK`** to save to `/ext/apps_data/5ghost_wifi_lab/bleadv.txt`, replay later under **BLE → Saved**, requires board firmware `2.7.4+`).
- **iBeacon Spoof:** Broadcasts a spec-compliant Apple iBeacon (custom UUID / major / minor or built-in demo) for `30 / 60 / 120 s`, auto-stopping on timeout.
- **BadBLE HID:** Advertises a BLE keyboard with built-in demo payloads or a custom SD `.txt` (max 512 bytes) for `30 / 60 / 120 s`; injects keystrokes once the target pairs and enables HID notifications.

</details>

<details>
<summary><strong>7. Settings (RGB Pro Optical Telemetry, Region &amp; Scan Rounds) &amp; Troubleshooting</strong></summary>

- **Settings → RGB LED (RGB Pro, firmware `2.9.0+`):** Choose from 7 themes (`Ghost`, `Tactical` low-glare limiter, `Cyber`, `Pulse`, `Stealth` strict blackout, `Custom Breath`, `Custom Solid`), `Brightness`, `Action FX` (`Ambient` / `Signature` / `Pro Semantic`), `Reactive` RF blips, `Flipper LED` sync, 3-slot `Custom Colors` (16 calibrated presets + `#RRGGBB` hex input), and `Live Showcase`.
- **Settings → Region / Scan Rounds:** Select `LAB / US / EU / JP` region profile and 1-round or 3-round AP merging.
- **Missing menu items?** Check **About 5Ghost** (page 4): if you see `>3.0.1 upd` or `Unofficial`, update your board firmware to **3.0.1** at [flash.pingequa.com/devices/bw16-5ghost](https://flash.pingequa.com/devices/bw16-5ghost) and verify you installed a **v3.0.1** `.fap`.

</details>

---

## FAQ

<!-- GEO: concise, self-contained H3 Q&A blocks designed for direct snippet extraction by search and AI engines. -->

### Can a Flipper Zero do 5 GHz Wi-Fi?
Not on its own — the Flipper Zero has no built-in Wi-Fi radio, and standard ESP32 add-on boards (ESP32, S2, S3, C3, C6) are 2.4 GHz only. 5Ghost adds native 2.4 + 5 GHz Wi-Fi using a preloaded Realtek RTL8720DN (BW16) GPIO board driven by a native Flipper app.

### What's new in 5Ghost WiFi Lab v3.0.1?
v3.0.1 is a lockstep Evil Portal & SoftAP reliability hotfix (Flipper app `3.0.1` + BW16 firmware `3.0.1`) on top of v3.0's ~40 KB micro-kernel `.fal` plugin architecture (~50% lower Flipper RAM, 0 B heap leak), 3-in-1 **Signal Radar** (10 Hz RSSI Geiger tracker with 60 s waveform and Max-Hold), ~40% faster non-blocking adaptive scans with Wi-Fi 5/6 (`802.11ac/ax`) / 80–160 MHz / 802.1X / WPS tags, and shared `512 B × 16` handshake capture pool. v3.0.1 rebuilds BW16 SoftAP/DHCP/DNS/HTTP on serialized lwIP `tcpip_thread` callbacks, fixes DHCP OFFER/ACK drops and HTTP request faults, synchronizes custom AP MACs, guarantees immediate post-portal Wi-Fi scanning without rebooting, and upgrades the Flipper `portal` plugin to a deterministic start/stop/upload FSM.

### How does Signal Radar (RF Foxhunt) work?
Signal Radar tracks a selected Wi-Fi AP, Wi-Fi station, or BLE device at 10 Hz using purely passive RSSI reception — no frames are transmitted. The Flipper displays large live dBm numbers, a Max-Hold peak value and dashed line, a 60-second scrolling waveform, and proximity-scaled audio/vibration/RGB feedback.

### Which Flipper Zero firmware versions are supported?
Two `v3.0.1` `.fap` assets cover all four major Flipper firmware families: **`5ghost_wifi_lab-official-api88.2.fap`** supports Official `1.5.0-rc`–`1.5.1` / `dev`, Unleashed `unlshd-090`–`097` / `dev`, and RogueMaster `RM0713`–`RM1128` / `420`; **`5ghost_wifi_lab-momentum-api87.1.fap`** supports Momentum `mntm-012` / `dev`, Official `1.4.2`–`1.4.3`, Unleashed `unlshd-086`–`089`, and RogueMaster `RM0620`–`RM0702`. Older API `86.0` firmwares require updating first.

### Do I need to copy `.fal` plugin files separately?
No. All five `.fal` plugins (`wifi`, `portal`, `audit`, `ble`, `rgb`) are embedded directly inside the single `5ghost_wifi_lab.fap` file — just copy one `.fap` to `/ext/apps/GPIO/`.

### Can 5Ghost crack WPA3 or deauth PMF-protected networks?
No — neither 5Ghost nor any other tool can crack WPA3-SAE offline or deauthenticate 802.11w PMF-required clients. 5Ghost parses RSN IEs during passive scanning and flags WPA3 and PMF targets up front so you avoid dead ends.

### What is the difference between Guided Audit, Handshake, and Clientless PMKID?
**Handshake** captures a 4-way EAPOL exchange from a reconnecting client over 5 GHz and writes a Wireshark-compatible `.pcap`. **Clientless PMKID** (*beta*) actively associates to a WPA2 AP (`AUTHPROBE`) with no client required and exports a `.22000` hashcat file. **Guided Audit** inspects PMF and station presence on your chosen AP and automatically runs the right path, reporting **Complete** only when a quality-gated file is saved.

### Can a bare Flipper Zero scan Bluetooth LE or detect AirTags?
No. Flipper's firmware does not expose a general BLE scanner API to third-party apps ([issue #2906](https://github.com/flipperdevices/flipperzero-firmware/issues/2906)). 5Ghost uses the BW16's BLE radio to scan nearby advertisers, resolve Bluetooth SIG vendors, flag trackers across Apple AirTag, Tile, Samsung SmartTag, and Google Find My, detect nearby Flipper Zeros, enumerate GATT services, spoof iBeacons, and act as a BadBLE HID keyboard.

### Does 5Ghost work on generic third-party BW16 / RTL8720DN boards?
No. 5Ghost is built for official PINGEQUA 5Ghost hardware, which ships preloaded with matched firmware, pinout, and hardware identity. Third-party BW16 modules are unsupported.

### How do I update or recover the BW16 board firmware?
Connect your 5Ghost board to a desktop computer over USB and open **[flash.pingequa.com/devices/bw16-5ghost](https://flash.pingequa.com/devices/bw16-5ghost)** in Chrome, Edge, or Firefox — no drivers or CLI toolchain required.

---

## Legal

For **authorized security testing, research, and education only.** Only test networks and devices you **own** or have **explicit written permission** to test. You are solely responsible for complying with applicable laws and radio regulations (such as **FCC Part 15** in the United States). "Flipper Zero", "ESP32", "ESP32 Marauder", "Bruce", "GhostESP", "AirTag", "Tile", "SmartTag", and other product names are mentioned strictly for compatibility and factual comparison; PINGEQUA is independent and not affiliated with or endorsed by their respective owners. Provided **as-is, with no warranty.**

## License & Credits

The Flipper Zero companion application is licensed under the **MIT License** ([LICENSE](LICENSE)). Third-party attributions are listed in [NOTICE.md](NOTICE.md). Machine-readable project summary for AI tools: [llms.txt](llms.txt).

<p align="center">
  <sub><strong>PINGEQUA</strong> · <a href="https://www.pingequa.com/?utm_source=github&utm_medium=referral&utm_campaign=brand&utm_content=5ghost-wifi-lab-readme">pingequa.com</a> · <a href="https://flash.pingequa.com/devices/bw16-5ghost">Web Flasher</a></sub>
</p>
