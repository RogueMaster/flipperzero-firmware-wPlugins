# Screenshot Checklist

This document lists the screenshots needed for the README and release materials.
Take these screenshots on a real Flipper Zero with GotchiFlip installed.

> **⚠️ Privacy warning:** Screenshots will be public. Do NOT include real SSIDs,
> MAC addresses, or personal network names. Use a test network or blur/redact
> sensitive data before publishing.

## Required Screenshots

Place all screenshots in `docs/screenshots/` with the filenames below.

### `main.png` — Main Screen

**State:**
- Link status: `LINK` (top-left)
- Mode: `PASS` (center top)
- Channel: `CH1` (top-right)
- Face: visible, mood text below (e.g., `happy`)
- Counters: `AP<C> C<N> HS<X> PK<Y>` (HS/PK > 0 preferred)
- Second counters: `DX<N> EP<N> <RSSI>dB`

**How to capture:** Screenshot from main screen after successful link and some captures.

---

### `hs_list.png` — Captured HS List

**State:**
- Title: `Captured HS`
- At least one entry with `HS+PK` tag
- SSID visible (or `<hidden>`)

**How to capture:** Press `↑` from main screen after capturing handshakes.

---

### `ap_list.png` — AP List

**State:**
- Title: `AP List`
- 5+ entries visible
- SSIDs, RSSI values, channel numbers visible
- Scrollbar on right (if >5 APs)

**How to capture:** Press `OK` from main screen.

---

### `target.png` — Target Screen

**State:**
- Title: `Target  c:<N>`
- SSID line visible
- BSSID line visible
- Channel, RSSI, security visible
- Action row: `ATTACK` / `BLACK` / `BACK` (one highlighted)

**How to capture:** Select an AP from the list, press `OK`.

---

### `confirm_attack.png` — Attack Confirmation

**State:**
- Title: `Arm deauth? L/R`
- Target SSID shown
- Stop mode: `Stop: 1st valid HS` (or `Stop: after 5 min`)

**How to capture:** From Target, press `OK` on `ATTACK`.

---

### `confirm_auto.png` — Auto Active Confirmation

**State:**
- Title: `Auto Active?`
- Text: `Deauth APs with clients`, `Only non-blacklisted`, `TTL 5 min`
- Buttons: `OK:Yes` / `B:No`

**How to capture:** From Settings, change Mode to `Active`.

---

### `settings.png` — Settings Screen

**State:**
- Title: `Settings`
- Rows: `Mode: Off` (or `Passive`/`Active`), `Hop: ON` (or `OFF`), `Channel: AUTO` (or `1`–`13`), `Clear BL`
- One row highlighted
- Hint: `L/R:Change B:Back`

**How to capture:** Press `→` from main screen.

---

### `blacklist.png` — Blacklist

**State:**
- Title: `Blacklist`
- 2–3 entries with SSID names (or BSSIDs if unknown)
- Count: `<N> items OK:Del B:Back`

**How to capture:** Press `↓` from main screen after adding entries to blacklist.

---

### `log.png` — Log Screen

**State:**
- Title: `Log`
- 3–4 recent log entries visible (e.g., `HS aa:bb:cc:...`, `BL add ...`, `PCAP open`)
- Hint: `Up/Dn:Scroll B:Back`

**How to capture:** Press `←` from main screen after some activity.

---

### `launcher.png` — Flipper Launcher

**State:**
- Flipper app browser showing `GPIO → ESP` category
- `GotchiFlip` entry visible with the face icon

**How to capture:** Navigate Flipper menu to `GPIO → ESP`.

---

## Optional Screenshots

### `wiring.jpg` — Hardware Connection

**Content:** Photo of Flipper + ESP32 wired together. Show:
- 4 wires (TX, RX, GND, 3.3V)
- ESP32 board (WROOM-32)
- Optional: capacitor on 3.3V

**Tips:** Good lighting, label pins if possible.

---

### `hashes.png` — hcxpcapngtool Output

**Content:** Terminal output showing:
```
hcxpcapngtool -o test.hc22000 capture.pcap
start hashcat...
```

**⚠️ Redact all hashes, MACs, SSIDs before publishing.**

---

## Taking Screenshots

### Method 1: Flipper Screenshot (Built-in)

1. Connect Flipper to PC via USB.
2. In qFlipper or CLI: `flipper_cli screenshot /path/to/output.png`
3. Or use the Flipper's built-in screenshot (if available in your firmware).

### Method 2: qFlipper

1. Connect Flipper via USB.
2. Open qFlipper → Screenshot button.
3. Save as PNG.

### Method 3: CLI (ufbt)

```bash
# If Flipper is connected via USB
.\.venv\Scripts\ufbt.exe screenshot docs/screenshots/main.png
```

## Privacy Checklist

Before publishing screenshots:

- [ ] No real SSIDs (use `TestNetwork`, `Lab-Net`, etc.)
- [ ] No real MAC addresses (use `AA:BB:CC:DD:EE:FF` or blur)
- [ ] No real PMKID/EAPOL hashes
- [ ] No personal network names in log entries
- [ ] No location data in filenames/metadata
