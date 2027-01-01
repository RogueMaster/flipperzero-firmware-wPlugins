# Fishing Game Ideas for Flipper Zero — "Pocket Angler"

Status: brainstorm / research. No code yet. Target: a new external FAP (e.g. `appid` `pocket_angler`, separate from the `flap_runner` skeleton in this repo). Hardware: 128x64 1-bit, 6 buttons (Up/Down/Left/Right/OK/Back), STM32WB55 (64 MHz M4, 256 KB RAM), C, ViewPort/Canvas API, 20–30 FPS, tiny 10x10 icon, no external assets.

## 1. Core fantasy & vibe

**What makes Cast n Chill (Wombat Brawler) relaxing:** you choose cast distance, the world goes quiet while you wait, and the fight is *reading the fish* rather than mashing — bubbles/thrashing mean "stop reeling", over-reeling goes slack and the lure pops out, there is no game-over, and catches feed a gentle loop (sell → upgrade rod/line → new spots → logbook).

**What that becomes on a 1-bit pocket screen:** calm comes from rhythm and restraint.
- Silence is the feature: a still horizon, one bobbing float, drifting clouds, mostly white pixels.
- Waits are short (2–6 s, not 20 s): the screen is always on and battery is finite.
- Every failure is soft: spook = 2.5 s, snap = lose the fish, retry immediately.
- One thumb, one button in the hot path (OK); everything else is menus.
- Generous windows (1 s strike, wide tension safe zone) because you cannot stare at a Flipper.

**Design pillars:** (1) most of the time nothing happens, on purpose; (2) play uses only OK, Back is never part of play; (3) a trip is 6 casts (~2 min) and always saves a result; (4) keep ≥ 40 % of the playfield white — contrast is our only colour; (5) never wait > 6 s with no input or change.

**Does not translate:** colour/lighting, 3D fish, long idle waits, ambient audio loops, passive/idle mode (apps do not run in background), co-op, inventory screens, gestures.

## 2. Concepts

### A. Pocket Angler — "Cast & Chill Pocket" (recommended)
- **Pitch:** one dock, one float, one thumb: cast with a power bar, wait, strike on "!", then hold/release to manage tension — six casts per trip.
- **Loop:** title → dock → cast (power bar) → wait (nibbles, bite) → strike → tension fight → catch card (auto-sell) → ×6 → trip summary → shop/next trip.
- **Buttons:** OK = cast/lock/strike/hold-to-reel (whole game). Up/Down = shop + log menus. Left/Right = dock tabs (Shop / Log / Cast). Back = pause overlay only.
- **Session:** 6 casts ≈ 1.5–3 min; "one more cast" is 10–20 s. **Difficulty:** per-species pull patterns (jitter → runner → diver → leaper), longer fights with rarity, no lives.
- **Progression:** coins → Rod (reel speed, strike window), Line (snap threshold), Bait (faster bites, +luck); fish log (6–12 species, best size each); best trip score.
- **1-bit mapping:** 3-band layout (status bar / water / HUD), float, 3–5 px fish shadows, dither depth bands, tension gauge with a filled safe zone (mockups in §5).

### B. Ice Hole
- **Pitch:** a vertical screen finally makes sense: pick one of 3 holes/depths, jig the lure, lift fish straight up through the ice.
- **Loop:** Up/Down select hole → OK jigs the lure in rhythm (1D vertical chase) → bite → hold OK to lift while it head-shakes (release on the shake) → fish through the hole.
- **Buttons:** Up/Down holes; Left/Right switch lake (2); OK jig + lift; Back pause. Uses all six, so less ergonomic than A. **Session:** 60–90 s, twitchier.
- **Progression:** punch deeper holes (coins), 3 species sets, catch log. **Difficulty:** shake timing tightens with depth; misses steal bait.
- **1-bit mapping:** white ice sheet, three 5 px black holes at top, vertical line into a 50 % dithered water column, rising fish silhouettes, lift bar on the right.

