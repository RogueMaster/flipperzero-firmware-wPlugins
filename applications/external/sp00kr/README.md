# Sp00kR

**A paranormal investigation & ghost-hunting toolkit for Flipper Zero.**

Sp00kR combines real hardware sensor inputs (NFC, 125 kHz RFID, Sub-GHz radio RSSI, and battery temperature) with hardware entropy and an onboard **SAM (Software Automatic Mouth)** speech synthesizer.

---

## Features

* **Unified Spirit Energy Engine:** A shared `0–100` energy level driven by live NFC/LF reader fields, Sub-GHz frequency spikes, sudden thermal drops (`COLD SPOT`), and hardware RNG—complete with a session-wide **Entity Mood** that subtly shifts speech tone and word selection as activity builds.
* **SAM Speech Synthesis & 2-Word Breakthroughs:** Speaks words aloud using a built-in SAM voice engine with real-time sensor modulation (`MOD`) and rare 2-word breakthrough phrases during intense energy surges.
* **4 Built-In Dictionaries + Custom SD Word Lists:** Includes **400 built-in words** across four themed banks (`CLASSIC`, `DARK`, `SPIRIT`, `CRYPTIC`), an intelligent `AUTO` selector, a custom `SELECT` checklist mode to toggle individual banks on or off, and support for your own `words.txt` on the SD card.
* **In-App Session Log Viewer:** Logs timestamped words, energy/surge readings, temperature, cold-spot flags, and active banks to `/ext/apps_data/sp00kr/session_log.txt`, with a built-in pop-up viewer to browse or clear logs directly on your Flipper.
* **Reactive Skull Animations:** Features reactive chattering pixel-art skulls across tabs (toggleable via `GFX`).

---

## Screenshots

<table>
  <tr>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/39c088f8-4c41-497d-80fb-b662c6918a0a" alt="Sp00kR 3D Spinning Skull Boot Screen" width="195" /><br />
      <sub><b>Title Screen</b></sub>
    </td>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/75e9c2a4-1bea-48b8-badb-7edcf7f1e4ef" alt="SENSE Tab K-II Arc Gauge" width="195" /><br />
      <sub><b>SENSE — EMF &amp; Thermal</b></sub>
    </td>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/9a7f9ae5-5d35-4f6f-b4b1-944b699c2645" alt="SENSE Tab Active Spike and Mini-Skull" width="195" /><br />
      <sub><b>SENSE — Spike &amp; Peak Alert</b></sub>
    </td>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/6c8c4208-1912-417c-8803-a7e989d0d75f" alt="BOX Tab Sub-GHz Spirit Box Sweep" width="195" /><br />
      <sub><b>BOX — Sub-GHz Spirit Box</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/fa68b3df-24bd-43e5-8529-30d4be2f871a" alt="VOICE Tab with Reactive Skull and Marquee" width="195" /><br />
      <sub><b>VOICE — Spirit Speech</b></sub>
    </td>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/54f899b5-8ff3-49c9-94c0-973a0c69898e" alt="CFG Tab Voice and Bank Configuration" width="195" /><br />
      <sub><b>CFG — SAM &amp; Bank Settings</b></sub>
    </td>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/acb37c23-e6b1-4c14-afcc-c0b1c097f989" alt="SELECT Word Bank Checklist Pop-Up" width="195" /><br />
      <sub><b>BANK: SELECT Checklist</b></sub>
    </td>
    <td align="center">
      <img src="https://github.com/user-attachments/assets/c320daef-bb58-4352-a94f-5b292a8db2f1" alt="In-App Session Log Viewer Modal" width="195" /><br />
      <sub><b>Session Log Viewer</b></sub>
    </td>
  </tr>
</table>

---

## Tabs & Controls

### Global Controls
* **Left / Right:** Switch between tabs (`SENSE`, `BOX`, `VOICE`, `CFG`) when not navigating row items.
* **Hold OK (Long Press):** Global mute/unmute toggle (`SOUND ON` / `SOUND OFF`) from anywhere (except when opening `SELECT` or `LOG` pop-ups on `CFG`).
* **Back:** Exit Sp00kR (or close active pop-up overlays).

---

### 1. `SENSE` — EMF & Thermal Meter
Monitors 125 kHz RFID fields, 13.56 MHz NFC fields, and battery temperature drops against your initial baseline, visualized with a 12-segment K-II style arc meter and tapered pointer needle.
* **Up / Down:** Toggle `FLUX` speech triggers on or off (`SENSE FLUX ON` / `OFF`).
* **OK:** Reset baseline temperature, peak energy, and session mood (`BASELINE RESET`).

