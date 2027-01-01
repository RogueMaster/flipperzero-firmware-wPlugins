# Pocket Angler — UI/UX design research (Flipper Zero, 128 x 64, 1-bit)

> Status: UI/UX research and screen-level contract. No application code.
> Companion to [`fishing-game-ideas.md`](./fishing-game-ideas.md) (mechanics, art direction, milestones). Where the two disagree — e.g. coins in the top strip during play, or an `OK:STRIKE` hint while waiting — this file wins.
> Every font number below was **measured**, not estimated: the fonts and metrics were extracted from the SDK already installed for this repo (`~/.ufbt/current/firmware.elf`, firmware 1.5.1: `canvas_set_font`, `canvas_font_params`, decoded u8g2 glyph advance tables) and checked against `canvas.c` / `canvas.h` of tag `1.5.1`.

**Screen flow**

`Title -(OK)-> Dock [ CAST | FISH LOG | SHOP ] -(OK:CAST)-> Cast -> Wait -> Bite -> Fight -> Catch card -> ... x6 casts ... -> Trip summary -(OK)-> Cast, -(BACK)-> Dock`

In play, Back only opens Pause; Back in menus goes back one level; Back on Title exits the app (after saving). Quitting a trip takes two deliberate presses (END TRIP, then OK) and always lands on the Summary with fish banked.

**Reading the wireframes.** 64 columns x 32 rows, 1 cell = 2 x 2 px (the full 128 x 64 panel). The outer `+` / `|` is the panel edge. Text in the art is the literal copy, but art text is not glyph-scaled — §5 gives real pixel widths. Widget art (`[######]`) is symbolic: one art row stands for the real 8-px-high gauge. Coordinates in the spec text are pixels, 0-based, origin top-left, y down.

---

## 1. Principles for a 128 x 64 1-bit screen

### 1.1 What actually fits: measured type metrics (SDK 1.5.1)

| Font | Face, from `canvas_set_font` | Cap height / descender | Leading (default / min) | Average advance: lower / CAPS / digit | Max chars in 120 px | Hard max in 128 px |
|---|---|---|---|---|---|---|
| `FontPrimary` | `u8g2_font_helvB08_tr` (Helvetica Bold 8) | 8 / 2 px | 12 / 11 px | 5.6 / 7.4 / 6.0 px (space 3) | ~21 lower, ~16 CAPS, 20 digits | 22 / 17 / 21 |
| `FontSecondary` | `u8g2_font_haxrcorp4089_tr` | 7 / 2 px | 11 / 9 px | 4.7 / 6.0 / 5.7 px (space 2) | ~25 lower, ~20 CAPS, 20 digits | 27 / 21 / 21 |
| `FontBigNumbers` | `u8g2_font_profont22_tn` | 15 / 0 px | 18 / 16 px | fixed 12 px per glyph; charset is only `0-9` and ` *+,-./:` | 9 glyphs | 10 glyphs |
| `FontKeyboard` | `u8g2_font_profont11_mr` | 7 / 2 px | 11 / 9 px | fixed 6 px per glyph | 20 glyphs | 21 glyphs |

Assumptions baked into the table: ASCII only; `canvas_draw_str(canvas, x, y, s)` places x at the left edge and y on the **baseline** (verified: `AlignTop` adds the ascent, `AlignBottom` is the baseline, `AlignCenter` adds ascent/2); string width = sum of per-glyph advances from the font tables; "in 120 px" = content column x 4..123 (4 px margins each side); "hard max" = full 128 px.

What the numbers mean in practice:
- `FontBigNumbers` has **no letters, no `$`, no `%`**. It is a digits-only hero font: `34` = 24 px, `120` = 36 px, `1,250` = 60 px. Pair it with a `FontSecondary` unit (`cm`) or the coin glyph on the same baseline (`canvas_draw_str` both at the same y; there is no AlignBaseline enum).
- Longest comfortable hint: 22 chars in `FontSecondary` (`OK:SELECT  BACK:RESUME` = 118 px, the tightest string in the game). 23+ chars overflow 128 px — real rejected strings: `HOLD=REEL RELEASE=SLACK` (23 ch, 134 px), `UP/DOWN:BROWSE  OK:DETAIL` (25 ch, 136 px), `FASTER REEL, WIDER STRIKE` (25 ch, 129 px).
- Measure at runtime with `canvas_string_width()`; treat the §5 widths as expected values (they belong in the emulator smoke test).
- Keep baselines <= 61 px: descenders need 2 px below the baseline and the panel ends at y = 63.

### 1.2 Eleven rules

1. **One focal element per screen, one action per state.** If two things compete, hide one until the state resolves (during Wait there is nothing to press).
2. **Rule of three for text.** Outside the scene, a gameplay screen carries at most two text bits: WHERE (top-left) and ONE DATUM (top-right). Menu screens replace the scene with a list and may show 4–6 text bits.
3. **Whitespace is the art direction.** Calm screens keep >= 50 % of pixels white (Wait: 3 text bits, one bobber, two shadow fish). Silence is the feature — and it is why the inverted band on Bite and the black band on the Catch card can be tiny and still feel loud.
4. **Hierarchy by size, not decoration.** `FontPrimary` for titles, species names, list items, alert text; `FontSecondary` for everything else; `FontBigNumbers` for exactly one hero number per screen (catch size, price, trip score). Two fonts plus one hero number on a gameplay screen is the maximum.
5. **1-bit contrast: area > texture > outline.** Solid black = what must be seen now (fish body, gauge fill edge, alert band). 50 % checker = in-between or unknown (partial gauge cell, unseen species, depth). 25 % dots = ambient haze. 1-px lines = waterline, ripples, rules only. Inversion is a once-per-screen resource: the alert band **or** the selection bar, never both.
6. **No numbers in play.** Power, tension, distance, stamina and bite odds are shown as fill edge, fish position, bubbles and motion. Numbers appear only where the player decides (coins, price) and where they celebrate (size, score).
7. **Motion replaces widgets.** A 2-px bobber dip is the nibble counter; a ring `r = 3 -> 5` ripple is the ring gauge; the gauge fill edge is the needle. Motion budget: one primary mover + at most two ambient movers; 1–2 px steps; ambient <= 1 Hz, critical cues 3–8 Hz.
8. **Hide secondary info until needed.** Species is unknown until landed; rarity only on the card and in the log; coins only on Dock screens; the strike cue appears only when a strike is valid — showing it earlier teaches the reflex that spooks the fish.
9. **Timing windows beat urgency graphics.** Strike window 1.1 s (+0.15 s per rod level), burst telegraph 400 ms before the burst, slack grace 1.5 s, 120 ms input lockout after every transition. No countdown timers anywhere.
10. **Every sound has a visual twin on the same frame** (badge, invert, dip, fill edge). Sound is optional reinforcement: the piezo is shrill and the battery is small.
11. **No hint bar, no button instructions (2026-12-30).** Controls are self-explanatory: do not draw a bottom hint bar or on-screen text that explains what buttons do (`OK:BUY`, `BACK:DOCK`, `OK:NEXT`, `OK:STRIKE`, etc.). Show the world and the state, not the controller. Older sections and wireframes in this file that show a `KEY:VERB` hint bar are superseded by this rule.

