# Parcel Tracker — Flipper Zero

> 🇬🇧 **English** | 🇫🇷 [Version française](README.md)

Real-time parcel tracking on **Flipper Zero + WiFi Devboard** (UPS, DHL, FedEx, USPS, Colissimo, Chronopost, Cainiao, and 1,500+ carriers). **100% standalone, no PC required.**

| Summary (5 steps) | Tracking Log |
| :---: | :---: |
| ![Summary](docs/preview_summary.png) | ![History](docs/preview_history.png) |

## Highlights

* Track up to **10 parcels** directly on your Flipper (add, rename, edit, delete).
* **5-step progress bar** + ETA + scrollable tracking history.
* Built-in **FR / EN** language toggle (`Opt▶ → Langue: FR` → switch to `EN`).
* Auto-refresh every **15 min** with **vibrate + LED + chime** alerts on status updates.

## Quick Install

**Requirements**: Flipper Zero (API `88.x`) + WiFi Devboard (ESP32-S2) running [FlipperHTTP v2.2.0](https://github.com/jblanked/FlipperHTTP).

1. Copy [`dist/colis_tracker.fap`](dist/colis_tracker.fap) to `/ext/apps/GPIO/colis_tracker.fap` on your SD card.
2. Open **`Apps → GPIO → Suivi Colis`**, press **`Opt▶`** to switch to **English**, connect WiFi (2.4 GHz), and enter your API key.
3. Press **`OK`** (or **`◀List`**) to add your first tracking number.

### Free API Key (Recommended: Ship24)

Create a free account on [dashboard.ship24.com](https://dashboard.ship24.com/) (**Tracking API → Per-shipment → Free**, 10 shipments/month, no credit card), then copy your `apik_...` key:
* Either via **`Opt▶ → Enter API Key...`** on the Flipper,
* Or create `/ext/apps_data/colis_tracker/api.cfg` on your SD card:
  ```text
  ship24
  apik_YOUR_KEY_HERE
  ```

*(Also supports **17TRACK**, **La Poste**, **Cainiao** with no key, or a custom JSON URL.)*

## Controls

* **`OK`**: refresh *(long press: next parcel)*
* **`Up` / `Down`**: open / scroll tracking history
* **`Left` (`◀List`)**: manage parcels (add, rename, edit #, delete)
* **`Right` (`Opt▶`)**: language (FR/EN), API, alerts & WiFi

## Build from source

```powershell
ufbt           # builds dist/colis_tracker.fap
ufbt launch    # installs and launches on Flipper Zero
```