### 2. `BOX` — Sub-GHz Spirit Box
Sweeps across `300 MHz`, `433 MHz`, and `868 MHz` bands, locking onto sudden RSSI bursts above each frequency's rolling baseline and bleeding radio-distorted SAM voices through the static.
* **Up / Down:** Cycle frequency band (`300 MHz` / `433 MHz` / `868 MHz`).
* **OK:** Toggle sweep pause (`HOLD` / `SWEEP`).

### 3. `VOICE` — Direct Spirit Communication
Displays incoming words with a live audio waveform, a reactive chattering skull, <b>Ovilus</b>-style classic SAM speech, and an auto-scrolling 3-word transcript along the bottom.
* **OK:** Ask a question (`?`) and wait for a timed reply.
* **Up / Down:** Quick-adjust SAM **Pitch** (`40–150`).
* **Hold Up / Down:** Quick-adjust SAM **Speed** (`50–130`).

### 4. `CFG` — Voice & Investigation Settings
All settings save automatically to `/ext/apps_data/sp00kr/sam_config.bin` on exit.
* **Rows 0–3 (`PITCH`, `SPEED`, `MOUTH`, `THROAT`):**
  * **Up / Down:** Select parameter row.
  * **Left / Right (Short or Hold):** Adjust value (`20–220`). *(Note: Higher `PITCH` lowers the voice; higher `SPEED` slows down speech.)*
  * **OK:** Speak a test word with your current settings.
* **Row 4 (`BANK` & `FLUX`):**
  * **Left / Right:** Switch between `BANK` and `FLUX`.
  * **OK:** Cycle `BANK` (`CLASSIC`, `DARK`, `SPIRIT`, `CRYPTIC`, `SD`, `AUTO`, `SELECT`) or `FLUX` (`OFF`, `LOW`, `MED`, `HIGH`, `RND`).
  * **Hold OK on `BANK: SELECT`:** Open the **Bank Checklist Pop-Up** to enable/disable specific banks (`Up`/`Down` to move, `OK`/`Left`/`Right` to toggle, `Back` to close).
* **Row 5 (`MOD`, `LOG`, `VIB`, `GFX`):**
  * **Left / Right:** Select toggle pill.
  * **OK:** Toggle setting on or off (`MOD` = sensor voice modulation, `LOG` = SD logging, `VIB` = haptic feedback, `GFX` = skull graphics).
  * **Hold OK on `LOG`:** Open the **Session Log Viewer** (`Up`/`Down` to scroll last 16 entries, `Left`/`Right` to toggle time/word vs. sensor/bank details, **Hold OK twice** to clear the log file, `Back` or `OK` to close).
* **Hold Back (Twice) on `CFG`:** Restore all settings to factory defaults.

---

## Custom SD Card Dictionary (`words.txt`)

On first run, Sp00kR creates a starter dictionary of 50 words at:
```text
/ext/apps_data/sp00kr/words.txt
```
You can edit or replace this file with your own custom word list—**one word or short phrase per line** (both Unix `LF` and Windows `CRLF` line endings are supported).

---

## Installation

### Pre-Built `.fap`
1. Download `sp00kr.fap` from the [Releases](https://github.com/epvarious/sp00kr/releases) page.
2. Copy `sp00kr.fap` to `/ext/apps/Games/` on your Flipper Zero's SD card via qFlipper or microSD reader.
3. Launch **Sp00kR** from **Apps → Games** on your Flipper Zero.

### Building from Source (`ufbt`)
```bash
git clone https://github.com/epvarious/sp00kr
cd sp00kr
ufbt
```
To build and launch directly on a USB-connected Flipper Zero:
```bash
ufbt launch
```

---

## Credits & Acknowledgments

* **Original Concept & Hardware Engine:** Based on [Spectre](https://github.com/rseufert/spectre) by **rseufert**.
* **Speech Synthesizer:** SAM engine from [flipperzero-text2sam](https://github.com/flipperzero-text2sam) by **Round-Pi**.
* **Developed by:** **epvarious** & **Gemini**.

---

## Disclaimer
Sp00kR is created for entertainment, experimentation, and paranormal investigation fun. Sensor readings reflect real RF, NFC/RFID, and thermal hardware activity on your Flipper Zero, while spirit responses are procedurally generated.