### C. Zen Pier (one-button)
- **Pitch:** a 30-second meditation: cast/wait/catch runs automatically, you press OK once per cast at a shrinking timing window — rhythm game disguised as fishing.
- **Loop:** scene auto-plays → one prompt → tap OK in window → catch or "got away" (no penalty) → combo grows. **Buttons:** OK only; Back exits. **Session:** 30–60 s, score = strike streak.
- **Progression:** 5 "moods" (dawn, noon, dusk, night, rain) unlocked by streak; each swaps dither density and a fish silhouette set. **Difficulty:** window shrinks 400 → 150 ms, floor 150 ms.
- **1-bit mapping:** one wide horizon, big single timing bar (8 px) at the bottom, 3-frame fish. **Verdict:** cheapest to build, least "fishing" — best as a mode inside Pocket Angler.

### D. Pond Keeper (collector, no-fail)
- **Pitch:** no fight — a top-down pond to stock and fill a logbook grid with silhouettes.
- **Loop:** Left/Right moves a cursor along the shore → OK drops bait → a shadow appears → OK when it passes the cursor → it jumps into the logbook.
- **Buttons:** Left/Right cursor, Up/Down logbook, OK bait/catch, Back pause. **Session:** 1–2 min.
- **Progression:** 6×4 logbook (50 % dither = unseen, solid = caught), pond "trust" changes which fish appear; no currency. **Difficulty:** fish get faster and rarer as the grid fills.
- **1-bit mapping:** 25 % dither pond, 6x3 fish sprites, 6×4 logbook page. **Verdict:** highest retention, no tension, most UI work.

| Concept | Dev cost | Session feel | Fit to Cast n Chill | Main risk |
|---|---|---|---|---|
| A Pocket Angler | Medium | 2–3 min, calm | High (cast→wait→fight) | fight tuning on device |
| B Ice Hole | Medium | 1 min, twitchy | Low | 6-button layout, vertical art |
| C Zen Pier | Very low | 30 s, meditative | Medium | shallow after 3 plays |
| D Pond Keeper | Medium-high | 1–2 min, collect | Low-medium | UI-heavy, no tension |

## 3. Recommended MVP: Pocket Angler

**Why A:** it keeps the three things that make Cast n Chill work (chosen cast distance, quiet wait, reading the fish during the fight), plays with one thumb on OK, and every part has a clean 1-bit representation. B, C, D become later spots/modes, not the MVP.

**MVP scope (in):** 1 spot ("Old Dock"), power cast → 3 zones (Near/Mid/Far) + perfect-cast sweet spot; wait with nibbles and bite → strike window; hold-to-reel tension fight (safe zone, telegraphed bursts with bubbles + "THRASH", snap, slack escape); 6 species × 3 size classes × 4 rarities; trip = 6 casts; catch card, trip summary, best score; save (coins, Rod/Line/Bait levels, logbook bitmask, best size/score); a few Notification API cues, toggleable.

**MVP scope (out):** multiple spots, weather, day/night, bait/lure selection, inventory/sell UI, rod–lure compatibility rules, passive mode, extra modes, cutscenes, localization.

| # | Milestone | Deliverable | Est. |
|---|---|---|---|
| M0 | Skeleton | app template, ViewPort, 30 Hz FuriTimer → `view_port_update`, input→event flags, title, Back exits, debug overlay (dt/fps) | 0.5 d |
| M1 | Cast → strike → catch | power meter, float anim, bite window, strike, catch card, 1 species, instant land, cast counter | 1–1.5 d |
| M2 | Fight | tension/distance/stamina, burst telegraph, snap/slack, 3 species, on-device tuning | 1.5–2 d |
| M3 | Content & scoring | 6-species table, sizes, rarity, perfect cast, trip summary + score | 1 d |
| M4 | Save & dock | Storage API save/load, shop (3 upgrades), log grid, upgrade effects | 1 d |
| M5 | Polish | audio sequences, dither tiles, transitions, icon, `.fap`, README | 1–2 d |

**Cut list:** multi-spot map; day/night; weather; multiple lures; storage capacity; manual sell screen (auto-sell on catch); swim-away cutscenes; tutorial beyond 2 hint lines; extra save slots.

## 4. Mechanics deep-dive (Pocket Angler)

