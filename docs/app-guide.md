# RadioSol418 Flipper Zero App Guide

**`RadioSol418`** is an independent Flipper Zero Sub-GHz application for decoding, scanning, and transmitting 418 MHz OOK RadioRA Classic lighting messages.

> **Notice:** Use only on lighting systems you own or are authorized to test. Active scans, raw TX, and status spoofing can toggle lights/outlets or disrupt controllers.

## Main Menu

1. **Remote** *(default)* — Saved houses, dimmers, relay switches, master controls, and repeaters with live 418 MHz status updates.
2. **Scan Houses** — Discovers active 8-bit House Codes (`0x00–0xFF`).
3. **RX Decode** — Live 418 MHz sniffer with grouped, readable, and named packet labels.
4. **RX Raw** — Live ungrouped 418 MHz sniffer showing every individual frame (including 3-byte link claims and repeater relays).
5. **TX Raw** — Craft, transmit, or export arbitrary raw 10-byte frames.
6. **Export Remotes** — Configurable `.sub` file tree generator for stock Flipper Sub-GHz and Sub-GHz Remote apps.
7. **About** — Version, RadioRA Classic overview, and disclaimer.

## 1. Remote

- If devices/houses exist for **multiple House Codes**, `Remote` opens a **Select House** picker first; with a single house it opens straight into that house.
- **Naked houses** (discovered houses with 0 saved devices yet) are supported and open with **`House Actions`** highlighted.
- **Live RX Sync:** While in `Remote`, the Flipper listens on 418 MHz and automatically updates saved switches' `ON` / `OFF` / `%` states from `01/11/21/31`, `45/55`, `99`, `91/A1`, and `79` repeater status bitmaps. Unobserved switches display their hex address (`0x<ADDR>`), Masters display `M<ID>`, and Repeaters display `R<ID>`.
- **Wrap-around scrolling:** Pressing `Up` at Row 0 wraps to the bottom of the list, and `Down` at the bottom wraps back to Row 0.

### Controls in Remote
- **Row 0 (`<House> Actions`):** `OK` / `Right` opens **House Actions**.
- **Dimmer / Relay Switch rows:**
  - **OK (`● Toggle`):** Toggles the switch ON/OFF (4-frame direct `45`/`55` sequence with animated RF overlay).
  - **Hold OK:** Opens **Switch Details** (House, Addr, Type, live level).
  - **Right (`Dim ▶` / `Delay ▶`):** Opens the `0–100%` Dim scrubber for Dimmers, or Timed Delay for Relay Switches.
  - **Left (`◀ Edit`):** Opens **Switch Actions** (`Send ON`, `Send OFF`, `Set Dim %...`, `Fade / Delay...`, `Spoof Status...`, `Details`, `Set as Relay Switch / Dimmer`, `Rename...`, `Delete`).
- **Master Control (`M<ID>`) rows:**
  - **OK (`● Open`) / Right:** Opens the dedicated keypad view for that Master Control (`Button 1–16` + `ON (91)`, `OFF (A1)`, hold-to-ramp `Raise (02)` / `Lower (02)`, `LED ON (69)`, `LED OFF (69)`, `Save Button`).
  - **Left (`◀ Edit`):** `Open Keypad`, `Rename...`, `Delete`.
- **Repeater (`R<ID>`) rows:**
  - **OK (`● Open`):** Opens the Repeater operations view (`Flash ON`, `Flash OFF`).
  - **Left (`◀ Edit`):** `Rename...`, `Delete`.

### House Actions & Special Modes
- **House Actions:**
  - `All Lights ON` (`71 F0 00 02 46`)
  - `All Lights OFF` (`81 01 00 02 46`)
  - `Master Button...` — Arbitrary Master (`0x06–0xF6`) & Button (`1–16`) commander (`ON`, `OFF`, hold-to-ramp `Raise`/`Lower`, `LED ON`/`OFF`, `Save Master`, `Save Button`)
  - `Discover Switches...` (see below)
  - `Discover Masters...` — Passive listener that prompts you to press a button on each keypad and saves all discovered Master Controls to Remote
  - `Discover Repeaters...` — Passively listens for repeater TDMA slots (`Main`, `Aux1–3`) with optional silent `● Ping` (`09 <H> 04`) and `Save ▶`
  - `Special Modes >` → `Sec Solid ON/OFF` (`06`/`16`), `Sec Flash ON/OFF` (`26`/`36`), `Flash ON/OFF` (`62`/`72`), `Prg Lock/Unlock` (`A0`/`F0`), `Spoof All 32...`
  - `House Details` — Live-updating summary: House Code, Saved/ON/Seen switch counts, Repeaters seen, Master IDs seen, RX packet count + RSSI, and `● Rename`
  - `Rename House...`