---

## 2. Flipper conventions worth following

- **No hint bar / no button-instruction text.** Do not draw a bottom hint bar or on-screen text explaining what buttons do (`OK:...`, `BACK:...`, `KEY:VERB`); controls are self-explanatory. The bottom band (rows 52..63) is free for scene, HUD or whitespace, and must never be used to narrate the controller. Where wireframes later in this document still show a hint bar, rule 1.2 #11 wins.
- **Back means one thing per screen.** In play: Pause (never cancels a cast, reel or fight). In submenus: previous level. Log/Shop/Pause: back where you came from. Dock: Title. Title: exit app (save first). Pause's default row is RESUME and Back also resumes, so leaving a trip takes two deliberate presses.
- **Minimal chrome.** A FAP owns all 128 x 64: no title bars, no frames around lists, no dividers "for structure". The top strip is two text runs at (4, 9) and (124, 9) with nothing between. Indicators are content (`< 1/2 >`), not decoration.
- **Top-right status.** Exactly one datum, right-aligned at x = 124, baseline y = 9, `FontSecondary`: trip progress `2/6` during a trip; coins `$520` on Title, Dock and Shop; page `< 1/2 >` in Log. Never two values; never an alert (alerts live in the bottom band and on the focal element).
- **Inverted selection bar** (the stock Flipper list idiom): `box(4, y-10, 120, 13)`, `FontPrimary` white text at x = 10. Up/Down moves (key repeat is fine in menus), OK opens. Identical geometry in Dock, Log and Pause.
- **One thumb on OK.** The hot path (lock -> strike -> hold/reel) is OK-only. The D-pad is used in menus only. `InputTypeLong` and `InputTypeRepeat` are ignored in play, so "hold to reel" is a real Press/Release hold. 120 ms lockout after each state change; every state that accepts OK needs a fresh Press edge.
- **Transitions.** Hard cut, or a 120 ms 1-px row wipe (XOR rows top to bottom). No sliding or eased panels: they cost frames and look jittery when the only step size is 1 px. Transitions triggered by Back are silent.
- **Sound and LED are optional.** Default sound on but sparse (<= 1 cue per 150 ms), toggle in Pause, persisted, never audio-only. No rumble (there is no vibration motor).
- **No OS status bar.** FAPs draw full screen, so the top strip is the game's own chrome and must follow the two-slot grammar in §4.

---

## 3. Screen-by-screen

**Glyph legend** (for all wireframes)

```
+ - |    panel edge (x = 0/127, y = 0/63); inside is 64 cols x 32 rows, 1 cell = 2 x 2 px
#        solid black area; text inside # is reversed (white on black)
:        50% checker dither           .    25% sparse dots
~        waterline / wave dashes (1 px)          ( )   ripple rings
[######] one cell of the 8-cell meter; [###:::] = partially filled cell (checker)
o        bobber (3 x 5 px)             @    coin disc (5 x 5 px)
><>      fish sprite (7-14 px long, 3-6 px tall; its 1-px white eye is omitted in the art)
:<:>     shadow fish (50% checker copy of a sprite)          *   rarity pip (5 x 5 px)
Xxx      literal copy (exact; pixel widths in section 5 - the art is not glyph-scaled)
[#]      pager marker: 3-4 px square, filled vs empty; < > are the Left/Right affordance
```

**Screen contract** (purpose / focal element / HUD allowed / buttons)

| Screen | Purpose | Single focal element | HUD allowed | Buttons |
|---|---|---|---|---|
| Title | Mood and entry; show best catch | Bobber on the waterline + pulsing prompt | Coins (top-right), best line, hint bar | OK:START -> Dock, BACK:EXIT |
| Dock (hub) | Choose where to go | 3-row list CAST / FISH LOG / SHOP (not redrawn: it is the 3.9 list with title `OLD DOCK`) | Title, coins, hint bar | Up/Down, OK:SELECT, BACK:EXIT |
| Cast | Choose power (= zone) | Bobber sliding along the waterline + 8-cell power bar | WHERE, `n/6`, NEAR/MID/FAR labels, hint bar | OK:LOCK, BACK:PAUSE |
| Wait | Breathe; read nibbles | The bobber | WHERE, `n/6`, hint `BACK:PAUSE` only | BACK:PAUSE (OK is a trap here) |
| Bite | React within 1.1 s | Inverted `!` badge + inverted hint band | WHERE, `n/6` | OK:STRIKE, BACK:PAUSE |
| Fight | Read tension and bursts | 8-cell tension gauge + fill edge | WHERE, `n/6`, one contextual bottom-band message | Hold OK reel, release slack, BACK:PAUSE |
| Catch card | Reward and record | 2x fish sprite under the black band | Band title, NEW!/BEST! chip, name, rarity + pips, size, +coins | OK:NEXT, BACK:DOCK |
| Fish log | Collection browser | 3-row list with inverted selection | Title, `< p/m >`, hint bar | Up/Down row, Left/Right page, OK:VIEW, BACK:DOCK |
| Shop | Buy upgrades | Selected upgrade + hero price | Title, coins, description, price, hint bar | Left/Right item, OK:BUY, BACK:DOCK |
| Pause | Safe exit + sound | 3-row list, RESUME selected | Title, `n/6`, hint bar | Up/Down, OK:SELECT, BACK:RESUME |
| Summary | Close the trip | SCORE in `FontBigNumbers` | Title, `6/6`, score, two stat rows, hint bar | OK:NEW TRIP, BACK:DOCK |