All numbers are first guesses — keep them in `const` tables and tune on device. Use milli-units (`×1000`, as in `game.h`'s `*_mp`) so everything is integer.

**4.1 Cast power timing.** OK starts a ping-pong meter, `p` sweeps 0→1000→0 at ~900/s (~1.1 s per pass); OK again locks it. Zone: NEAR < 334, MID 334–666, FAR ≥ 667 (sets fish-table bias + depth row). Sweet spot per zone: NEAR 200, MID 500, FAR 880, tolerance ±70 → PERFECT (+1 luck, ×1.1 coins), drawn as a 1 px tick above the bar. Float x = 20 + p×72/100 px. Early OK in WAIT reels in.

**4.2 Bite.** `T = 1800 + (rng % 3200) − 400×min(bait_lvl,3)` ms (floor 900). 0–2 nibbles first: float dips 2 px for 120 ms + ripple (+ quiet tick); pressing OK on a nibble = spook (lose 1 bait charge, 2.5 s quiet, re-roll). Real bite: float plunges 6 px, inverted "!" badge, window `1100 + 150×rod_lvl` ms to press OK → hooked. Miss: fish leaves, no penalty, bait kept, next bite in 1.5–3 s. Only a fresh Press edge counts; 120 ms lockout after the bite starts.

**4.3 Reel / fight (hold-based, reading the fish).** State: `tension` 0–1000, `distance` 100→0, `stamina` 100→0, `bursting`, `burst_timer`.
- Hold OK: `tension += reel_torque` (320/s + fish strength), `distance -= 10/s`. Release: `tension -= 300/s`, `distance += 2/s` (`+8/s` while the fish runs).
- Bursts: period 1.5–3 s, duration 0.5–1.6 s, strength 400–900/s, telegraphed 400 ms early by 3 bubbles + "THRASH!" (sound only for Rare+). Holding during a burst: `tension += strength`, `distance += 2/s` (bad). Released during a burst: tension decays, `distance += 8/s` (safe, loses line). Optimal play: let go on telegraph, reel between bursts.
- Snap: `tension ≥ 900 + 30×(line_lvl−1)` held 350 ms → fish lost. Slack: `tension < 120` for 1500 ms → hook pops out (Cast n Chill's lure pop-out).
- Stamina: each burst drains 12–25; at 0 the fish stops bursting (victory cruise). LANDED at `distance = 0`. Target: 4–8 s Common, 8–14 s Rare. Feedback: gauge with `#` safe zone + `^` marker, bubbles, 1 px fish shake, integer-Bresenham line, 1 px jolt only on Rare+ snap.

**4.4 Fish table (Old Dock).**

| Species | Pull pattern | Rarity | cm | Base | Zone |
|---|---|---|---|---|---|
| Minnow | Jitter: weak 0.4 s bursts, fast cycle | Common | 5–14 | 5 | Near |
| Perch | Runner: 0.5 s bursts every 1.4 s | Common | 12–30 | 5 | Near/Mid |
| Bream | Diver: 1.4 s slow bursts, medium | Common | 20–46 | 5 | Mid |
| Pike | Leaper: short, sharp spikes | Uncommon | 38–92 | 15 | Mid/Far |
| Catfish | Diver: heavy, long stamina, slow reel | Rare | 60–130 | 40 | Far |
| Golden Carp | Alternates Runner/Diver | Legendary | 30–70 | 150 | Far; only with perfect cast or luck ≥ 2 |

Size uniform in `[min, max]`, stored in cm. Coins = `(base + cm × tier_mult) × (perfect ? 11 : 10) / 10` with tier_mult C=1, U=2, R=4, L=8 (38 cm Golden Carp = 150 + 304 = 454).

**4.5 Rarity & luck.** Integer weights: Common 1000, Uncommon 340, Rare 110, Legendary 12 (×10); exclude far-only rows in Near; pick by cumulative integer compare on `rng % total`. Luck steps: perfect cast +1, bait_lvl +1 (max +3); if luck ≥ 2, roll twice, keep the rarer. Pity: first cast of a new save is forced Common with no bursts.

**4.6 Locations / depth.** MVP: one spot, the three cast zones are "depth" (depth band 3 rows tall of 50 % dither). Post-MVP spots are data rows (fish table + sweet spots + backdrop): Old Dock → Pond → Night Pier → River → Ice, unlocked by coins + catch count.

**4.7 Economy & upgrades (dock).** Fish auto-sell on catch. Rod I→II→III: +2/s reel speed and +150 ms strike window per level (120 / 400 coins). Line I→II→III: +30 snap threshold per level (100 / 350). Bait ×5: 30 coins, faster bites + 1 luck, one charge per catch. Save (~32 B): magic `PANG`, version, coins, rod, line, bait, best_trip, best_cm, total_casts, total_catches, seen_mask (uint32), crc16, at `APP_DATA_PATH("save.bin")`; written at trip end, purchase and exit; CRC mismatch → defaults.

**4.8 Scoring.** Trip score = coins + 25/perfect cast + 50/new species + 100/personal-best size. Summary shows score, coins, best fish, new species, "OK: next trip", "BACK: dock". Quitting mid-trip banks caught fish (never punitive), saves, returns to title.

## 5. Monochrome art direction

**Zoning:** status bar y 0–9 (text, coins; inverted for alerts); playfield y 10–51 (sky 10–23, waterline 24–25, water 26–51); HUD y 52–63 (hints or gauge). Never put anything critical in the status bar except the "!" alert.

**Dither vocabulary** (one texture per region, 1 px white gap between textures): solid black (fish, text, gauge fill); 50 % checker (`0b10101010` rows) for deep water and shadows; 25 % sparse dots for sky haze/shallows; 2 px-pitch horizontal dashes for the waterline; rings for ripples. Implement as 8x8 const XBM tiles via `canvas_draw_xbm`, or 1 px ticks with `ColorXor`.

**Sprites:** fish 7x3, 10x4, 14x6 px, two tail frames (swap one column); eye = 1 white pixel inside the black body; shadow fish = same shape in 50 % dither; float 3x5 px (ball + stick); "!" badge 9x11 inverted; bubbles 3x3 ring; dock 12x4 solid at the left edge.

**Fonts:** `FontPrimary` (8 px glyphs, 12 px leading) for names/titles/numbers; `FontSecondary` (7 px, 11 px leading) for hints; `FontBigNumbers` (15 px) only on the summary. One font per line; right-align numbers with `canvas_draw_str_aligned`. Alert text = white on black box; one 150 ms blink, no flashing loops.

**Animation:** 25–30 FPS, 1 px steps, phases from `furi_get_tick()` + a 16-entry integer sine LUT: waterline 1 px at 0.7 Hz, float 1 px at 0.35 Hz, clouds 1 px / 300 ms, shadows 1 px / 120 ms, bubbles 1 px / 80 ms, tension marker continuous. Transitions: 200 ms XOR row-wipe or a clean cut.

**Mockup 1 — WAIT (float drifting, bite alert).** Each char ≈ 2x2 px; the border is the frame.

```
+--------------------------------------------------------------+
| DOCK               BEST 34cm              $120               |
|                                                              |
|            .-""-.                     __                     |
|        .--(      )--.          .-.__.-'  '-.                 |
|   v        v           v                                     |
|                                                              |
|                                                              |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~|
|.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:.:|
|                                                              |
|                         o                                    |
|                         |                                    |
|                        ( )                                   |
|                                                              |
|          ><>                                                 |
|                                                              |
|                            !                                 |
|                           [OK]                               |
|                                                              |
|   .......      ..........       .......      .........       |
|--------------------------------------------------------------|
|  WAIT...  bite in 1-6s.  NIBBLE? hold still, wait for !      |
|  OK: strike ONLY when !        BACK: pause                   |
|  ROD 2   LINE 1   BAIT 3/5                                   |
|                                                              |
|                                                              |
+--------------------------------------------------------------+
```

**Bottom HUD during CAST (replaces the last rows):**

```
+--------------------------------------------------------------+
| CAST POWER                          NEAR | MID | FAR         |
| [##############|#############           ]  62%               |
|                ^ sweet spot (88% = FAR, +luck)               |
| OK: lock power    (meter sweeps 0-100% in 1.1s)              |
| BACK: pause                                                  |
+--------------------------------------------------------------+
```

**Mockup 2 — FIGHT (thrash telegraph: let go, then reel):**

```
+--------------------------------------------------------------+
| PERCH?  (unidentified)   DIST [##########........]           |
|                                                              |
|            .-""-.                     __                     |
|        .--(      )--.          .-.__.-'  '-.                 |
|                                                              |
|                                                              |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~|
|:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~:~|
| \                                                            |
|  \                                                           |
|   \       o   o   o                       __                 |
|    \   o        o                     .-'  '-.               |
|     \        THRASH!  LET GO!           __                   |
|      \                               ><((((( *>              |
|       \                                   ~~~                |
|        \                                                     |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~|
|--------------------------------------------------------------|
| TENSION  [..........######################........]          |
|                                   ^ 62                       |
| OK: HOLD = reel   RELEASE = let line out   (stay in SAFE)    |
| STAMINA [######........]    LINE 28 / 100  SNAP AT 95+       |
|                                                              |
+--------------------------------------------------------------+
```

**Catch card (replaces the HUD; fish sprite centered at 2x):**

```
+--------------------------------------------------------------+
|                 C A U G H T !                                |
|                                          * NEW *             |
|        .-""-.                                                |
|    ><(((((  o   >        GOLDEN CARP  (LEGENDARY)            |
|        '-..-'            38 cm     +454 coins                |
|                                                              |
|              OK: next cast    BACK: dock                     |
+--------------------------------------------------------------+
```

## 6. Audio (piezo speaker, Notification API)

Open the record (`furi_record_open(RECORD_NOTIFICATION)`), define one `static const NotificationSequence` per cue from `message_note_*`, `message_delay_*`, `message_stop`, send with `notification_message(notif, &seq)`. Sequences are async and cheap. The Flipper Zero has **no vibration motor** — no rumble.

| Event | Cue (notes → delay) | Length |
|---|---|---|
| Lock power / perfect cast | C5 40 ms (+ C6 30 ms after 50 ms if perfect) | 90 ms |
| Nibble | E4 30 ms, once per nibble | 30 ms |
| Real bite | E5 50 ms → A5 80 ms | 150 ms |
| Hooked | A5 60 ms | 60 ms |
| Thrash telegraph (Rare+) | D5, D5, D5 — 40 ms notes, 40 ms gaps, max 2/fight | 200 ms |
| Landed (Common/Uncommon) | C5→E5→G5, 60 ms notes | 250 ms |
| New species / Legendary | same arpeggio + C6, 80 ms notes | 350 ms |
| Snap / escape | A2 120 ms / flat B3 90 ms | 150 ms |

**Anti-annoyance rules:** no music, no ambient loop, no tick per reel step; silence is default; ≤ 1 cue per 150 ms; piezo is shrill on high notes (keep to C4–A5, short delays); never play a cue on a Back/exit transition; sound toggle in the pause overlay, persisted.

## 7. Controls & ergonomics

- **One-handed:** OK is the center of the D-pad cluster — palm the Flipper, play with the thumb. Back is a stretch away, which is why it is only pause; Up/Down only in menus; Left/Right only in the dock.
- **Events:** track holds with `InputTypePress` / `InputTypeRelease`; ignore `InputTypeRepeat` in the hot path; ignore `InputTypeLong` for OK in play — long-press fires ~0.5 s in and would turn "hold to reel" into a surprise. Return `true` from the input callback to consume every event.
- **Debounce:** 120 ms input lockout after each state transition; each state that accepts OK needs a fresh Press edge (the cast-lock press must not also strike); OK must be released before a new cast starts (no carry-over from the reel).
- **Back guard:** Back never cancels a cast/fight. On title it exits (save first); in play it opens the pause overlay: Resume / Sound on-off / Dock (quit). Quit banks caught fish, saves, returns to title. On the summary, Back goes to the dock. If the loader force-closes mid-trip, at most the current trip is lost because we save at every trip end and purchase. Up/Down repeat is fine in menus; Back closes submenus.

## 8. Risks & technical constraints (Flipper-specific)

- **Threading:** draw and input callbacks run on the GUI thread. Safe design: a `FuriTimer` at 33 ms that only calls `view_port_update()`; simulate inside draw with `dt = furi_get_tick() - last_tick` (uint32 subtraction is wrap-safe), clamped ≤ 100 ms; input sets event flags (same thread, no mutex). Never do Storage I/O in draw or in the timer.
- **Frame budget:** `canvas_clear` + redraw of a 1 KB framebuffer is fine; keep draw ≤ ~8–10 ms and < ~100 canvas calls. `canvas_draw_str` is expensive — format at most 3 numbers per frame into small stack buffers; never call text draw inside sprite loops.
- **Integer math only:** milli units for continuous values, xorshift32 RNG seeded from `furi_get_tick()`, 16-entry sine LUT, no `float` / `libm` in hot paths; percentages as 0–1000.
- **Memory:** FAPs load into RAM — keep binary < ~30–40 KB (const tables in `.rodata`; 6 species ≈ 200 B), state < 1 KB, zero `malloc` after init, no big stack arrays (`stack_size=4 * 1024` in `application.fam`). Canvas/Screen buffers are firmware-side.
- **Rendering pitfalls:** `ColorXor` leaves artifacts if a moving object is XORed without clearing its old position — redraw the background each frame or track what was XORed. Canvas clips automatically (x=140 is harmless).
- **Persistence:** Storage API calls take ms; write at trip end / purchase / exit only; versioned struct + magic + CRC16; `APP_DATA_PATH`; missing file = new save.
- **Battery & hardware:** backlight/speaker drain — short sessions, sparse sound; piezo is loud; no vibration motor; 1-bit only (dither, never anti-aliasing).
- **Tuning is the product:** fight numbers make or break it. Hidden overlay (hold Left+Right) showing tension/distance/stamina/dt/fps + seed/constant overrides; emulator for layout, device for feel. Biggest scope risk is building three concepts at once — ship A first.

## 9. Post-MVP idea backlog (ordered by value/cost)

1. **Spots as data:** Pond (easy commons), Night Pier (rarest at night), River (runners), Ice (concept B as a spot variant); unlock by coins + catch count.
2. **Fish log / encyclopedia:** silhouette grid (unseen = 50 % dither), per-species best cm, "???".
3. **Day/time variation:** RTC hour changes dither density and the fish table — variety, no pressure.
4. **Quests / permits:** 1-line goals ("land a 60 cm+ fish", "catch 3 pike") that unlock spots.
5. **Weather:** rain dither overlay + wind that speeds up the cast meter — cheap, sells the "chill".
6. **Lures/bait choice:** float / jig / spinner changing depth band and species table.
7. **Daily seed:** RNG seeded from RTC date → same "daily cast" for everyone, shareable 4-char code.
8. **Zen Pier mode (concept C):** 30 s one-button mode behind the logbook, reuses backdrop + fish.
9. **Tournaments:** optional 3-minute score attack with an on-device leaderboard.
10. **Pond Keeper (concept D):** only if collection proves popular; separate mode, reuses sprites.
11. **LED accents:** RGB LED flash via Notification sequences (if `message_led_*` exists in the target firmware — verify) for Rare+/snap.
12. **Tiny meta:** "cabin" wallpapers unlocked by milestones; pass-the-Flipper co-op trips.

## Sources

- Cast n Chill — official site (Wombat Brawler): https://www.wombatbrawler.com/cast-n-chill — mechanics (hold-to-cast distance, bubbles = stop reeling, slack, lure pop-out, active/passive, logbook, dock shop, spot unlocks)
- Cast n Chill on Steam: https://store.steampowered.com/app/3483740/Cast_n_Chill/
- Flipper GUI / ViewPort / Canvas + font metrics (FontPrimary 8 px, FontSecondary 7 px, FontBigNumbers 15 px; event-driven draw on the GUI thread): https://github.com/flipperdevices/flipperzero-firmware/tree/dev/applications/services/gui