- Running commands in **House Actions** or **Special Modes** keeps focus inside that submenu after the TX animation completes.

## 2. RX Decode & RX Raw

- **RX Decode** groups repeated `19`/`39` passes and repeater relays into a single row (1.2s window); **RX Raw** shows every individual frame ungrouped including 3-byte link claims. Press **`◀ Clear`** to clear.
- Recognizes saved devices by name (e.g. `Kitchen ON`, `Porch 49%`) and decodes `ALL ON/OFF`, `M<ID> B<N> ON/OFF/Raise/Lower/LON/LOF`, `SecSld`, `SecFsh`, `Flash`, `Prg Lock/Unlk`, `Fade/Dly`, and `Map` bitmaps.
- **Details (`● Open`):**
  - **OK (`● Toggle`):** Immediately sends a direct ON/OFF command derived from the captured status/command packet.
  - **Up / Down:** Steps brightness in 25% increments; **Hold Up/Down** sends 100% ON / 0% OFF.
  - **Left (`◀ Tx`):** Replays the exact raw captured packet.
  - **Right (`More ▶`):** `Save to Remote...`, `Send ON/OFF`, `Dim 75/50/25%`, `Set Dim %...`, `Fade / Delay...`, `Save .sub...` (with custom filename).

## 3. Scanners & Discovery

### Scan Houses (`0x00–0xFF`)
- Modes (`Left`/`Right`):
  - **`< Silent (Rptr) >`** — Sends 3-byte link claim `09 <H> 04` and listens 80 ms for repeater echoes (~25s for all 256 houses; toggles zero lights).
  - **`< Addr OFF >` / `< Addr ON >`** — Probes chosen switch `#1–32` (`Up`/`Down`) across all 256 houses.
  - **`< All OFF >` / `< All ON >`** — Broadcasts All Off/On per house (visually noisy, high reliability).
- Press **OK** on a found house to save it (even as a naked house) and open it in **Remote**; if 0 houses are found, **OK** (`● Rescan`) immediately rescans.

### Discover Switches (inside `House Actions`)
- Modes (`Left`/`Right`):
  - **`< Passive (Listen) >`** *(default)* — Zero RF transmit; listens continuously for switch traffic and `79` bitmaps until you press **OK** (`● Stop`).
  - **`< Probe OFF >` / `< Probe ON >`** — Sweeps all 32 device addresses (`0x00..0xF0`, `0x01..0xF1`), catching both direct `49` and repeater-relayed `59` replies.
  - **`< All OFF (Fast) >` / `< All ON (Fast) >`** — Sends 1 broadcast and listens 3.5s, decoding both direct replies and the repeater's `79` 32-dimmer status bit map.
- Results: **`◀ All`** saves all new switches to Remote, **`● Save`** saves the highlighted switch, **`Scan ▶`** returns to setup.

## 4. Storage Files on Flipper SD Card

- **`/ext/apps_data/radiosol418/devices.cfg`** (`version=1`):
  - `H,<HOUSE>,<NAME>` — Named / naked house entry
  - `D,<HOUSE>,<ADDR>,<NAME>` — Saved Dimmer
  - `S,<HOUSE>,<ADDR>,<NAME>` — Saved Relay Switch
  - `M,<HOUSE>,<MID>,<NAME>` — Saved Master Control keypad
  - `R,<HOUSE>,<ADDR>,<NAME>` — Saved Repeater (`0x07` Main, `0x17..0x37` Aux)
  - `B,<HOUSE>,<ADDR>,<PAY1..4>,<NAME>` — Saved Master/Phantom Button
- **`/ext/apps_data/radiosol418/settings.cfg`** (`version=2`) — TX Raw packet template.
- **`/ext/subghz/radiosol418/*.sub`** — Manually exported Flipper Sub-GHz RAW files.
- **`/ext/subghz/radiosol418/gen/<house>/`** — Auto-generated `.sub` tree (`all_on.sub`, `all_off.sub`, `<switch>/on.sub`, `off.sub`, `dim_XX.sub`, and optional `<master>/btn_01..15/{on,off,led_on,led_off,raise,lower}.sub`). Replaced cleanly after confirmation on each **Export Remotes** run without touching manual exports or other Sub-GHz files.
