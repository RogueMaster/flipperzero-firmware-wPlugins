# HANDOFF — Flipper Zero "Bresser Weather" app

Written 2026-12-14 after an on-device debugging session. Everything below is backed by
measurements from the actual Flipper, not reasoning.

**State: working.** The app receives and decodes Bresser 868.3 MHz sensors and displays
them. Three real bugs were fixed and one plausible-looking "fix" was tried, measured,
and reverted (do not repeat it — see §4).

> **Update 2026-12-15:** This is now a git repository on `main` (`b1b53ea` initial import,
> through `d95daa3`, plus the final review fixes in the current HEAD). Open items
> §8.1–§8.5 are completed: per-packet RSSI via `APPEND_STATUS` (29-byte FIFO),
> mutex-protected draws, absent-UV handling for both `0xFF/0xF0` and `0xBB/0xB0`, and
> removal of the unused async/bit-clock decoder. Verified live on the Flipper through
> both the camera feed and direct RPC framebuffer captures: two stations (`07170443`,
> `07807149`), list and detail views, Back navigation, real packet RSSI around
> −94…−95 dBm (the Listening screen still shows the ambient floor around −106 dBm),
> monospace data rows, downwind wind arrow, 10 km/h wind-decimal cutoff and the blinking
> footer indicator. Note for CLI testing: `input send` needs the full sequence
> `input send <key> press`, `input send <key> short`, `input send <key> release`; a lone
> `short` is not acted on.

---

## 1. Where things are

| | |
|---|---|
| Project | Repository root (GitHub: `vindolin/flipperzero-bresser-weather`, Codeberg mirror) |
| Sources | `bresser_weather.c` (UI, radio, sensor store), `bresser_protocol.c/.h` (decoder, no Flipper deps) |
| Tests | `tests/test_protocol.c` (host-side, real + synthetic frames) |
| Built app | `dist/bresser_weather.fap` (18084 bytes; current build) |
| Device | Flipper Zero, CFW **"Alenain"** = Unleashed fork, `unlshd-097e`, build 06-12-2026, firmware API 88.30, radio stack 1.20 |
| Installed at | `/ext/apps/Sub-GHz/bresser_weather.fap` (currently installed and running) |
| Toolchain | `~/.ufbt-venv/bin/ufbt` (SDK 1.5.1 → target 7, API 88.2 built / 88.30 on device) |

Build / test / deploy:

```bash
cd <project-root>
~/.ufbt-venv/bin/ufbt                      # build
~/.ufbt-venv/bin/ufbt launch               # install + run on attached Flipper
gcc -std=c11 -Wall -Wextra -Werror -O1 -o /tmp/test_protocol \
    bresser_protocol.c tests/test_protocol.c -lm && /tmp/test_protocol
```

Device access without qFlipper: `/dev/ttyACM0` at 115200. `ufbt cli -c "cmd"` does **not**
work with this ufbt version. Use a pyserial helper (one was used throughout this session:
`~/.hermes/profiles/merv/cache/scratch/flipcli.py <cmd>...`). Useful CLI commands:
`storage list /ext`, `storage read /ext/<file>`, `storage remove /ext/<file>`,
`loader open <fap>`, `loader close`, `input send back short` / `input send ok long`,
`subghz rx <freq_hz> 0` (0 = internal CC1101), `device_info`.

---

## 2. Bug 1 — CC1101 register map was wrong; the receiver never synced

**Symptom:** app ran, `MARCSTATE = 0x0D` (RX), correct frequency (868.2999 MHz), correct
PARTNUM/VERSION — and `pkt=0 bad=0 fifo=0` forever. No station ever appeared.

**Cause:** the radio preset is a flat `{addr, value, ...}` list and the addresses were
hand-written in "natural" ascending order. The CC1101 modem block is not ascending:

```
0x10 MDMCFG4   0x11 MDMCFG3   0x12 MDMCFG2   0x13 MDMCFG1   0x14 MDMCFG0
0x15 DEVIATN   0x16 MCSM2     0x17 MCSM1     0x18 MCSM0
0x19 FOCCFG    0x1A BSCFG     0x1B AGCCTRL2  0x1C AGCCTRL1  0x1D AGCCTRL0
0x1E WOREVT1   0x1F WOREVT0   0x20 WORCTRL   0x21 FREND1    0x22 FREND0   0x23 FSCAL3
```