### 3.1 Title

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|                                                          $120  |
|                   P O C K E T   A N G L E R                    |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                      a quiet fishing game                      |
|                                                                |
|                                                .-.             |
|                                                                |
|  BEST: PERCH 34 cm                                             |
|                                       o                        |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~o~~~~~~~~~~~~~~~~~~~~~~~~|
|                                     (   )                      |
|                                                                |
|  .:.:.:.:.:                                                    |
|                :<:>:                                           |
|                                                                |
|                                        .:.:.:.:.:.:.:          |
|    .:.:.:.:.:.:.:.:                                            |
|                                                                |
|                       PRESS OK TO START                        |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:START                                           BACK:EXIT  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Fonts:* title `FontPrimary` 89 px centred; tagline, best line and hints `FontSecondary`; `$120` `FontSecondary`. *Why it works:* one wordmark, one prompt and one vertical axis (title -> tagline -> bobber -> prompt) on the centre line, while coins and best catch hug the corners like margin notes. The bobber already sits on the waterline where it will sit in Wait, so the Title silently teaches the next screen's focal point. Motion is a 1-px bob plus a 1 Hz prompt pulse (`PRESS OK TO START`, 500 ms on/off, stops at the first OK): the pond breathes before the player touches anything. OK opens the Dock with CAST preselected.

