# Browser Hot-Reload Emulation for the Flipper Zero Game — Feasibility & Design

**Status:** research/design note (no code written yet). **Scope:** a dev-only simulator for the pure C game module (`game.c` / `game.h`), not a replacement for device testing.

**Bottom line.** Yes, this is feasible and cheap. The game module already depends only on `gui/canvas.h` (drawing into a 128×64 1-bit canvas) and `input/input.h` (`InputKey`), so it compiles unchanged on the Mac against a ~200-line "SDK shim" and drives a browser page showing the real 128×64 canvas with keyboard-mapped buttons. **Recommended Phase 1:** host C shim → native clang binary → tiny local dev server → browser `<canvas>` (no Emscripten, no `.fap`, no USB). Expected MVP effort: **~7–12 hours** (first usable version in about half a day). Emscripten/WASM and a full `main.c` shim are Phase 2.

## 1. Prior art: what exists (December 2026)

| Project / tool | What it is | Status | Fit for an inner dev loop |
|---|---|---|---|
| **FlipperZeroEmu** (KaraZajac; formerly "FlipperEmu") | Full-system QEMU 11 machine for the STM32WB55 Flipper; boots unmodified firmware (`.tgz`/`.elf`), runs `.fap` apps from the emulated SD card (`flipperemu app my_app.fap`); Qt window; Linux + macOS (Apple silicon verified); README claims `ufbt launch` / `fbt` tool compatibility | Very new (created Nov 2026, ~11 stars); extensive smoke-test claims; not run for this note | Highest fidelity, but heavy: build QEMU, fetch firmware, boot, and relaunch the app per iteration. A **fidelity gate**, not hot reload |
| **d4rks1d33/Flipper-Zero-Emulator** | Real firmware on an emulated STM32WB55 using Renode | ~27 stars; evolving | Same category as above; experimental |
| **fapemu** (zdstudios/Flipper-Zero-Emulator) | Runs a real `.fap` ARM/Thumb-2 ELF on Unicorn; ~180 firmware functions re-implemented in Python; 128×64 canvas; `--headless`, `--screenshot`, `--trace` | README: 11 of 14 catalog apps run; ViewDispatcher apps do not; targets API 87.1 | Real-binary check without hardware, but still needs a `.fap` build and runner start; not hot reload |
| **narval** (koloideal) | Host-side high-level runtime executing FAP Thumb-2 code | 2 stars, Dec 2026; unverified | Watch only |
| **flippulator** (Milk-Cool) | Compiles Flipper apps natively for Linux against a firmware-derived shim (SDL2; Canvas without icons; input; parts of Furi + storage) | Archived Aug 2024, ~76 stars; Linux 32-bit multilib | Closest prior art for the shim approach; not usable on macOS as-is |
| **flipperzero_sim** (anna-oake) | Early SDL2 native prototype (Windows/Linux) | 2020; README says its API does not match the firmware | Historical only |
| **DataRail Flipper Zero Emulator** | Browser "API emulator": a C shim providing `furi.h`, `gui/gui.h`, `input/input.h`; Emscripten + Asyncify; real 128×64 monochrome buffer, nearest-neighbour scaled; CI rebuilds one hosted game | Showcase for a single game (Last Light Static); shim source not published; read-only output; not verified by running | Proves the browser + C shim loop works; not a reusable tool |
| **Flipper Lab** (official), **FLIDE**, **DolphinLink** | Real hardware in the browser over Web Serial: screen stream + remote input (Lab), cloud `ufbt` + Web Serial (FLIDE), on-device FAP daemon + Blazor WASM (DolphinLink) | Lab is official and mature; the others are small/community | Good for final device checks; all still require build + upload, so they do not shorten the inner loop |
| **Firmware `unit_tests` app** | Official unit-test harness that runs on-device via CLI | Official | No host-side emulation |

**What is missing** is a maintained, turnkey tool that (a) compiles the pure game module on the host against a tiny Canvas/InputKey shim, (b) rebuilds on save, and (c) renders in the browser with keyboard input — bypassing `.fap` + USB entirely. The ingredients exist (flippulator, DataRail, fapemu), but none is packaged for macOS + hot reload + this module split. _Prior-art details above come from READMEs and search results; none of these tools was run locally._

## 2. Approach comparison