Consequences of the shifted writes:

* intended `MDMCFG4=0x68` (DRATE_E=8, RX BW 270 kHz) landed in MDMCFG0 → chip used
  **DRATE_E=0**, `MDMCFG3=0x22` landed in MDMCFG1 → **DRATE_M=34** ⇒ **28.1 kBaud with an
  812 kHz filter on an 8.21 kBaud signal**. The `AA 2D` sync word can never correlate.
* intended `MDMCFG1=0x22` landed in MDMCFG3, `MDMCFG0=0x00` in MDMCFG4.
* `FOCCFG`/`AGCCTRL0/1/2`/`FREND1` values landed in AGCCTRL2/WORCTRL/FREND1, and `0x56`
  landed in **FSCAL3** (charge-pump/VCO calibration — dangerous).

The author's own register dump was mislabelled the same way (read `0x14` and printed it as
"mdm4"), so it looked self-consistent and hid the bug.

**Fix:** the preset now uses symbolic names, `#include <cc1101_regs.h>` (the SDK exposes
`lib/drivers` on the include path). Final configuration:

| Reg | Value | Meaning |
|---|---|---|
| IOCFG0 | 0x06 | GDO0: assert on sync, deassert at packet end |
| FIFOTHR | 0x47 | RX FIFO threshold 32 |
| SYNC1/SYNC0 | 0xAA/0x2D | 16-bit sync word |
| PKTLEN | 0x1B | 27 bytes = `D4` + 26 (5-in-1 length, fixed mode) |
| PKTCTRL0/1 | 0x00/0x00 | fixed length, FIFO, no CRC, no whitening, no addr check |
| FSCTRL1 | 0x06 | IF 152.3 kHz |
| MDMCFG4 | 0x68 | DRATE_E=8, CHANBW 270 kHz (E=1,M=2) |
| MDMCFG3 | 0x4B | DRATE_M=75 → 8207 Bd |
| MDMCFG2 | 0x02 | 2-FSK, data filter on, 16/16 sync |
| MDMCFG1 | 0x22 | 4-byte preamble, CHANSPC_E=2 |
| DEVIATN | 0x51 | 57.1 kHz |
| MCSM1 | 0x0C | RXOFF_MODE = stay in RX, TXOFF_MODE = idle |
| MCSM0 | 0x18 | autocal on IDLE→RX/TX |
| FOCCFG/AGCCTRL2/1/0/FREND1/FREND0/WORCTRL | 0x16/0x07/0x00/0x91/0x56/0x10/0xFB | Flipper's proven 2-FSK values |

**Rule:** never hand-write CC1101 addresses in this project. Also verified: frequency
`868300000` is valid on this CFW (Unleashed extended ranges 281–361 / 378–481 / 749–962 MHz).

---

## 3. Bug 2 — draw callbacks received the view *model*, not the App

**Symptom:** screen showed `radio error` plus nonsense counters (`111 sensors 1965359150
frames`), empty list — while the radio decoded fine underneath.

**Cause:** Flipper's `View` API is asymmetric (verified in `applications/services/gui/view.c`):

```c
void view_draw(View* view, Canvas* canvas) {
    void* data = view_get_model(view);          // draw gets the MODEL
    view->draw_callback(canvas, data);
    view_unlock_model(view);
}
bool view_input(View* view, InputEvent* event) {
    return view->input_callback(event, view->context);   // input gets the CONTEXT
}
```

The app allocated a **1-byte** locking model (`view_allocate_model(view,
ViewModelTypeLocking, 1)`) only to get a mutex, and both draw callbacks did
`App* app = context;` → one byte of heap interpreted as the whole struct.

**Proof from the device** (temporary SD log with the pointer printed in both places):

```
alloc app=20015F80 ...
draw  app=20006C64 count=152 radio_ok=0 frames=536959632    ← 1-byte model, before fix
draw  app=20015F80 count=0→1 radio_ok=1 frames=0→1,2,3...   ← after fix
```

**Fix:** the model now holds the app pointer; draws unwrap it.

