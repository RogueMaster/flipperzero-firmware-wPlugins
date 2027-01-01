# Antigravity Remote für Flipper Zero (v3.0)

Kompakte, eigenständige **1-Screen Fernbedienung** mit **Live-Quota-Anzeige** für **Google Antigravity** (Desktop-App & CLI).

Steuerung über **Bluetooth HID** (oder USB HID), Live-Daten über **USB CDC** (`Start_Bridge.bat`).

---

## Steuerung (1 einziger Screen)

Oben siehst du **immer live** dein Modell, deinen Effort, den **Quota-Balken + % + Reset**, deinen Akku und das Status-Badge (`WORK` / `TOOL` / `REVW` / `IDLE` / `ERR!`).

| Taste | Kurz drücken | Lang halten |
| --- | --- | --- |
| **↑ (Hoch)** | `PLAN` (`/plan`) | `/compact` |
| **← (Links)** | `STOP` (`Ctrl+D`) | `ESC` |
| **OK (Mitte)** | `SEND` (`Enter`) | `VOICE` (`Ctrl+M`) |
| **→ (Rechts)** | `ACCEPT` (`Alt+Enter`) | `REJECT` (`Alt+Shift+BS`) |
| **↓ (Runter)** | `NEW` (`Ctrl+N`) | `MODEL` (`Ctrl+/`) |
| **Back** | Optionen (`DE/US`, Vibration, Licht) | App beenden |

*Auf dem `No link`-Screen wechselt **`→` (lang halten)** zwischen **Bluetooth** und **USB HID**.*

---

## Start in 2 Schritten (Windows)

1. **[`dist/f0_antigravity_remote.fap`](dist/f0_antigravity_remote.fap)** (Target 7, API 88.2) auf den Flipper nach `/ext/apps/Bluetooth/` kopieren und öffnen → am PC per Bluetooth mit **`Antigravity`** koppeln.
2. **Doppelklick auf `Start_Bridge.bat`** (mit angeschlossenem USB-Kabel) – `pyserial` wird bei Bedarf automatisch installiert. *(Zum Testen: **`Start_Bridge_Demo.bat`**).*

Die Bridge zeigt eine einzige, saubere Statuszeile an:
```text
[OK] COM5 | Neon 82% (3h12m) | idle
```

### Tastaturlayout (`DE` / `US`)
Standard ist **`DE` (QWERTZ)**, damit `/plan`, `/compact` und `Ctrl+/` auf deutschen Tastaturen sofort funktionieren. Umschaltbar im Options-Menü (`Back` kurz drücken).

---

## Selbst bauen

```bash
ufbt build
```

## Lizenz

**MIT** – Copyright (c) 2026 `sahincerkez-cpu`