| Approach | Save → pixels (est.) | One-time setup on this Mac | Fidelity | Verdict |
|---|---|---|---|---|
| **A. Host C shim → native binary → browser** (frames over SSE/WebSocket; key events back over POST) | **~0.2–1 s** (clang ~0.1–0.4 s, respawn ~30 ms, frame <5 ms) | **None new**: Apple clang, Node 22, Python 3.11 already installed | Exact for Canvas/InputKey game logic (with u8g2 primitives); no `main.c`, storage, GUI service | **Recommended (Phase 1)** |
| **B. Same shim → Emscripten/WASM in browser** | ~1–2.5 s (emcc + page/module swap) | emsdk download (~1–2 GB, ~15–30 min), version pinning | Same C code as A | Phase 2: shareable static build (host a playable link, no server) |
| **C. Native SDL2 window** (no browser) | ~0.2–0.8 s | `brew install sdl2` (~1 min, tens of MB) | Same as A | Fine fallback; same shim core; loses browser DevTools, overlays, remote play |
| **D. Pure JS/TS rewrite** | Instant (HMR) | Small | Low: logic is rewritten, so it drifts | Reject — two sources of truth |
| **E. FAP-level runner (fapemu) or QEMU firmware (FlipperZeroEmu)** | ~5–15 s / tens of seconds+ | Heavy (Python+Unicorn+`.fap`; or QEMU build + firmware image) | High / highest (real `.fap`, real firmware) | Fidelity gates before a release, not the inner loop |
| **F. Real device (`ufbt launch`)** | ~10–30 s, device tethered | ufbt SDK (already present) | Perfect | Final check only |

**Why A over B for Phase 1:** the browser is only the display and input surface; the simulation runs natively. That avoids the ~1–2 GB Emscripten install and the emcc rebuild time, gives native debugging (lldb, ASan/UBSan) and headless golden-frame tests, and — because frames are 1 KB — transport is trivial. The page is a stateless renderer, so "hot reload" is just restarting a ~30 ms process; the page does not even reload. The same shim sources can be compiled with emcc later (option B) with no rewrite.

## 3. Recommended architecture

```
  save game.c ──► sim/dev.mjs  (fs.watch → clang → respawn; HTTP 127.0.0.1:5173)
                     │
                     ▼
              sim/build/sim  (60 Hz loop; stdin = key commands)
                     │  stdout = raw 1024-byte 1-bit frames
                     ▼
              dev.mjs ── SSE frames ──► browser <canvas> 128×64 (CSS ×6)
                     ▲                        │
                     └────── POST /key ◄──────┘  keyboard + on-screen pad

  browser "Run on Flipper" ──POST /launch──► ufbt launch ──► USB ──► device
```

The same `game.c` serves two toolchains:

```
game.c ──► ufbt   (ARM, real SDK headers)─────► flap_runner.fap ──► Flipper Zero
    └────► clang  (host, sim/include shim) ───► sim binary ───────► browser
```

Key properties: `main.c` is never compiled by the sim in Phase 1; the host build is driven by system `clang` only (never `ufbt`), so the two toolchains cannot interfere; the dev server binds to `127.0.0.1` and builds whenever a watched `.c`/`.h` changes.

## 4. Implementation plan

### 4.1 Directory layout and keeping the sim out of the FAP

```
flipper/                         # ufbt app dir (application.fam lives at the root)
├── application.fam              # add: sources=["*.c*", "!sim"]
├── game.h / game.c              # pure game logic (SDK includes only)
├── main.c                       # device glue: ViewPort, queue, storage, furi_get_tick
├── icon.png
├── sim/                         # host-only; excluded from the FAP build
│   ├── include/gui/canvas.h     # shim header — same include path as the SDK
│   ├── include/input/input.h
│   ├── shim/canvas.c            # 1-bit framebuffer + primitives + text
│   ├── shim/u8g2/               # optional: u8g2 sources + 4 font arrays (fidelity)
│   ├── sim_main.c               # tick loop, stdin keys, stdout frames
│   ├── dev.mjs                  # watcher + clang + static server + SSE/POST bridge
│   └── web/index.html, app.js   # 128×64 canvas, key mapping, on-screen pad
├── build/  dist/  .ufbt/        # git-ignored
└── docs/browser-hot-reload-emulation.md
```