```c
static App* app_from_model(void* context) { return *(App**)context; }  /* draw callbacks */

view_set_context(view, app);                                   /* input callbacks only */
view_allocate_model(view, ViewModelTypeLockFree, sizeof(App*));
with_view_model(view, App** model, { *model = app; }, false);
```

Note the C macro signature is `with_view_model(view, type, code, update)` where `type`
includes the variable name (`App** model`) — passing them separately is a compile error.

---

## 4. Bug 3 — first paint happened before radio init

`app_alloc()` switched to the main view before calling `radio_start()`, so the first frame
drew the un-initialised state; radio init takes **60–68 ms** (measured) and the first timer
repaint is up to 500 ms later. Radio init now runs *before* `view_dispatcher_switch_to_view`.
(Costs ~60 ms of startup; makes the first paint truthful. This was *not* the cause of the
"radio error" text — see Bug 2 — but it is still correct.)

---

## 5. Tried, measured, REVERTED — do not repeat

A 6-in-1 frame carries 19 bytes (`D4` + 18) while PKTLEN is 27, so the engine pads each
packet with 8 bytes. **This is harmless:** the padding comes from demodulated background
noise milliseconds after the burst, the engine re-arms long before the next transmission
12 s later, and the app receives *every* transmission (measured: 10 frames in 115 s,
`bad=0 fifo=0`).

An "early accept" was implemented anyway (drain the FIFO incrementally, accept a 6-in-1
frame as soon as digest + checksum validate, then `SFRX`). **Result on hardware: one frame,
then the receiver went deaf for 100 s.** A mid-packet `SFRX` kills the packet engine's
state. Reverted. The trap is documented in a comment in `rx_thread_callback()` and in the
README, so nobody re-implements it.

Also removed: an unreachable `packet[0] == 0x2B` (inverted frame) branch — the sync-word
detector is not polarity-agnostic, an inverted frame can never sync.

---

## 6. Logging / diagnostics state

* All SD-card debug logging (`boot_log()`, per-frame writes, a heartbeat line every 5 s to
  `/ext/bresser_boot.txt`) has been **removed** — it wore the card and stalled the UI.
* Only `FURI_LOG_*` remain (device log, no SD writes). `log_radio_registers()` logs
  MDMCFG4/MDMCFG3/DEVIATN/PKTLEN/sync + derived baud rate once at start.
* **Caveat:** on this CFW the CLI `log info` / `log trace` streams nothing over USB, so
  `FURI_LOG` output is effectively unreadable here. If you need device-side data, add a
  *temporary* SD logger, verify, then delete it (that is how every diagnosis in this
  document was made).
* Verified: with the app running, `storage list /ext` shows no `bresser_*` files.

---

## 7. Current measured behaviour

Station `07170443` (6-in-1, stype=1, ch 0) — one entry, alternating temp/hum and wind/rain
frames merged by (protocol, id):

```
T 7.2 °C   H 78 %   wind avg 1.8–3.7 m/s / gust 1.9–3.7 m/s   dir 204–287°   rain 43.6 mm (cumulative)
battery OK   ~1 frame / 12 s   bad=0   fifo=0
```

A **second station exists** (the user's other receiver sees it, and one earlier app instance
had recorded `count=2`), but it was not heard during a 6-minute observation with the
Flipper — either a slower transmitter or near the sensitivity limit.

**Packet RSSI is now real:** `PKTCTRL1 = 0x04` appends RSSI+LQI to the 27-byte FIFO, so the
receiver reads 29 bytes and uses the appended byte for the sensor reading. Measured live
packet RSSI is −94…−95 dBm. The value on the empty Listening screen still comes from
`furi_hal_subghz_get_rssi()` sampled outside a packet, so it is the ambient noise floor
(−106 dBm) and remains cosmetic.

---

## 8. Open items

1. ~~`git init` + baseline commit.~~ Done (`b1b53ea` + history on `main`; `dist/` and
   `*.fap` are ignored).
2. ~~Per-packet RSSI.~~ Done (`PKTCTRL1 = 0x04`, 29-byte FIFO read; live packet RSSI is
   used for the sensor reading).