### 3.2 Cast

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  OLD DOCK                                                 1/6  |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|       /  .-.                                                   |
|      /       .                                                 |
|     /             .                                            |
|#####                    .                                      |
|#####                          .   .                            |
|#####                                 oo                        |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~|
|                                    (   )                       |
|                                      .                         |
|                                      .                         |
|                                      .                         |
|                                                                |
|        NEAR                  MID                   FAR         |
|                                                        ^       |
|[######][######][######][######][######][######][###:::][      ]|
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:LOCK                                           BACK:PAUSE  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Spec:* 8-cell bar x 9..118, y 42..49 (cells 12 x 8 px, 2 px gaps); `^` is the sweet-spot tick (the FAR sweet spot at 88 % is shown); bobber x = 20 + power x 72 / 100 px, so scene and bar always agree; labels sit under the thirds. *Why it works:* the bobber over the waterline is the focal point because it *is* the meter's result — it slides right as power grows, so the eye reads power twice (scene + bar) without a single printed number. NEAR/MID/FAR sit under the thirds of the bar (not over the water) so the player maps power to zone before locking. `PERFECT!` (`FontPrimary`, 500 ms above the bar) is the only reward text; then the frame cuts to Wait.

### 3.3 Wait

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  OLD DOCK                                                 2/6  |
|                                                                |
|                                                                |
|                                                                |
|        .-.                                        .-.          |
|       /                                                        |
|      /      .                                                  |
|     /             .                                            |
|#####                     .                                     |
|#####                           .   .  o                        |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~o~~~~~~~~~~~~~~~~~~~~~~~~|
|                                    (    )                      |
|                                                                |
|  .:.:.:.:.:.:                                                  |
|                                ><>                             |
|         :<:>:                                                  |
|                                                                |
|                                                                |
|                                                .:.:.:.:.:.:    |
|                                                                |
|                  .:.:.:.:.:.:.:.:.:.:.:.:.:                    |
|                                                                |
|                                                                |
|~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ |
|                                                                |
|                                                                |
|                                                                |
|                                                    BACK:PAUSE  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Spec:* bottom band carries `BACK:PAUSE` only. Nibble = bobber dips 2 px for ~120 ms + one ring (`canvas_draw_circle(cx, cy, 3)` -> `r = 5` -> off, 3 frames); no text, no hint change. Ambient: bobber 1 px @ 0.35 Hz, waterline 1 px @ 0.7 Hz, two checker shadow fish drifting 1 px / 120 ms, one curious solid fish under the bait. *Why it works:* the screen deliberately offers no OK hint, because pressing OK during a nibble spooks the fish — advertising OK would train exactly the wrong reflex. The nibble is a dip and a ring, not a word, so the first text the player sees after casting is the bite. With ambient life carrying the silence, the two loud events (Bite, then the Catch card) never have to compete with anything else.

### 3.4 Bite

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  OLD DOCK                                                 2/6  |
|                                                                |
|                                                                |
|                                                                |
|        .-.                         #####          .-.          |
|       /                            ## ##                       |
|      /     .                       ## ##                       |
|     /          .                   #####                       |
|#####                .              ## ##                       |
|#####                     .         #####                       |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~(       )~~~~~~~~~~~~~~~~~~~~~|
|                                      o                         |
|                                      o                         |
|  .:.:.:.:.:.:                       \  /                       |
|                               ><###>                           |
|                                                                |
|                                                                |
|                                                                |
|                                                .:.:.:.:.:.:    |
|                                                                |
|                                                                |
|                  .:.:.:.:.:.:.:.:.:.:.:.:.:                    |
|                                                                |
|                                                                |
|################################################################|
|################################################################|
|###########################OK:STRIKE!###########################|
|################################################################|
|################################################################|
|################################################################|
+----------------------------------------------------------------+
```

*Spec:* badge 10 x 12 px inverted box with a white `!`, directly above the bobber; bottom band becomes `box(0, 52, 128, 12)` black with `FontPrimary` white text centred at x 64, baseline 61. Both appear on the same frame as the bite and hold solid (no blink). Missed window -> badge and band vanish, toast `TOO LATE` for 700 ms, back to Wait. *Why it works:* urgency is made of exactly two inverted shapes at maximum contrast on an otherwise unchanged white screen — the badge and the band — so peripheral vision catches it even when the player is not staring at the bobber. The 6-px plunge and the taut line are the third cue, and the 1.1 s window is generous enough that no countdown is needed. Reserving inversion for this one moment is what makes two small black shapes readable at arm's length; on a busier screen they would not carry.

### 3.5 Fight (reel)

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  OLD DOCK                                                 3/6  |
|                                                                |
|                                                                |
|        .:.:.:.:.:                                              |
|///                                                             |
|~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~|
|      .                                                         |
|         .                                                      |
|            .                                                   |
|               .                                                |
|                  .                                             |
|                     .  ######                                  |
|                        ######><                                |
|                        ######                                  |
|                                                                |
|                                                                |
|  .:.:.:.:.:.:.:                                                |
|                                            .:.:.:.:.:.:.:      |
|                +------------------------------+                |
|                |                              |                |
|[######][######][######][######][###:::][      ][      ][      ]|
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:HOLD REEL                                                  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

Thrash / danger state changes only the bottom band (plus bubbles):

```
+----------------------------------------------------------------+
|~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ |
|################################################################|
|################################################################|
|############################LET GO!#############################|
|################################################################|
|################################################################|
|################################################################|
+----------------------------------------------------------------+
```

*Spec:* gauge 8 cells x 9..118, y 42..49; roof rule at y 40..41 spans cells 3–6 (the safe band, 25–75 %), with 2-px legs. Full cells are solid; the cell containing the fill edge is 50 % checker, so the edge moves smoothly in 8 chunky steps. Fish x = 18 + distance x 70 / 100 px: position *is* distance. Bottom band states: calm `OK:HOLD REEL` (white, Secondary); burst telegraph/window or fill edge in cell 8 -> inverted `LET GO!`; fill edge in cell 1 for 0.6 s -> `REEL A BIT`. During telegraph + burst, three bubbles rise right of the fish (1 px / 80 ms) and the fish shakes 1 px (2 frames). Stamina has no widget: bursts simply stop. Species stays unknown (`OLD DOCK` stays WHERE) until the Catch card. *Why it works:* the busiest screen still owns one widget. Everything a dashboard would print is encoded where the eye already is: tension in the gauge under the thumb, distance in the fish's x, stamina in the absence of bubbles, danger in the bottom band. Because the band flips between three known phrases in the same spot, the player learns one place to look for "what does OK do right now" instead of parsing arrows, bars and numbers scattered over the screen.

### 3.6 Catch card

```
+----------------------------------------------------------------+
|################################################################|
|################################################              ##|
|#################CAUGHT!########################   NEW!       ##|
|################################################              ##|
|################################################################|
|################################################################|
|                                                                |
|       ########                                                 |
|    ## ##########   Golden Carp                                 |
|   ### ####### ##                                               |
|   ### ####### ##                                               |
|    ## ##########                                               |
|       ########                                                 |
|                                                                |
|                    LEGENDARY * * * *                           |
|                                                                |
|                                                                |
|                                                                |
|~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                    34 cm                                  +58  |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:NEXT                                            BACK:DOCK  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Spec:* band `box(0, 0, 128, 12)` black, `CAUGHT!` `FontPrimary` white (centred at x 32 when the chip is present, otherwise at x 64); chip = white `box(92, 0, 34, 12)` with black `FontPrimary` text — `NEW!` if first catch of the species, else `BEST!` if personal best, never both, none if neither. Right column at x 40: name `FontPrimary` baseline 19; rarity label `FontSecondary` baseline 30, then 4 px and 1–4 `*` pips (5 x 5 px, 7 px pitch; Common 1 ... Legendary 4; `LEGENDARY` + 4 pips = 84 px, ends at x 124); hero size `FontBigNumbers` + `cm` on baseline 50; `+58` `FontPrimary` right-aligned at 124, baseline 50. Fish 2x sprite 28 x 12 at x 6..34, y 14..25. Auto-sell happens on capture; the card is the receipt. OK:NEXT starts the next cast; BACK:DOCK goes to the Dock and ends the trip early through the Summary. *Why it works:* the card spends its loudness in one place — a 12-px black band across the top, earned once per catch — then returns to white. The 2x sprite is the focal element and deliberately matches the silhouette the player just read underwater, closing the read-the-fish loop. The right column is a strict descending scale (Primary name, Secondary rarity + pips, BigNumbers size), and `+58` is right-aligned so it reads as a reward slip, not one more stat.

### 3.7 Fish log

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  FISH LOG                                             < 1/2 >  |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|    :<:>:   ???                                                 |
|                                                                |
|                                                                |
|                                                                |
|  ############################################################  |
|  ############################################################  |
|  ##><###>##Perch######################################24 cm##  |
|  ############################################################  |
|  ############################################################  |
|                                                                |
|                                                                |
|                                                                |
|    ><>     Bream                                       41 cm   |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:VIEW                                            BACK:DOCK  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Spec:* 3-row list, 13 px pitch (baselines 22, 35, 48), selection `box(4, baseline-10, 120, 13)`; sprite x 6..20 (checker silhouette if unseen), `FontPrimary` name x 28, best size `FontSecondary` right-aligned x 124; unseen rows show `???` and no value. 6 species = two pages; Left/Right flips page (`< 1/2 >` top-right; arrows drawn only when there is a second page). OK:VIEW opens a detail card reusing the Catch card layout with `BEST 34 cm` and `CAUGHT x3` instead of `+coins`; its hints are `OK:BACK  BACK:DOCK`. *Why it works:* three rows per page is the sweet spot at 64 px: each row gets a 13-px band, enough for a Primary name and a right-aligned Secondary size, while the page stays airy. Unseen species are checker silhouettes with `???`, which sells the collection without leaking names. The selected row uses the same inverted bar as Pause and the Dock, so the screen teaches its own navigation, and paging is announced by both a wordless indicator (`< 1/2 >`) and the Left/Right buttons.

### 3.8 Shop (upgrades; later, location select)

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  SHOP                                                    $520  |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                        ROD II < # . . >                        |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                      FASTER REEL + STRIKE                      |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                            @ 4 0 0                             |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:BUY                                             BACK:DOCK  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Spec:* carousel of the three upgrades; name `FontPrimary` + roman level (`ROD II`) baseline 18; right after 8 px the pager `< # . . >` (3 x 3 px chevrons, 3 squares, 3 px gaps) driven by Left/Right; description `FontSecondary` centred baseline 29 (<= 108 px: `FASTER REEL + STRIKE` 104, `HOLDS MORE TENSION` 98, `FASTER BITES, +1 LUCK` 104); price row baseline 47: coin disc 5 x 5 + `FontBigNumbers` centred as a group. Affordability: coins >= price -> `OK:BUY  BACK:DOCK`; otherwise the left hint becomes `NEED 280 MORE` (`FontSecondary`, 72 px; number = price - coins) and OK does nothing. At max level the price row shows `MAX LEVEL` (52 px) and OK:BUY is not offered. When multiple spots exist, location select is this carousel with a 2x scene backdrop instead of a price. *Why it works:* a one-item carousel removes the list-juggling of name + level + price + description inside 120 px: one upgrade, one sentence, one hero price, three tiny dots. Level is folded into the name (`ROD II`) so progress needs no extra widget, and the pager doubles as the Left/Right affordance. Affordability is expressed by the presence of `OK:BUY` (and the reason shown in its place), which avoids inventing a "disabled button" style in 1-bit.

### 3.9 Pause

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  PAUSED                                                   3/6  |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  ############################################################  |
|  ############################################################  |
|  ###RESUME###################################################  |
|  ############################################################  |
|  ############################################################  |
|                                                                |
|                                                                |
|                                                                |
|     SOUND:ON                                                   |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|     END TRIP                                                   |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:SELECT  BACK:RESUME                                        |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Spec:* 3-row list as in Log; rows `RESUME`, `SOUND:ON|OFF`, `END TRIP`; default selection RESUME; title `PAUSED` `FontPrimary`; `3/6` top-right; hints `OK:SELECT  BACK:RESUME` (118 px, the tightest string in the game). END TRIP -> Summary with fish banked, then OK:NEW TRIP / BACK:DOCK. *Why it works:* the paused scene is dropped rather than dimmed — at 128 x 64 a checker-dimmed background under a menu is mud, and an opaque three-row list is calmer and cheaper to draw. Reusing the Log list geometry means the player already knows the controls. Because RESUME is preselected and Back also resumes, leaving a trip takes two deliberate presses, and that second press ends on the Summary, never on an empty exit.

### 3.10 Trip summary

```
+----------------------------------------------------------------+
|                                                                |
|                                                                |
|  TRIP DONE                                                6/6  |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|                          SCORE  6 1 2                          |
|                                                                |
|                                                                |
|                                                                |
|~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ ~~~ |
|                                                                |
|                                                                |
|  COINS                                                   +184  |
|                                                                |
|                                                                |
|                                                                |
|  BEST FISH                                        Perch 34 cm  |
|                                                                |
|                                                                |
|                                                                |
|                                                                |
|  OK:NEW TRIP                                        BACK:DOCK  |
|                                                                |
|                                                                |
+----------------------------------------------------------------+
```

*Spec:* hero on baseline 28: `SCORE` `FontSecondary` right-aligned 6 px left of the digits, plus the score in `FontBigNumbers` (3 digits = 36 px, 4 digits = 48 px, `1,250` style with comma), centred as a group; wave rule y 33..34; two stat rows `FontSecondary`, baselines 41 and 50 (9 px pitch = `leading_min`), labels at x 4, values right-aligned 124: `COINS +184`, `BEST FISH Perch 34 cm`. Zero-catch trip: label becomes `QUIET TRIP`, value `none yet`; a `QUIET TRIP` with score 0 still shows `0`. OK:NEW TRIP goes straight to Cast; BACK:DOCK goes to the Dock. *Why it works:* one hero number, one rule, two rows: the card answers "how did the trip go?" at a glance and nothing else. Folding label and score onto one line keeps the whole card inside the 40 px between the top strip and the hint band without shrinking type below its minimum leading. The wave rule is the only ornament, and it ties the results card back to the water.

### 3.11 Cluttered vs decluttered (before / after)

```
+----------------------------------------------------------------+
|  OLD DOCK                 SCORE 1240  BEST 34cm                |
|  COMBO x3   STREAK 4       TIME 0:07  CAST 2/6                 |
|  ZONE: MID  DEPTH 2  WIND 2  CLEAR  LUCK +2 BAIT 3/5           |
|  WAITING FOR A BITE...  (zone table: NEAR/MID/FAR)             |
|  ~~~~ ===== ~~~~ ===== ~~~~ ===== ~~~~ ===== ~~~~              |
|    ><>   O o O   ) ) )   ? ? ?   ><>   ><>  (o) (o)            |
|   ^^^ bubbles  ^^^  fish 3  fish 4  shadows 5  6               |
|  STAMINA [###.....] 41%   TENSION [####....] 62%               |
|  [####][####][####][####][####][####][####][####]              |
|  LINE 78/100  DIST 72m  ROD II  LINE II  BAIT 3/5              |
|  SAFE ZONE 25-75  SNAP AT 90  SLACK < 12  HOLD OK              |
|  SPECIES? MINNOW PERCH BREAM PIKE CATFISH CARP                 |
|  RIPPLE x3  BUBBLES x2  NIBBLE IN 3..2..1  LUCK 2              |
|  TIPS: PRESS OK TO STRIKE! DON'T PRESS ON A NIBBLE             |
|  OK:STRIKE  UP:CAST  DOWN:REEL  LEFT:RIG  RIGHT:INFO           |
|  LONG OK:MENU  HOLD BACK:QUIT  LEFT+OK:STATS                   |
|  [####][####][####][####][####][####][####][####]              |
|  POWER 80%  SWEET 88%  PERFECT +LUCK  ZONE FAR                 |
|  FISH LOG 1/2  SEEN 2/6  COINS $120  TRIP 2/6                  |
|  ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~            |
|  (o) (o) (o)   ><>  ><>  ><>  ><>  ><>  ><>  ><>               |
|  WEATHER CLEAR  WATER 12C  DEPTH 2m  WIND NW 2                 |
|  BITE CHANCE 34%  WAIT 0.7s  NIBBLES 1  SPOOK RISK             |
|  BEST: PERCH 34cm  BREAM 41cm  CARP --  SEEN 2/6               |
|  [ OK ] STRIKE  [ UP ] CAST  [ DN ] REEL  [ LT ] RIG           |
|  [ RT ] INFO   [ BACK ] PAUSE   [ HOLD ] STATS                 |
|                                                                |
|################################################################|
|###########OK:STRIKE! UP:CAST DN:REEL LT:RIG RT:INFO############|
|################################################################|
|################################################################|
|################################################################|
+----------------------------------------------------------------+
```

**After = the Wait wireframe in section 3.3:** 3 text bits (`OLD DOCK`, `2/6`, `BACK:PAUSE`), 1 focal sprite, 0 numbers. The "before" is a faithful first draft of what 128 x 64 invites you to build: score, combo, timer, weather, zone, species table, stamina, tension, line, distance, power, luck, bait, log progress, bite odds, 20+ hint pairs and two stacked meters. What was cut, and where it went:

| Cut from Wait | Now lives |
|---|---|
| Score, coins, bait, rod/line levels, luck | Dock/Shop top-right datum, catch card `+coins`, Summary |
| TENSION / STAMINA / LINE / DIST / POWER numbers and percents | Fight gauge (tension), fish x (distance), bubbles stopping (stamina); Cast bar (power) |
| Zone table, depth, weather, water temp, wind | Not in MVP; if added later, as one top-strip word or a backdrop texture, never a text line |
| Species list, bite odds, countdowns, spook risk | Nothing — hidden until the bite; the fish is revealed on the Catch card |
| 20+ hints and button legend | One state-valid hint (<= 2 pairs); rules are taught by the alert band (`LET GO!`) and the Pause list |

**Test for every element:** if it is not needed for the next button press, or the next decision, it is not on this screen.

---

## 4. Cross-screen consistency

**HUD grammar**

| Slot | Position | Font | Content | Rules |
|---|---|---|---|---|
| Top-left | x 4, baseline 9 | `FontSecondary` in play; `FontPrimary` on menu screens | WHERE (`OLD DOCK`) or WHAT (`FISH LOG`, `SHOP`, `PAUSED`, `TRIP DONE`); none on Title | <= 10 chars |
| Top-right | right x 124, baseline 9 | `FontSecondary` | ONE datum: `2/6` trip progress in play; `$520` coins on Title/Dock/Shop; `< 1/2 >` page in Log | never two values, never an alert |
| Bottom band | y 52..63, baseline 61 | `FontSecondary` calm; `FontPrimary` on inverted `box(0,52,128,12)` | What OK/Back do now, or the one contextual message | <= 22 chars, <= 2 pairs; inverted only for alerts |
| Toast | bottom band, centred, baseline 61 | `FontSecondary` | Soft-fail copy for 700–900 ms: `TOO LATE`, `SPOOKED!`, `IT GOT AWAY`, `LINE SNAPPED` | replaces hints; hints return afterwards |

**Type scale usage.** `FontBigNumbers`: at most one per screen, the hero number only (catch size, price, SCORE); 2–4 glyphs; never in play, never a label, never a percentage. `FontPrimary`: screen titles, list items, species names, alert text on the inverted band, chips, `+coins`; 1–3 per screen. `FontSecondary`: everything else (top strip, hints, units, labels, values, descriptions, toasts). `FontKeyboard`: unused (fixed 6 px, digits/symbols only, no lowercase). Mixed sizes share a baseline: draw with `canvas_draw_str` at the same y, or with `canvas_draw_str_aligned` and the same `AlignBottom` y.

**Spacing grid.** Side margins 4 px (x 4..123); top 2 px, bottom 2 px; list rows 13 px pitch; stat rows 9–10 px pitch (`leading_min` 9); baseline gaps >= 10 px for `FontPrimary` lines and >= 11 px for `FontSecondary` (never below 9); minimum gap between any two elements 2 px; 4 px between groups; 8 px of air around the focal element where the screen allows. Gauge: cells 12 x 8 px, 2 px gaps, x 9..118, y 42..49; roof rule y 40..41; hint band starts at y 52 (2 px below the gauge). Inverted bars: 13 px tall (2 px top pad, 8 px cap, 2 px descender, 1 px bottom), text inset 6 px. Chips: text width + 8 px, 12–14 px tall.

**List component** (Dock, Log, Pause): 3 rows, baselines 22 / 35 / 48; selection bar `box(4, baseline-10, 120, 13)`; Primary label at x 10 inside the bar (x 28 in Log with a sprite), right value `FontSecondary` right-aligned at 124.

**Motion and transitions**

| Cue | Motion | Timing |
|---|---|---|
| Prompt | `PRESS OK TO START` on/off | 1 Hz (500 ms), stops at first OK |
| Idle water | bobber +-1 px, shadow fish drift 1 px | 0.35 Hz / 1 px per 120 ms |
| Nibble | bobber dips 2 px + ring `r = 3 -> 5 -> off` | 120 ms dip, 3 frames |
| Bite | badge + inverted band appear together, hold solid | same frame; 1.1 s window |
| Gauge | fill edge follows tension; partial cell drawn in checker | continuous, 8 chunky cells |
| Thrash | bubbles 1 px / 80 ms, fish shake 1 px (2 frames), band -> `LET GO!` | telegraph 400 ms before burst |
| Alert blink | only if needed: 3 Hz on/off (167 ms), one element | never more than one flashing element |
| Screen change | hard cut, or 1-px row wipe | 120 ms |
| Catch band | band grows 0 -> 12 px, chip appears (1-px overshoot allowed) | 60 ms, then still |

**Dither / texture grammar** (8 x 8 XBM tiles, LSB-first like `canvas_draw_xbm`; one texture per region, 2 px white gutter between textures, never text on a texture)

| Tile | Bytes (8 rows) | Density | Used for |
|---|---|---|---|
| `CHK50` | `AA 55 AA 55 AA 55 AA 55` | 50 % | deep water, unseen silhouettes, partially filled gauge cell |
| `DOT25` | `22 88 22 88 22 88 22 88` | 25 % | sky haze, distant depth bands, underwater floor speckle |
| `SHADE12` | `88 00 22 00 88 00 22 00` | 12.5 % | softest ambient shadow (far fish, sun haze) |
| `DROP` | 3 x 5 XBM `02 02 07 07 02` | - | bobber sprite |
| wave | 4 px on / 4 px off, row alternates y / y+1 | - | bottom wave band, Title and Summary rules (static dash variant) |

**Consistency rules (do / don't)**
- Do reuse the 8-cell meter for Cast power and Fight tension; don't invent a second bar style.
- Do keep the inverted band exclusive to alerts; don't invert hint bars for emphasis.
- Do right-align numbers at x 124 with `AlignRight`; don't left-align numeric columns.
- Do reserve `FontBigNumbers` for one hero number per screen; don't use it for counters like `3/6` or `+184`.
- Do state rarity in words (card, log detail); pips are decoration, never the only carrier.
- Don't change the top strip mid-state; the top-right datum changes only when the trip, page or coins change.

---

## 5. Micro-copy (cozy, short, measured)

Widths measured from the SDK 1.5.1 glyph tables; "fit" = <= 120 px. P = `FontPrimary`, S = `FontSecondary`, B = `FontBigNumbers`.

| String(s) | Font | Chars | px | Fit | Where / meaning |
|---|---|---|---|---|---|
| `POCKET ANGLER` | P | 13 | 89 | ok | Title wordmark |
| `a quiet fishing game` | S | 20 | 81 | ok | Title tagline |
| `PRESS OK TO START` | S | 17 | 90 | ok | Title prompt (1 Hz pulse) |
| `BEST: PERCH 34 cm` | S | 17 | 87 | ok | Title best-catch line |
| `OK:START` / `BACK:EXIT` | S | 8 / 9 | 44 / 46 | ok | Title hints |
| `OLD DOCK` | P, S | 8 | 54 (P) | ok | WHERE label: Primary on Dock, Secondary in play |
| `1/6`, `2/6`, `6/6` | S | 3 | 17–20 | ok | Trip progress datum |
| `NEAR` / `MID` / `FAR` | S | 4 / 3 / 3 | 24 / 16 / 18 | ok | Cast zone labels |
| `OK:LOCK  BACK:PAUSE` | S | 19 | 98 | ok | Cast hints |
| `PERFECT!` | P | 8 | 51 | ok | Cast sweet-spot flash (500 ms) |
| `BACK:PAUSE` | S | 10 | 56 | ok | Wait: the only hint |
| `OK:STRIKE!` | P | 10 | 59 | ok | Bite alert band (white on black) |
| `TOO LATE` / `SPOOKED!` / `IT GOT AWAY` / `LINE SNAPPED` | S | 8 / 8 / 11 / 12 | 44 / 44 / 56 / 64 | ok | Toasts: missed strike, OK on a nibble, slack escape, over-tension |
| `OK:HOLD REEL` / `REEL A BIT` | S | 12 / 10 | 64 / 48 | ok | Fight calm band / slack-risk band |
| `LET GO!` | P | 7 | 42 | ok | Fight alert band (thrash or gauge cell 8) |
| `CAUGHT!` | P | 7 | 49 | ok | Catch card band |
| `NEW!` / `BEST!` | P | 4 / 5 | 29 / 31 | ok | Catch chip (NEW! wins over BEST!) |
| `Golden Carp` | P | 11 | 62 | ok | Longest species name (x 40..102) |
| `COMMON` / `UNCOMMON` / `RARE` / `LEGENDARY` | S | 6 / 8 / 4 / 9 | 40 / 52 / 24 / 54 | ok | Rarity label; `LEGENDARY` + 4 pips = 84 px, x 40..124 |
| `34 cm` | S | 5 | 27 | ok | Size unit, baseline-aligned to the BigNumbers value |
| `+58` / `+454` | P | 3 / 4 | 18 / 24 | ok | Coins earned on the card |
| `OK:NEXT  BACK:DOCK` | S | 18 | 92 | ok | Catch card hints |
| `FISH LOG` | P | 8 | 48 | ok | Log title |
| `< 1/2 >` | S | 7 | 29 | ok | Page datum with arrows (arrows only if 2+ pages) |
| `???` | P | 3 | 18 | ok | Unseen species; no size value |
| `NO FISH YET` | S | 11 | 54 | ok | Empty log, one centred line |
| `OK:VIEW  BACK:DOCK` / `OK:BACK  BACK:DOCK` | S | 18 | 90 / ~90 | ok | Log hints / detail hints |
| `SHOP` | P | 4 | 29 | ok | Shop title |
| `FASTER REEL + STRIKE` / `HOLDS MORE TENSION` / `FASTER BITES, +1 LUCK` | S | 20 / 18 / 21 | 104 / 98 / 104 | ok | Upgrade descriptions |
| `NEED 280 MORE` | S | 13 | 72 | ok | Shop, unaffordable: replaces OK:BUY (number = price - coins) |
| `MAX LEVEL` | S | 9 | 52 | ok | Shop, no further upgrade |
| `OK:BUY  BACK:DOCK` | S | 17 | 86 | ok | Shop hints (only when affordable) |
| `PAUSED` | P | 6 | 42 | ok | Pause title |
| `RESUME` / `SOUND:ON` / `SOUND:OFF` / `END TRIP` | P | 6 / 8 / 9 / 8 | 43 / 56 / 50 / 48 | ok | Pause rows |
| `OK:SELECT  BACK:RESUME` | S | 22 | 118 | tight | Pause hints — the longest string in the game |
| `TRIP DONE` | P | 9 | 56 | ok | Summary title |
| `SCORE` / `612` / `1,250` | S, B | 5 / 3 / 5 | 30 / 36 / 60 | ok | Hero line, baseline-aligned |
| `COINS` / `+184` | S | 5 / 4 | 26 / 21 | ok | Summary row 1 |
| `BEST FISH` / `Perch 34 cm` | S | 9 / 11 | 46 / 54 | ok | Summary row 2 |
| `QUIET TRIP` / `none yet` | S | 10 / 8 | 48 / 36 | ok | Summary zero-catch variant |
| `OK:NEW TRIP  BACK:DOCK` | S | 22 | 110 | ok | Summary hints |
| `OK:SELECT  BACK:EXIT` | S | 20 | 100 | ok | Dock hub hints |

**Rejected for overflow** (listed so nobody re-introduces them): `HOLD=REEL RELEASE=SLACK` (23 ch, 134 px), `QUICKER BITES, MORE LUCK` (24 ch, 123 px), `FASTER REEL, WIDER STRIKE` (25 ch, 129 px), `UP/DOWN:BROWSE  OK:DETAIL` (25 ch, 136 px).

**Voice.** Lowercase, quiet taglines (`a quiet fishing game`); ALL CAPS for hints and state labels (pixel caps are cleaner). Failures are gentle and blame nobody: `IT GOT AWAY`, `SPOOKED!`, `QUIET TRIP`, `none yet` — no "FAIL", no "GAME OVER", no exclamation except at the catch and the bite.

---

## 6. Accessibility and legibility at 1x pixel scale

- **Pixel-exact type only.** The four built-in fonts are bitmap fonts — no antialiasing, no scaling. Never fake a smaller or larger size; pick the font that is right, or convey the value as a shape.
- **Text only on pure white or pure black.** Never on checker or dots (contrast collapses). If a label must sit over the scene, give it a white chip or 2 px white padding; in play, text lives only in the top strip and bottom band, both on white.
- **Minimum sizes.** Smallest text is 7 px cap height (`FontSecondary`); anything read at arm's length while playing (alerts) is 8 px+ (`FontPrimary`). Smallest meaningful shape is 5 x 5 px (pip, coin); the threat badge is 10 x 12 px. 1-px detail (waterline, ripples, rules) is decorative only and never carries state alone.
- **Spacing.** 4 px to panel edges, 2 px minimum between any two elements, 2 px below descenders clear of the next element, >= 6 px between text lines in menus (9–11 px baseline pitch). Don't let two filled textures touch: 2 px white gutter.
- **Inverted elements.** Selection bar and alert band are 12–13 px tall so the 7–8 px cap plus pads fit; chips 12–14 px. White-on-black is as strong as black-on-white; white-on-checker is not readable at 1x — avoid.
- **State without colour.** Rarity = words + pip count; state = shape, position or inversion. Run the squint test on the wireframes: the light/dark balance alone must point at the focal element.
- **Motion.** One primary mover, <= 2 ambient movers. Alerts hold solid (no strobe); any blink is <= 3 Hz and limited to one element; the prompt pulses at 1 Hz. Nothing critical is a single frame: the nibble dip precedes the bite; the telegraph precedes the burst by 400 ms.
- **Timing.** Windows are generous and independent of reading speed: 1.1 s strike, 400 ms telegraph, 1.5 s slack grace, 700–900 ms toasts, 120 ms input lockout. No cue needs a reaction faster than 300 ms.
- **Sound.** Never audio-only feedback; the toggle lives in Pause row 2 and persists.

---

## 7. Component kit (drawing recipes)

Keep these as the only primitives the screens call; sizes in pixels.

| Component | Size / position | Recipe | Used in |
|---|---|---|---|
| `status_strip(where, datum, menu)` | baseline y 9 | `canvas_draw_str(4, 9, where)` (Secondary in play, Primary on menu screens); `canvas_draw_str_aligned(124, 9, AlignRight, AlignBottom, datum)` | all |
| `hint_bar(left, right)` | band y 52..63, baseline 61 | Secondary; left at x 4, right aligned at 124; <= 22 chars total | all calm states |
| `alert_bar(text)` | `box(0, 52, 128, 12)` | fill black; Primary white, `canvas_draw_str_aligned(64, 61, AlignCenter, AlignBottom, text)` | Bite, Fight alert (`LET GO!`) |
| `toast(text)` | bottom band centre, baseline 61 | Secondary centred, no box; 700–900 ms, then back to `hint_bar` | failure / miss copy |
| `meter8(value, safe_lo, safe_hi)` | 8 cells 12 x 8, gap 2, x 9..118, y 42..49 | per cell: empty = 1-px `frame(x, 42, 12, 8)`; full = `box(x, 42, 12, 8)`; partial = frame + CHK50 clipped; safe roof = `line` at y 40 from cell[lo].x to cell[hi].x+11, plus 2-px legs down at both ends. Cast variant: 1-px `^` tick at x = 9 + sweet x 110/1000 (88 % -> x 106), no roof, plus a 2-blink white notch on PERFECT. Fight variant: roof over cells 3–6; alert when the fill edge is in cell 8 | Cast, Fight |
| `selection_bar(y)` | `box(4, y-10, 120, 13)` | fill black; Primary white text x 10, baseline y | Dock, Log, Pause |
| `list_rows(n)` | 3 rows, baselines 22 / 35 / 48 | sprite x 6..20 (or none), Primary x 28 (bar x 10), right value Secondary aligned 124 | Dock, Log, Pause |
| `chip(text)` | h 12–14, w = `canvas_string_width(text)` + 8 | black chip with white Primary text (on white), or white chip with black Primary text (on the black band) | `NEW!`, `BEST!` |
| `alert_badge()` | 10 x 12 | `box(x, y, 10, 12)` black + white `!` (Primary or XBM) | Bite |
| `bobber` | 3 x 5 XBM | `02 02 07 07 02` (stem, ball, nub), drawn at (x, waterline - 4) | Title, Cast, Wait, Bite |
| `ripple(cx, cy)` | r 3 -> 5 | `canvas_draw_circle(cx, cy, r)`, 2 frames then off | nibble, bite splash, catch |
| `wave_line(x0, x1, y, phase)` | 1-px dashes | for x in x0..x1: `pixel(x, y + (((x + phase) >> 2) & 1))`; phase += 1 per 300 ms; static variant for rules | Title, Catch and Summary rules, bottom wave band (the waterline itself is a solid 1-px line) |
| `star_pip(n)` | 5 x 5, pitch 7 | XBM `04 0E 1F 0E 0A` (bit 0 = left); 1–4 pips after the rarity label + 4 px | Catch card, Log detail |
| `coin_glyph` | 5 x 5 | `disc(cx, cy, 2)` + 1 white highlight pixel; 4 px gap to the number | Shop price; card `+coins` optional |
| `fish_sprite(size)` | 7 x 3, 10 x 4, 14 x 6 | solid XBM, 2 tail frames (flip the last column), 1 white eye pixel; shadow = same sprite blitted with CHK50; 2x draw (28 x 12) for the Catch card | Wait, Bite, Fight, Catch, Log |
| `row_wipe()` | full screen | for y in 0..63: draw a 1-px wipe line at y (or XOR rows 0..y); 120 ms total | transitions |
| `prompt_pulse(text)` | baseline 48 centre | Secondary text, 500 ms on / 500 ms off, stops after first OK | Title |

**Implementation notes**
- Integer math only: animation phase from `furi_get_tick()` (`dt` in ms), 16-entry sine LUT for the 1-px bob, or the triangle sequence `0, 1, 1, 0, -1, -1`.
- Full redraw each frame at 25–30 fps after `canvas_clear()`; no partial invalidation. Avoid `ColorXor` on moving objects (stale artifacts) — draw `CHK50` / `DOT25` with `canvas_draw_xbm` or a dot loop.
- Format at most 3 numbers per frame into stack buffers; report `canvas_string_width()` diffs against section 5 in the emulator smoke test.
- Draw order on the Catch card: band -> chip -> sprite -> text; on Bite: scene -> badge -> alert bar (the badge is never covered).

---

### Verification notes

- Font mapping and parameters: `canvas_set_font` (firmware 1.5.1: `FontPrimary -> u8g2_font_helvB08_tr`, `FontSecondary -> u8g2_font_haxrcorp4089_tr`, `FontKeyboard -> u8g2_font_profont11_mr`, `FontBigNumbers -> u8g2_font_profont22_tn`); `canvas_font_params`: Primary 12/11/8/2, Secondary 11/9/7/2, Keyboard 11/9/7/2, BigNumbers 18/16/15/0 (default leading / min leading / height / descender).
- Glyph widths decoded from the font tables in `~/.ufbt/current/firmware.elf` (u8g2 format: 23-byte header, [encoding][size][bit-packed record] entries, advance = delta_x).
- API semantics checked in `applications/services/gui/canvas.c` and `canvas.h` of flipperzero-firmware tag `1.5.1` (string baseline, `canvas_string_width`, `Align*` behaviour).
- Mechanics, pacing and economy: `docs/fishing-game-ideas.md`.