**Placement rule (important):** ufbt/fbt gathers an app's sources recursively from the app directory, defaulting to `["*.c*"]`, and always excluding `lib` (`GatherSources([app.sources, "!lib"], ...)` in `scripts/fbt_tools/fbt_extapps.py`). Entries beginning with `!` are exclusions — the docs' own example is `sources=["*.c*", "!plugins"]` to skip a subdirectory. So add `sources=["*.c*", "!sim"]` to `App(...)` in `application.fam`; otherwise `ufbt` will try to compile `sim/*.c` into the FAP and fail on missing `furi.h`. (Putting `sim/` outside the app directory avoids touching the manifest, at the cost of worse ergonomics.) Add `sim/build/` to `.gitignore`.

### 4.2 Minimal API surface to shim

| Shim header | Symbols | Notes |
|---|---|---|
| `gui/canvas.h` | `Canvas` (opaque), `Color` (`ColorWhite=0`, `ColorBlack=1`, `ColorXOR=2`), `Font` (`FontPrimary`, `FontSecondary`, `FontKeyboard`, `FontBigNumbers`, `FontTotalNumber`), `Align` (`AlignLeft`, `AlignRight`, `AlignTop`, `AlignBottom`, `AlignCenter`) | Mirror names, order, values |
| `gui/canvas.h` | `canvas_clear`, `canvas_set_color`, `canvas_set_font` | `canvas_clear` blanks to white regardless of ink color (as on device); post-reset defaults: black ink, `FontSecondary` |
| `gui/canvas.h` | `canvas_draw_dot`, `canvas_draw_line`, `canvas_draw_box`, `canvas_draw_frame`, `canvas_draw_circle`, `canvas_draw_disc` | The SDK's single-pixel call is **`canvas_draw_dot`** (there is no `canvas_draw_pixel`). Clip to 128×64; white clears / black sets / XOR toggles pixels |
| `gui/canvas.h` | `canvas_draw_str`, `canvas_draw_str_aligned` | `y` is the text **baseline**; align from measured width and ascent, not box height |
| `gui/canvas.h` (add when used) | `canvas_width`, `canvas_height`, `canvas_string_width`, `canvas_current_font_height`, `canvas_set_bitmap_mode`, `canvas_draw_xbm` | Sprites via XBM are a cheap Phase 2 add; `canvas_draw_icon` (`.fap` icon assets) is out of scope for the sim |
| `input/input.h` | `InputKey` (`Up, Down, Right, Left, Ok, Back, MAX` — note **Right precedes Left**), `InputType` (`Press, Release, Short, Long, Repeat, MAX`), `InputEvent` | `game_on_key` only needs `InputKey`; `InputEvent` is for `main.c` (Phase 2) |
| optional (add only if used) | `furi_get_tick()` → `uint32_t` ms, `furi_ms_to_ticks()` | Only if `game.c` reads time directly; use the host monotonic clock since sim start |
| Phase 2 only: `furi.h`, `gui/gui.h`, `gui/view_port.h`, `furi_message_queue.h`, `storage/storage.h` | `ViewPort`, `FuriMessageQueue`, `FuriTimer`, `Storage` | Only needed to compile the real `main.c` (see 4.6) |

**Text fidelity:** on device the font enum maps to u8g2 fonts — `FontPrimary → u8g2_font_helvB08_tr`, `FontSecondary → u8g2_font_haxrcorp4089_tr`, `FontKeyboard → u8g2_font_profont11_mr`, `FontBigNumbers → u8g2_font_profont22_tn`; ascents are 8 / 7 / 7 / 15 px and descenders 2 / 2 / 2 / 0 px (`canvas_font_params` in `canvas.c`). The firmware vendors u8g2 under `lib/u8g2` (BSD-2-Clause file headers), so the shim can compile the same drawing code and copy just those four font arrays (≈3.5 KB) for pixel-exact glyphs and string widths. For the very first version, a hand-rolled 6×8 bitmap font is acceptable and faster to write; text may be a few pixels off until u8g2 is dropped in.

**Hand-written headers only:** write declarations by hand — do not copy full SDK headers (they pull in `furi.h`, `furi_hal.h`, FreeRTOS). Missing symbols fail loudly at host compile time, which is the desired drift alarm.

### 4.3 Pixel path: 1-bit framebuffer → browser canvas