3. ~~Data race in the draws.~~ Done (`draw_main` copies visible rows under `app->mutex`
   then draws after unlocking; `draw_detail` copies the selected sensor under the mutex).
4. ~~Absent UV shown as `0.0`.~~ Done for both known sentinels (`0xFF/0xF0` and the newer
   `0xBB/0xB0`); UV is omitted when absent.
5. ~~Dead async/bit-clock decoder.~~ Removed from `bresser_protocol.c/.h`; tests now cover
   real frames, checksum rejection, UV sentinels and synthetic UV.
6. Reviewed: `radio_stop()` calls `furi_hal_subghz_idle()` + `furi_hal_subghz_sleep()`;
   repeated launches verified. Keeping idle+sleep as the normal FAP teardown; no change.

---

## 9. Protocol facts (verified against rtl_433 / BresserWeatherSensorReceiver)

* Frame: `AA AA AA AA AA 2D D4` + payload. CC1101 sync = `AA2D`, so the first FIFO byte is
  `0xD4`. FSK-PCM, 8.21 kBaud, ±57 kHz, 868.300 MHz, every ~12 s.
* **5-in-1:** 26 payload bytes; bytes 0–12 must be the inverse of 13–25; byte 13 is the
  popcount of bytes 14–25. Wind gust MSB is "out of sequence" (`msg[17] low nibble << 8`).
  Professional rain gauge (sensor type 0x39–0x3b) scales rain ×2.5, no wind/humidity.
* **6-in-1:** 18 payload bytes; LFSR-16 digest (gen 0x8810, key/init 0x5412) over bytes
  2…16 must equal bytes 0–1; 8-bit add checksum of bytes 2…17 must be 0xFF. Wind speeds are
  inverted BCD, gust and average share nibble `msg[8]`. UV is inverted BCD; `0xFF/0xF0` and `0xBB/0xB0` are treated as absent.
  Sensor types: 1 weather station, 2 thermo/hygro, 3 pool, 4 soil (humidity field is a
  1–16 moisture index), 5 leak.

## 10. UI / controls (unchanged from the original design)

Up/Down select, Left/Right on the list cycle the reading shown for all rows (battery/RSSI,
temp/humidity, wind avg–gust km/h, wind direction, rain, UV); the list starts in the
battery/RSSI mode. On the detail page Left/Right still select. OK opens the detail page,
Back returns/exits, Hold OK on the list clears all sensors, Hold OK on the detail page
forgets the selected sensor. Rows show `protocol ID reading`; `!` marks a sensor unheard
for 10 minutes. The detail
page shows temp/humidity (+ UV when present), wind avg–gust in km/h with a wind rose
(arrow points downwind, label shows the source bearing) and 16-point compass label/degrees,
rain, battery, packet RSSI, channel, sensor type and frame count. List/detail data rows use
the monospaced `FontKeyboard`; wind decimals are dropped at 10 km/h to fit the rose. A
blinking dot at the right end of the list footer is toggled by the 500 ms refresh timer.

## 11. Shipping status (2026-12-15)

* Host protocol tests pass:
  `gcc -std=c11 -Wall -Wextra -Werror -O1 -o /tmp/test_protocol bresser_protocol.c tests/test_protocol.c -lm && /tmp/test_protocol`
* `ufbt` builds cleanly (SDK 1.5.1, target 7, API 88.2); tested on device firmware API 88.30.
* Final review fixes: `refresh_timer_callback()` holds `app->mutex` around shared state;
  `draw_main()` snapshots visible rows before drawing; RX FIFO access is bounds-checked;
  full sensor lists evict the least-recently-heard entry; pending frames use an 8-entry
  FIFO; 6-in-1 wind/rain validation uses per-nibble BCD checks.
* UI and docs are aligned with the shipped behavior (monospace rows, list Left/Right
  reading cycling, downwind arrow, 10 km/h wind decimal cutoff, footer blink dot, UV
  sentinels).
* Direct framebuffer screenshots for future checks can be taken via the Flipper protobuf
  RPC screen stream (helper used during review: `~/.hermes/profiles/merv/cache/scratch/flipper_snap.py`).
* `.vscode/compile_commands.json` is untracked and ignored in the clean SHA-1 repo;
  `ufbt` regenerates it locally with machine-specific paths.