- One frame is **1024 bytes**: `fb[(y >> 3) * 128 + x]`, bit `y & 7`; `1` = ink. This is exactly the device layout (`u8g2_Setup_st756x_flipper` uses `u8g2_ll_hvline_vertical_top_lsb`, 16×8 tiles), so `canvas_get_buffer()` dumps from the sim and from a device capture are byte-comparable — useful for golden-frame tests later.
- Send the raw 1024 bytes (no PNG encode needed; 60 KB/s at 60 Hz). The browser expands to `ImageData` on a 128×64 canvas and CSS-scales it (`width: 768px; image-rendering: pixelated`) or draws it 6× into a 768×384 canvas with smoothing off.

```c
// sim/shim/canvas.c — sketch
struct Canvas { uint8_t fb[128 * 8]; Color color; Font font; };

void canvas_draw_dot(Canvas* c, int32_t x, int32_t y) {
    if ((uint32_t)x >= 128 || (uint32_t)y >= 64) return;      // clip
    uint8_t bit = 1u << (y & 7), *cell = &c->fb[(y >> 3) * 128 + x];
    if (c->color == ColorBlack) *cell |= bit;
    else if (c->color == ColorWhite) *cell &= ~bit;
    else *cell ^= bit;                                        // ColorXOR
}
```

```js
// sim/web/app.js — one 1024-byte frame → pixels
function paint(ctx, frame) {
  const img = ctx.createImageData(128, 64);
  for (let y = 0; y < 64; y++) for (let x = 0; x < 128; x++) {
    const ink = (frame[(y >> 3) * 128 + x] >> (y & 7)) & 1;
    const i = (y * 128 + x) * 4, v = ink ? 0 : 255;
    img.data[i] = img.data[i + 1] = img.data[i + 2] = v; img.data[i + 3] = 255;
  }
  ctx.putImageData(img, 0, 0);
}
```

### 4.4 Input mapping

| Flipper | Keyboard (primary) | Alt | Notes |
|---|---|---|---|
| Up | ArrowUp | W | |
| Down | ArrowDown | S | |
| Left | ArrowLeft | A | |
| Right | ArrowRight | D | |
| OK | Enter | Space / Z | `preventDefault` to avoid scrolling/button activation |
| Back | Escape | Backspace / X | |

- `keydown` (ignore `e.repeat`) → send press; `keyup` → send release. The sim calls `game_on_key(&state, key)` on press only. Long-press/repeat semantics are not simulated in Phase 1 (the device's `InputTypeShort/Long/Repeat` filtering happens in `main.c`, which the sim does not compile); add a configurable auto-repeat later if the game needs it.
- Add an on-screen six-button pad (pointer events) for mouse/touch. If `game_on_key` returns `true` ("exit"), show "App exited" and re-init on any key or via a Restart button.

### 4.5 Frame pacing

- Native loop paced by `clock_gettime(CLOCK_MONOTONIC)` at a 60 Hz target with a fractional accumulator; call `game_update(dt_ms)` with integer milliseconds, skip `dt == 0`, and clamp `dt` to ~50 ms so a debugger pause or scheduler hiccup cannot teleport obstacles. Input arriving on stdin is polled each iteration (use `poll()` with a short timeout).
- On device the effective dt comes from `furi_get_tick()` deltas around a message-queue wait; 60 Hz is within the range of normal app loops. Because the game is dt-driven, tick-rate differences should not change behavior — verify once on hardware.
- Deterministic modes for tests (Phase 2): `--fixed-dt 16 --seed 1 --headless --frames 120 --replay keys.txt` → raw frames or PBM/PNG out; hash-compare against goldens.

### 4.6 Sharing loop policy with `main.c`

- **Phase 1:** `sim_main.c` mirrors `main.c`'s policy in ~30 lines (`game_init` → loop{`game_update`; `game_on_key`; `game_draw`}). Put shared constants and policy (dt clamp, which key events count as presses, seed handling) in `game.h`/`app_common.h` so `main.c` and `sim_main.c` cannot drift silently. Storage-backed best score can be stubbed (`best = 0`, or read/write a small JSON file) — or the sim can seed `state.best` from a CLI flag.
- **Phase 2 (optional):** compile the real `main.c` against fake `furi.h` / `gui/gui.h` / `view_port.h` / `furi_message_queue.h` / `storage.h`: a single fake ViewPort (one draw callback, one input callback), a synchronous queue, `furi_get_tick()` from the host clock, and file-backed storage. This exercises the actual app glue (exit paths, pause handling, persistence) at a cost of roughly 1–2 days and more mock surface to maintain.

### 4.7 Process protocol (kept deliberately dumb)

- **sim → server:** raw 1024-byte frames on `stdout`; logs/errors on `stderr`.
- **server → sim:** line commands on `stdin`: `key <up|down|left|right|ok|back> <down|up>`, `pause`, `resume`, `reset`, `quit`.
- **server ↔ page:** `GET /events` (SSE: `frame` with base64 payload, `status`, `build-error`, `reload`) and `POST /key`, `POST /reset`, optional `POST /launch`. SSE + POST needs zero npm/pip dependencies; swap to a WebSocket later if binary framing feels worthwhile (it will not at 1 KB/frame). Pause the sim when no page is connected.

## 5. Dev-loop workflow

```bash
# one-time (from the repo root)
# add  sources=["*.c*", "!sim"]  to application.fam
make sim           # builds sim/build/sim with clang
make dev           # watcher + build + serve http://127.0.0.1:5173  (node sim/dev.mjs)

# day to day
#   keep the browser tab open; edit game.c and save
#   → clang rebuild (~0.1–0.4 s) → sim process restarts (~30 ms) → new frames appear
#   → on a compile error, an overlay shows clang's stderr; the last good frame stays up

make device        # ufbt launch  → build .fap, upload over USB, start on the Flipper
make sim-test      # headless golden-frame run (Phase 2)
```

- On the device side keep `ufbt launch` as the only device step (requires a data-capable USB cable and qFlipper/Flipper Lab closed). An optional "Run on Flipper" button in the page can `POST /launch`, which runs `ufbt launch` and streams its output back; keep `/launch` localhost-only.
- A typical save-to-pixels latency is well under a second, compared with tens of seconds for `ufbt launch` plus navigation on the device.

## 6. Effort estimate (rough, hours)

| Piece | MVP | Comments |
|---|---|---|
| Shim headers (`gui/canvas.h`, `input/input.h`) | 0.5–1 | hand-written, SDK-compatible prototypes |
| `shim/canvas.c`: framebuffer, 6 primitives, 6×8 bitmap text | 2–3 | replace bitmap font with u8g2 subset: +1–2 |
| `sim_main.c`: loop, pacing, stdin keys, stdout frames, seed/clamp | 1–2 | ~150 lines |
| `dev.mjs`: watch, rebuild, respawn, SSE + POST, error overlay, static serve | 2–4 | Node 22 `http` + `fs.watch`; no npm deps |
| Browser page: canvas, key mapping, on-screen pad, status | 1–2 | |
| Manifest exclusion, Makefile, README | 0.5 | |
| **MVP total** | **~7–12 h** | one focused day; a crude version is doable in an afternoon |
| Pixel-exact fonts/strings via firmware's u8g2 subset | +1–2 | copies 4 font arrays + u8g2 drawing sources |
| Emscripten/WASM target for a static shareable build | +4–8 | plus ~15–30 min install, ~1–2 GB |
| "Run on Flipper" button + log stream | +1–2 | wraps `ufbt launch` |
| Headless record/replay + golden frames + CI | +4–8 | |
| Full `main.c` shim (ViewPort, queues, timers, storage) | +1–2 days | optional fidelity boost |
| QEMU emulator (FlipperZeroEmu) bring-up as a fidelity gate | +2–4 h setup, uncertain | young project |

## 7. Limitations and risks

- **API drift (shim vs SDK).** The shim mirrors the SDK by hand. Keep `ufbt` builds in the loop (it compiles against the real headers) and let host compile failures surface missing symbols. Behavioral drift (subtle clipping, alignment, font metrics) is only caught by u8g2 parity and device spot-checks.
- **Graphics fidelity.** u8g2-derived primitives/fonts are exact; a hand-rolled font and a simplified line/circle rasterizer are not. Icons, XBM, compressed bitmaps, and rotation are extra work.
- **Not emulated.** Storage/SD (including best-score persistence), notifications, LED/vibration, backlight, GUI service scheduling, and `InputType` filtering in `main.c`. Sim success does not guarantee device behavior.
- **Timing and input.** Host jitter, keyboard rollover/latency, no long-press/repeat by default, browser background-tab throttling (display only — the native sim keeps running unless paused when no page is connected).
- **64-bit host vs 32-bit ARM.** `size_t`/`long` widths, struct padding, and `printf` length modifiers differ. The game's fixed-width `int32_t`/`uint32_t` integer math (already the convention here) avoids most of this; sanitizers (`-fsanitize=address,undefined`) are a genuine bonus of the native build.
- **Two build descriptions.** `application.fam` + a sim Makefile; forgetting `"!sim"` breaks the FAP build, and adding a new `game_*.c` must be picked up by both (globbing `game*.c` in the Makefile helps). If `game.c` ever needs `furi.h` or storage, the sim breaking is a useful architectural signal.
- **Browser/server hygiene.** Bind to `127.0.0.1`, no auth on `/key` or `/launch`, never expose the dev server to a network.
- **Emscripten (if taken in Phase 2).** ~1–2 GB install, version pinning, blocking loops need Asyncify or a non-blocking loop, and module teardown on hot reload; not needed for Phase 1.
- **Full-firmware emulators are young.** FlipperZeroEmu (Nov 2026) and fapemu report broad but partial coverage; treat them as supplemental checks. `ufbt launch` on real hardware remains the final arbiter.

## 8. Recommendation

**Phase 1 — quick win (~1 day).**
1. `sim/include/gui/canvas.h` and `sim/include/input/input.h` + `sim/shim/canvas.c` (1024-byte framebuffer, primitives, simple bitmap text).
2. `sim/sim_main.c` (60 Hz accumulator loop, stdin key commands, stdout frames, dt clamp, `--seed`).
3. `sim/dev.mjs` (zero-dependency Node: `fs.watch` → clang → respawn → SSE frames + `POST /key` + error overlay + static page) and `sim/web/` (128×64 canvas at 6×, keyboard + on-screen buttons).
4. `sources=["*.c*", "!sim"]` in `application.fam`; `make sim`, `make dev`, `make device`.

_Success criteria:_ editing `game.c` and saving shows the change in the browser in under a second with no manual steps, no `.fap` build, and no device; `ufbt` still builds the FAP cleanly.

**Phase 2 — nice-to-haves, in order of value.**
1. u8g2 subset in the shim for pixel-exact text (if not already in Phase 1); XBM sprite drawing.
2. Emscripten/WASM target from the same sources for a static, serverless, shareable build (e.g., host on GitHub Pages for playtesting).
3. Record/replay + fixed-dt golden screenshots in CI, plus `-fsanitize` build for the game logic.
4. "Run on Flipper" button that invokes `ufbt launch`.
5. Optional full `main.c` shim, or wire FlipperZeroEmu/fapemu in as a pre-release fidelity check.

## Sources

- Flipper docs & firmware: app manifests (`sources`, exclusions) — https://developer.flipper.net/flipperzero/doxygen/app_manifests.html · Canvas API — https://developer.flipper.net/flipperzero/doxygen/canvas_8h.html · `scripts/fbt_tools/fbt_extapps.py`, `sconsrecursiveglob.py`, `applications/services/gui/canvas.c` + `canvas.h`, `applications/services/input/input.h`, `lib/u8g2/*`, `documentation/UnitTests.md` — https://github.com/flipperdevices/flipperzero-firmware
- ufbt — https://github.com/flipperdevices/flipperzero-ufbt
- Emulators / prior art: FlipperZeroEmu — https://github.com/KaraZajac/FlipperZeroEmu · d4rks1d33 — https://github.com/d4rks1d33/Flipper-Zero-Emulator · fapemu — https://github.com/zdstudios/Flipper-Zero-Emulator · flippulator — https://github.com/Milk-Cool/flippulator · flipperzero_sim — https://github.com/anna-oake/flipperzero_sim · DataRail — https://datarail.org/flipperzero · narval — https://github.com/koloideal/narval
- Hardware-in-browser tools: Flipper Lab — https://lab.flipper.net · FLIDE — https://flide.io · DolphinLink — https://github.com/blaze6950/DolphinLink

_Star counts, feature claims, and dates are as of December 2026 and were taken from READMEs, pages, and search results; none of the third-party emulators was executed for this note._