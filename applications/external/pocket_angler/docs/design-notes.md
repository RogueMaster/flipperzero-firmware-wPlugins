# Pocket Angler design notes

Detailed mechanics and implementation notes. The short version is in the [README](../README.md).

A tiny fishing game for the **Flipper Zero** (128×64, 1-bit), inspired by *Cast & Chill*.

You sit in a boat on the surface and watch a transparent water column: a real
population of fish swims underneath at different depths. The fishing ground is
three screens wide (384 px) — row the boat with **Left/Right** past a reed bed,
a rock pile, a marker buoy and a driftwood log; the camera scrolls with the
boat and the landmarks bias what bites. You cast a lure, watch
it fly out, splash in and swing down toward the boat on its fixed length of
line under gravity, present it where a fish's habitat is — releasing line
(**Down**) spools more out so it drops deeper — wait for one of the swimming
fish to notice it, approach, nibble and bite, strike on the bite, then fight
the fish in (hold **OK** to reel, let go when it thrashes) managing line
tension so the line neither snaps nor goes slack. When the line snaps or the
hook pops out the lure is still out, so it has to be reeled all the way back
to the rod before you can cast again; landing a fish brings the lure back with
it and resets the rod for the next cast.

```
  rows  0..6   play top bar (trip pager, cast meter / bait and reel pips,
               star badge, coin glyph + count)
  rows  7..17  sky + boat on the waterline
  rows 19..57  transparent water column, fish swimming underneath
  rows 58..63  seabed
  rows 52..63  white HUD panel (tension gauge) during fights
```

<p align="center">
  <img src="screenshots/title.png" width="176" alt="Title screen">
  <img src="screenshots/dock.png" width="176" alt="The dock: Cast, Gear, Shop, Log">
  <img src="screenshots/gameplay.png" width="176" alt="A lure in the water, fish underneath">
  <img src="screenshots/result.png" width="176" alt="A legendary trinket card">
</p>

## Gameplay loop

1. **Title → Mode select → Dock.** Choose a mode (`OPEN WATER` is playable;
   `DEEP SEA` and `RIVER` are placeholders for later). The dock has four tabs:
   **CAST** (start a trip), **GEAR** (equip a trinket, pick a lure / bait),
   **SHOP** (upgrades and one-time lures), **LOG** (species caught plus the
   trinket / snag / trophy collection pages).
2. **Cast** — hold **OK** to pull the rod back; the further it is pulled, the
   more power is loaded. Release **OK** to cast. The dotted arc and waterline
   marker preview where the lure will land; the three posts on the waterline
   mark the near / mid / far sweet spots. The cast is always measured from the
   boat's rod tip **on the side the boat faces** — facing right the lure lands
   `rod tip + 10..70`, facing left it lands `rod tip - 10..70` — so it goes
   wherever the boat is and clamps inside the world at either end. Releasing
   inside a sweet-spot window (marker turns into a solid target) gives +1 luck
   and +10% coins.
3. **Wait — lure & fish** — the water around the camera holds 5 real fish at a
   time, each with a species, size, depth band and swimming direction. They
   swim in from the camera edges, cruise their habitat depth, and leave off
   the other edge (nothing spawns at the lure; rowing replaces the fish that
   fall out of view). The lure is a little simulated weight: it
   leaves the rod tip on a ballistic arc and drops into the water with a
   splash. The cast lays out a fixed length of line (the straight rod-tip to
   landing distance); once in the water the lure hangs on that line (the
   length stays the same until you reel or release line) — gravity swings it
   down and toward the boat along a circular arc (its horizontal position
   moves toward the rod tip as it sinks) until it hangs below the boat or
   reaches the seabed. Holding
   **Down** releases the line: more line spools out so the lure free-spools
   deeper under gravity (accelerating, up to 36 px/s), stopping where you let
   go, shifting it into the next habitat (near → mid → far) up to just above
   the seabed. A quick **Down** *tap* instead is a jig: the lure is yanked
   up, hops 3 px up the line and settles back (the line is never released),
   and the splash calls fish in for 0.6 s — the notice box grows from 60×16 px
   to 72×19 px and an interested fish sizes the lure up / settles 20% faster.
   Jigging is a risk though: a tap while a fish is already on the lure
   (hovering beside it or in its nibble window) spooks it exactly like an
   early strike — it bolts, the spot goes quiet for 2.5 s and a bait charge is
   lost. The tap/hold split is 250 ms: hold **Down** longer than that and the
   line is released from then on, as before (the press itself has already
   hopped the lure).
   The fishing line itself is a rope simulation: it trails behind
   the flying lure, is taut at exactly the spooled length while the lure
   swings, sags when there is slack (e.g. after the lure bottoms out), whips
   around as the lure / fish moves and pulls straight under tension. Holding
   **OK** reels in: the line shortens continuously and the lure is pulled back
   toward the boat on the same rope/line physics (letting go just stops
   reeling; the lure keeps hanging and swinging on the shorter line), and the
   cast only resets once the line is fully reeled in to the rod tip. Where it
   is presented matters: the water column has three depth bands —
   **near/shallow** (y 22..36, MINNOW/PERCH), **mid-depth** (y 37..49,
   PERCH/BREAM/PIKE) and **far/deep** (y 50..51, PIKE/CATFISH/GOLDEN CARP) —
   shaped so a sweet-spot near cast settles at y 32 in the near band, a mid
   cast swings down to y 49 in the mid band and a far cast bottoms out at
   y 51 in the far band; holding **Down** pays the line out from near down to
   far. Only a fish whose habitat contains the lure and that is swimming close
   by (within ~60 px horizontally / 16 px vertically) becomes interested:
   it turns, swims over
   (26 px/s — no teleporting), settles beside the lure, nibbles 0–2 times and
   then commits to the bite (`!` badge). If no fish is interested, nothing
   bites. **OK** on the bite hooks that exact fish. Striking a nibble spooks it
   (it bolts, the spot goes quiet for 2.5 s, loses a bait charge); pulling the
   lure out of a fish's habitat makes it lose interest. Rowing with the lure
   out drags it behind the boat on the line (trolling): it rises through the
   bands as the boat pulls it and settles back when you stop. Bait and perfect casts
   shorten interest/settle times; the legendary GOLDEN CARP only shows
   interest after a perfect cast; the first catch of a fresh save is always a
   common fish with no runs.

   **Gear, drops and seabed snags.** The selected lure is always active
   (FLOAT neutral, SPOON PIKE/CATFISH bias, JIG bottom bias and a 50% longer
   jig pulse). The selected bait only counts while it has charges (WORM 85%
   settle and +1 luck, MAGGOT faster bites, MINNOW PIKE/CATFISH bias, CHEESE
   GOLDEN CARP bias); one charge of the selected bait is spent on a landing.
   The equipped trinket is active while equipped: COMPASS +20% perfect-cast
   window, SPOON +1 luck, ANCHOR +40 snap, FEATHER -6 big-fish cut, FLOAT
   +150 ms strike window, PENNY +10% coins, BLOOD HOOK faster/snap -60, TOOTH
   +25% bounty. Trinkets have a rarity (the six utility trinkets are RARE,
   FEATHER and the cursed BLOOD HOOK are LEGENDARY), and a trinket drop opens
   a rarity card instead of the coin / `FOUND` line. Landed fish can still
   drop a new trinket (3%, 12% big), lure (1%) or bait (6%). The seabed is
   **random and refreshes every trip**: leaving the dock advances a nonzero
   `loot_seed` (save bytes 70..71) and clears the per-trip caught mask, so
   each trip rolls a fresh layout (which snags are out, where, whether a
   crate is in) and re-rolls it in per-type slots (BOOT 56..120, CAN 130..200, BOTTLE 210..270,
   CRATE 280..340) with presence rolls BOOT 85%, CAN 80%, BOTTLE 65%, CRATE
   50% (at least one non-crate snag is always present - BOOT is forced if the
   others roll absent). A tug while the lure is bottomed over a present snag
   (Down tap or early-reel OK) hooks it; hold OK to haul it up (release
   stops, Down is ignored). Hauling sets its per-trip `snag_trip_mask` bit, so
   it is **gone for the rest of the trip**; the next trip leaving the dock
   advances `loot_seed` and rolls a fresh seabed (the bottle pays once per
   save and never respawns after that). The result card shows the snag's
   coins, and a SUNKEN CRATE rolls a bonus item: 60% trinket, 5% lure, 20%
   bait, 15% nothing.
4. **Fight** — hold **OK** to reel; release to let the tension drop; hold
   **Down** (release the line) to give the fish line: tension drops fast while
   distance grows (it overrides OK). The fish runs in telegraphed bursts
   (`THRASH! LET GO`): holding through a run spikes tension and lets it strip
   line; letting it run costs some line but keeps it on. The gauge shows a
   slack threshold (<120 for 1.5 s pops the hook) and the snap threshold (line
   breaks if tension stays at/above it for 350 ms). The hooked fish is the one
   from the population that bit; it runs, dives, turns and flips as it fights,
   the rod bends under load. The boat is anchored (Left/Right do nothing)
   while a fish is on, so the fight geometry stays put. The equipped trinket
   and selected lure also apply here (ANCHOR/BLOOD HOOK move the snap
   threshold, FLOAT widens the strike window, FEATHER shifts the big-fish cut
   that drives extra hook bursts and the result bonus).

   **Per-fish pull.** Every species has a pull factor (a MINNOW barely loads
   the line, a CATFISH is a heavy grind), scaled 75–125 % by where the fish's
   cm sits in its range. That factor drives the calm/tired hold tension rate,
   the burst strength, the reel speed (small fish come in fast, big ones are a
   grind) and the run/give-line rates, so a top-size fish of a species is a
   visibly harder fight than a runt. **Distance-scaled fight.** A hooked fish
   starts as far out as the cast landed: a near-shallow hook starts around
   550–650, a mid cast around 700–850 and a far-deep one around 900–1000
   (clamped 400–1000), so the same fish hooked far/deep takes clearly longer
   to land. On a good (level-3) rod and line, a small fish (MINNOW, or a
   bottom-range PERCH/BREAM) can usually be reeled in with one continuous
   hold; big fish still need you to release through the `THRASH!` runs.
5. **Result → next cast / Summary (or Retrieve on a loss).** Catches auto-sell
   for coins (`base + cm × mult`, +10% perfect cast); trip score adds bonuses
   for perfect casts, new species and personal-best sizes. **Big fish**: every
   species rolls its cm with the lower of two uniform draws, so small and mid
   fish dominate; only the top tail of the range (from ~68 % of the range up,
   roughly 9–11 % of spawns) uses the large hand-drawn sprites. A hooked big
   fish has a distinct special cue, +25–35 % burst strength scaled by how far
   into the tail it is (on top of the per-fish pull, which already grows with
   size) and one extra run; landing one shows a `BIG ONE!` card
   band with a +25 % coin bonus and +150 trip score (the log detail shows a
   `LARGE` chip when a species' personal best is in the large class). The fish
   is landed
   at the boat with the lure, so pressing **OK** on a catch result resets the
   cast immediately: the rod is ready for the next cast (or the trip summary
   if that was the sixth cast). On a snap or slack result the lure is still out
   and pressing **OK** starts the **REEL IN** phase: hold **OK** to shorten
   the line and pull the lure back to the rod tip; the physics never resets
   (letting go leaves the lure hanging on the shorter line). Holding **Down**
   releases the line again: the line runs back out under gravity and you
   return to fishing the same cast. Pressing **OK** during the wait with no
   fish on the lure reels in early in the same way — the cast was already
   spent as it left the rod. A trip is 6 casts; the summary appears once the
   last cast is resolved (after the retrieve if the lure was still out). Back
   on the summary goes to dock.
6. **Dock / Shop** — coins buy Rod (reel speed, strike window), Line (snap
   threshold), Bait (5 charges: faster bites, +1 luck) and two one-time lures:
   **SPOON** (180c) and **JIG** (260c). An owned lure shows an `OWNED` chip;
   buying it sets the selected lure and it can be changed any time on the GEAR
   screen.
7. **Bounty Board** — each trip rolls one small goal (catch 2 fish, catch a
   species already in the log, land a 30 cm+ fish, catch fish from two
   different zones, land a fish with a perfect cast, or land an Uncommon or
   rarer fish), shown as a one-line strip under the dock tiles. Completing it
   once pays **+50 coins and +40 trip score** (the trip summary shows
   `BOUNTY DONE +50C`, otherwise `BOUNTY MISSED`). An expired bounty pays
   nothing and has no penalty. The roll is derived from the existing save
   counters, never from the RNG, so the fish simulation stays bit-identical
   and the save format is untouched.

### Loot, gear & collection

**GEAR screen** (dock tab **GEAR**). Shop-style full-screen item card: the
header keeps the **GEAR** title, coins, the **TRINKETS / LURES / BAITS**
tabs (switched with **Left/Right**) and the section collection count. Below
the hairline the focused item fills the card: a framed 30x30 preview tray on
the left (14x14 hand-coded art at 2x with a generated 1 px white outline;
radial Bayer halo for owned items, a dormant hatch + lock / empty-hook motif
for locked or empty rows) and, on the right, a state chip in the shop's chip
style (check/filled badge for `EQUIPPED` with a 400 ms pulse, `OWNED`,
`LOCKED`, `EMPTY`, `NONE`), a boxed R/L rarity badge, the item name in
FontPrimary, the effect line and the tier / charge line (rarity word + star
pips, `LURE n/3`, or `CHARGES n/5` with five charge pips). Owned trinkets
use the trinket card's rarity frame — double frame + gutter corner dots for
RARE, double frame + creeping gutter hatch and twinkling star pips for
LEGENDARY; owned lures and charged baits get the double frame with corner
dots too. Locked rows get a single frame. **Up/Down** steps rows, **OK**
equips/selects, **Back** returns to the dock; a denied **OK** shakes the card
content ±1 px and flashes the chip black. Under the card the section strip
shows one 5x5 pager dot per row (selected filled), `n/N`, and the shop's
400 ms blinking chevrons, so it is clear there are more rows to step
through. No bottom hint bar; rows 57..60 stay clear inside the card.

- **TRINKETS (8 + NONE):** row 0 is `NONE` (empty-hook tray, `NO TRINKET` /
  `EMPTY HOOK` / `NO BONUS` or `NO TRINKET WORN`); the other rows are the
  trinkets. Owned trinkets show their name, effect line, rarity and star
  pips; unfound ones show `???`, `NOT FOUND YET` / `DROPS FROM FISH` and a
  locked tray, and **OK** on them is denied. **OK** on an equipped trinket
  toggles it off. Trinkets give the passive modifiers listed on the card
  (COMPASS perfect-cast window, ANCHOR snap threshold, FLOAT strike window,
  PENNY coins, SPOON luck, FEATHER big-fish cut, TOOTH bounty, and the cursed
  BLOOD HOOK whose two-line effect wraps).
- **LURES (FLOAT / SPOON / JIG):** FLOAT is always owned; SPOON and JIG are
  bought in the shop. Owned lures show their art, effect and `LURE n/3`;
  locked ones show a locked tray, `LOCKED - SHOP ONLY` and the shop price
  with a coin glyph, and are denied if selected.
- **BAITS (WORM / MAGGOT / MINNOW / CHEESE):** each has its own 14x14 icon
  and a `CHARGES n/5` line with five pips; a bait with 0 charges shows a
  dormant tray, `EMPTY` (or `EQUIPPED` when it is the selected bait),
  `NO CHARGES LEFT` and cannot be selected (denied feedback, same shake/sound
  as the shop). Picking a bait with charges makes it the active bait.

Every GEAR change sets the save-dirty flag and is persisted through the normal
save path.

**Loot drops.** A landed fish can drop one item. Lure and bait drops are
drawn under the size/coins row as a compact `FOUND: …` line on the catch card
(lure name, bait `x n`). Landing roll chances: trinket 3% (12% for a big
fish), unowned lure 1%, bait 1–3 charges 6%. Duplicate trinkets and owned
lures are never rolled. A **trinket drop** is shown on a rarity card: the
catch card comes first, then pressing **OK** switches to a **ResultTrinket**
card (trinket name, RARE / LEGENDARY from `TRINKETS[id].rarity`, `NEW!` when
it was not owned before, no coins line); the next **OK** advances the cast.
A SUNKEN CRATE that yields a trinket goes straight to **ResultTrinket** (its
coins are still credited to the save and trip totals) and also needs no coin
line.

**Seafloor snags.** The seabed layout is seeded per save (`save.loot_seed`,
a nonzero seed written at file bytes 70..71; fresh saves derive it from the
game seed, v2 / old-v3 saves derive a deterministic seed from coins / casts /
catches / seen_mask and persist it). `start_trip()` is the world refresh: every trip leaving the dock
advances `loot_seed` (`save_loot_seed_advance`, no rng draw) and clears the
RAM-only `snag_trip_mask`, so each trip gets a fresh random layout.
`loot_snag_present()` (pure hash of the trip seed + per-type roll) decides
which of OLD BOOT (~85%), TIN CAN (~80%), RIVER BOTTLE (~65%) and SUNKEN
CRATE (~50%) exist; at least one of BOOT/CAN/BOTTLE is always present (BOOT
is forced if the others roll absent). `loot_snag_x()` hashes each present
type's world x inside its slot (BOOT 56..120, CAN 130..200, BOTTLE 210..270,
CRATE 280..340), so they never overlap and the crate sits furthest out.
Hauling a snag sets its `snag_trip_mask` bit (gone for the rest of the trip,
it respawns on a later trip if the new layout rolls it) and its permanent
`snags_mask` bit (collection; the bottle pays once per save and never
respawns after that). Snags do not bite: bottom the
lure over a present snag (hit window ±6 px, rows 47..51) and tug it to hook
it; while hauling, the object is drawn attached to the lure and lifted up
with it. **ResultLoot** shows a calm **SNAGGED!** card with the snag name,
its coin payout, the flavour line and (for a non-trinket crate bonus) the
bonus item line. A crate's bonus roll is 60% trinket / 5% lure / 20% bait /
15% nothing; a trinket bonus opens **ResultTrinket** directly (crate coins
still credited to save/trip coins and score).

The **TRINKET!** card uses the fish-card visual family: RARE shows a double
frame, LEGENDARY a creeping hatch frame with corner stars; a hand-coded 14x14
trinket icon sits on a dotted halo, with the rarity label and tier stars, the
trinket name in the big font, the `NEW!` chip when first found and the effect
line. The collection card marks owned trinkets with an R / L tier badge.

**Fish log collection pages.** **Left/Right** on the LOG screen pages through
the three species pages and then three collection cards: **TRINKETS n/8**,
**SNAGS n/4**, and **TROPHIES n/6** (species with a mounted big fish). Each
owned trinket row carries a small boxed tier badge — **R** for RARE, **L** for
LEGENDARY — with an empty badge frame while the trinket is still unfound
(`???`), so the collection reads by tier at a glance. The six pager dots
include the collection pages; **Up/Down** and **OK** act on the species cards
only.

### World & landmarks

The play field is 384 px wide (3 screens); the camera follows the boat and
clamps at the world ends, so at the left/right ends the boat rides across the
screen (hull left edge 8..100). **Left/Right** row at 22 px/s with a short ramp
— on the cast, wait and retrieve screens (not in a fight: the boat is
anchored). Rowing with the lure out drags it behind the boat on the line.

**Facing & turning around.** The boat faces its direction of travel: on the
cast screen holding the opposite row key for 150 ms turns it around (a short
tap does not); a small bow splash plays while it turns. Facing right the
angler sits on the left of the hull and the rod points right; facing left the
hull, angler, rod and wake are mirrored (angler on the right, rod pointing
left) and the cast, sweet-spot posts, line and rope all go to the left side.
The look only flips while the rod is free — once a cast is out (wait, retrieve,
fight) the boat keeps its cast facing and backs up rather than turning. A
fresh game faces right. At each world end a stone quay (a 6-px bank with a
mooring post) scrolls in at world x 0..5 and 378..383 so the boat visibly
arrives somewhere after the camera has stopped; the home water (x 0..128)
only shows the left bank at its very edge. Rowing with the lure out drags it
behind the boat on the line, on the stern side of the current facing.

Four static landmarks sit at fixed world x and scroll with the camera; while
the lure is in the water inside a landmark's x-range the species weight roll
is biased (integer percent, no extra RNG draws):

| landmark | x | effect |
|---|---|---|
| reed bed | 140..168 | MINNOW ×3, PERCH ×2 (more bait fish) |
| rock pile | 204..232 | PIKE ×2 |
| marker buoy (deep) | 292..316 | CATFISH ×2, GOLDEN CARP ×2 |
| driftwood log | 340..376 | decoration only |

The home water (x 0..128) has no landmarks and keeps the plain fish table; the
landmarks (and the depth-band habitats) only come into play as you row out.

Controls: **OK** = hold & release to cast, strike, hold to reel / retrieve;
**Down** = release the line (hold it to sink the lure deeper while waiting,
tap it for a jig hop that calls fish in, give the fish line during a fight,
pay the line back out during the retrieve); **Left/Right** = row the boat on
the play screens (cast / wait / retrieve); **Back** =
pause overlay (Resume, Sound on/off, Haptics on/off, Quit to dock) during play, exit on the
title. Left/Right switch dock tabs (CAST / GEAR / SHOP / LOG) and modes;
Up/Down browse shop, log and gear; on the GEAR screen Left/Right switch
sections (TRINKETS / LURES / BAITS) and OK equips or selects the highlighted
row.

## Repository layout

```
application.fam     FAP manifest (appid pocket_angler, sources src/*.c* and
                    src/*/*.c*, icon)
Makefile            build / launch / dev / smoke / sprites / clean
icon.png            10x10 launcher icon
src/
  main.c            Flipper glue: ViewPort, 30 Hz-ish frame loop, input queue,
                    Storage save/load, Notification sound sequences, backlight
  game/             pure simulation + persistence (no Flipper glue)
    game.h          public state, tunables, species/mode tables, API
    game_internal.h internal declarations shared between the game modules
    game.c          init, screen transitions, fixed-step sim loop, per-screen
                    input handling (title/mode/dock/shop/log/gear/play/pause),
                    shop pricing and purchases
    data.c          species / mode / habitat / landmark tables + lookup accessors
    cast.c          cast charging, lure physics (arc / sink / drop), retrieve,
                    cast/lure accessors
    line.c          fishing line rope simulation (gravity, drag, constraints)
    fish.c          the swimming fish population and species rolls
    fight.c         hooking, tension fight, landing / losing a fish
    loot.c, loot.h  trinket / lure / bait / snag tables, modifier getters,
                    drop rolls, snag payout
    bounty.c, bounty.h  per-trip Bounty Board (deterministic roll, payout)
    util.c          rng, sound cue latch, integer helpers
    save.c          save v3 (v2 + loot masks/selects/bait stacks, A/B slots, CRC16)
  render/           pure drawing (Canvas + GameState only)
    render.h        layout constants + shared draw-helper declarations
    render.c        game_draw entry point (clears canvas, dispatches screens)
    scene.c         play top bar, boat/rod poses, water, seabed, lure, ripple,
                    bite badge, fish sprites + population, line rope, gauge
    play.c          cast, wait, retrieve and fight screens
    menus.c         title, mode select, dock (cast/gear/shop/log), gear screen,
                    fish log + collection pages, result / snag card, summary,
                    pause
    shop.c          full-screen shop (rod / line / bait / one-time lures)
    fx.c / fx.h     shared menu/shop drawing kit (icons, frames, text helpers)
    bar_art.h       play-bar outlined 7x7 icons + 3x5 coin font subset
    shop_sprites.h  shop / menu sprite descriptors - generated
    sprites.h       3-level sprite descriptors + fish lookup tables - generated
    sprites.c       packed ink/mask sprite data + self-check - generated
tools/              test harnesses, device mocks, perf/equivalence checks and
                    sprite generators (see "Tools & test harnesses")
emu/                host simulator + browser hot-reload dev loop (dev only)
docs/               research notes (see below)
docs/ui-research/01-sprites/  per-species/size fish frame art + manifest

```

The pure game/render modules (`src/game/*.c`, `src/render/*.c`) have no Flipper
dependencies - only `Canvas`/`InputKey` from the SDK headers - so the same code
runs on device and in the host emulator.

## Tools & test harnesses

Everything under `tools/` is developer/CI-only: `application.fam` only lists
`src/*.c*` and `src/*/*.c*`, so none of these harnesses is compiled into the
`.fap`. They need `clang`/`cc`, `python3` (sprites only) and, for the device
harnesses, a prior `make -s -C emu sim` (for `emu/build/libu8g2.a`).

| Tool | What it proves | How to run |
|---|---|---|
| `tools/gen_sprites.py` | `src/render/sprites.h` / `sprites.c` are exactly reproducible from the ASCII art | `python3 tools/gen_sprites.py && git diff --exit-code src/render/sprites.h src/render/sprites.c` |
| `tools/gen_shop_sprites.py` | `src/render/shop_sprites.h` is exactly reproducible from its art | `python3 tools/gen_shop_sprites.py && git diff --exit-code src/render/shop_sprites.h` |
| `tools/hunt-core-checks.c` | deterministic core-fix checks: symmetric fish bob, zero-catch trip-end save point, thrash telegraph window | `clang -std=c11 -O1 -g -Wall -Wextra -I src/game -I emu/include tools/hunt-core-checks.c src/game/*.c -o /tmp/hunt-core-checks && /tmp/hunt-core-checks` |
| `tools/verify-autoplay.c` | pure-game autoplay sweep: full cast -> wait -> strike -> fight trips across seeds/frame rates, checking every seed stays catchable | `clang -std=c11 -O1 -g -Wall -Wextra -I src/game -I emu/include tools/verify-autoplay.c src/game/*.c -o /tmp/verify-autoplay && /tmp/verify-autoplay` |
| `tools/loot-check.c` | loot foundation: save v3 round-trip (incl. `loot_seed` at 70..71), v2 migration seed derivation, bad/newer/truncated rejection, modifier neutral values + every trinket/lure/bait row, trinket rarity table, deterministic drop rolls, random snag layout (presence rates over 1000 seeds, slots, disappearance, crate 60/5/20/15 over 2000 seeds) | `clang -std=c11 -O1 -g -w -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 tools/loot-check.c src/game/*.c src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a -o /tmp/loot-check && /tmp/loot-check` |
| `tools/loot-logic-check.c` | loot logic: every trinket/lure/bait modifier changes the formula it owns, bait gating + spending, JIG pulse, landing drops, random snag haul flow (seed-derived placement, snags disappear on haul, crate trinket -> ResultTrinket, fish catch -> catch card -> ResultTrinket -> next cast) | `clang -std=c11 -O1 -g -Wall -Wextra -I src/game -I emu/include tools/loot-logic-check.c src/game/*.c -o /tmp/loot-logic-check && /tmp/loot-logic-check` |
| `tools/loot-e2e-check.c` | full player loop through real input: dock/GEAR/SHOP, cast + seabed snag haul with pause/rowing, LOG paging + page indicator, save v3/v2 round-trip, landing drop, summary; renders key frames + PBM ink/layout checks | `clang -std=c11 -O1 -g -Wall -Wextra -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 tools/loot-e2e-check.c src/game/*.c src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a -o /tmp/loot-e2e-check && /tmp/loot-e2e-check /tmp/loot-e2e-pbms` |
| `tools/fight-feel-check.c` | fight feel: per-fish pull, distance-scaled starts, continuous-hold small fish, big fish pulse, top-tail vs bottom-quartile rates, easy-first catch | `clang -std=c11 -O2 -w -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 tools/fight-feel-check.c src/game/*.c src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a -o /tmp/fight-feel-check && /tmp/fight-feel-check` |
| `tools/bounty-check.c` | Bounty Board: deterministic roll from save counters, progress, single bonus, expiry, 36-trip sweep, save round-trip | `clang -std=c11 -O1 -g -w -I src/game -I emu/include tools/bounty-check.c src/game/*.c -o /tmp/bounty-check && /tmp/bounty-check` |
| `tools/bounty-rng-check.sh` | static no-`rng_next()` check in `bounty.c` plus scripted trace vs `tools/bounty-rng-ref.txt` | `sh tools/bounty-rng-check.sh` |
| `tools/bigfish-check.c` | big-fish proof: >=20k spawns/species distribution (large share, mean cm), coins/catch before vs after, big-fish fight deltas + catchability at 16/33 ms, `result_big`/cue/bonus checks, and save v3 80-byte round-trip | `clang -std=c11 -O2 -w -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 tools/bigfish-check.c src/game/*.c src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a -o /tmp/bigfish-check && /tmp/bigfish-check` |
| `tools/perf-game-trace.c` | deterministic simulation trace: hashes the whole `GameState` + accessors after every update (proves the sim perf pass is bit-exact) and benchmarks a long session | `cc -std=c11 -O2 -w -I src -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 tools/perf-game-trace.c src/game/*.c -o /tmp/g && /tmp/g trace 400` |
| `tools/jig-check.c` | Down-tap jigging: tap = lure hop >= 1 px and back with no line release, hold >= 300 ms still sinks; 50-seed attractor numbers (notice box 60 -> 72 px, interest timer -16.6%); jig on a hovering/nibbling fish = the early-strike spook; a tap burns no `rng_next()` | `clang -std=c11 -O1 -g -Wall -Wextra -DJIG_WRAP -I src/game -I emu/include tools/jig-check.c src/game/*.c -Wl,--wrap=rng_next -o /tmp/jig-check && /tmp/jig-check` |
| `tools/jig-equivalence.c` | compiles unchanged against any tree: field-by-field `GameState` digest (everything except the jig fields) + `rng_next()` counts for a no-Down script at seeds 1..20, dt 16/33. Run against base `1e6e502` and the branch: the two outputs must be identical (no longer applicable after map-boat: the world moved positions to world x / changed the cast accessors; the RNG counts still match the branch base `f75220d`) | `clang ... -I <tree>/src/game tools/jig-equivalence.c <tree>/src/game/*.c -Wl,--wrap=rng_next -o /tmp/jig-eq && /tmp/jig-eq` |
| `tools/map-boat-check.c` | scrollable map + rowing proof: Left/Right row at 22 px/s and clamp at the world ends, fight anchors the boat, camera follows/clamps, casts land relative to the boat, trolling drags the lure on the rope without breaking bounds, habitats are depth bands matching the sweet-spot casts + Down payout + species interest, landmarks bias the species roll deterministically with no extra `rng_next()` draws, fish never despawn inside the visible window | `clang -std=c11 -O1 -g -Wall -Wextra -I src/game -I emu/include tools/map-boat-check.c src/game/*.c -o /tmp/map-boat-check && /tmp/map-boat-check` |
| `tools/perf-render-run.sh` (+ `perf-render-trace.c`, `perf-render-hooks.h`) | builds the renderer against a chosen tree and hashes every 128x64 framebuffer (proves the render perf pass is pixel-identical); also reports Canvas call counts and draw time | `sh tools/perf-render-run.sh <repo-root> --mode trace --dt 16 --hashlog /tmp/x.txt` |
| `tools/mode-select-check.c` | mode-select layout: renders every species PB (wide + short cm) and the empty "--" state on all three modes; asserts the PB plate is sized from icon + text (>= 3 px gap, icon inside the frame, text 4 px inside the right edge), pager dots clear of the plate / lock badge; dumps PBMs | `clang -std=c11 -O1 -g -Wall -Wextra -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 tools/mode-select-check.c src/game/*.c src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a -o /tmp/mode-select-check && /tmp/mode-select-check /tmp/ms-pbms` |
| `tools/loot-ui-render.c` | loot-UI render check: draws the dock, GEAR focus card for all three tabs (NONE, RARE equipped, LEGENDARY owned / equipped, locked + denied, lures owned / locked, baits owned / equipped / empty), catch card with drop, trinket rarity cards (RARE / LEGENDARY / NEW! / crate-trinket), snag card (bottle / crate), collection log pages with rarity badges, shop lures and random seabed snags (two seeds) / haul; prints the ink count, right-edge clip guard and row-57 guard per frame and dumps PBMs for visual review | `clang -std=c11 -O1 -g -Wall -Wextra -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 tools/loot-ui-render.c src/game/*.c src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a -o /tmp/loot-ui-render && /tmp/loot-ui-render /tmp/loot-ui-pbms` |
| `tools/haptics-check.c` | haptics proof: includes the real `src/main.c` + notification mock; plays every `GameSfx` bit, asserts distinct bounded patterns (pulse count / on-time / total, final `vibro_off`), haptics OFF = zero vibro with unchanged sound cues, sound OFF = vibro-only, pause toggle + save flag round trip, v2 migration default ON, event queue sites | `clang -std=c11 -O1 -g -Wall -Wextra -I tools/device-mock -I emu/include -I src -I src/game -I src/render -I emu/shim -I emu/shim/u8g2 tools/haptics-check.c tools/device-furi-mock.c src/game/*.c src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a -lpthread -lm -o /tmp/haptics-check && /tmp/haptics-check` |
| `tools/device-furi-sim.sh` (+ `device-furi-sim.c`, `device-furi-mock.c`, `device-mock/`) | builds the real `src/main.c` against the mock services, plays a scripted 30 FPS cast -> bite -> strike -> fight, and checks the device input queue drops no edges (`--queue`: currently dropped=0 vs 13 before the fix) | `sh tools/device-furi-sim.sh` |
| `tools/device-furi-fw.sh` (+ `device-furi-fw.c`, the same mock) | models the Flipper 1.5.1 input/GUI/Notification/ViewPort pipeline around `src/main.c` and reports CAUGHT plus queue/notification/viewport stats | `sh tools/device-furi-fw.sh` |

### Verification gates

Run these before landing changes on `dev`:

```bash
make -s -C emu clean
make -s -C emu sim
make -s -C emu smoke
# expect "1525 ink pixels" (Direction 06 UI) and a 1034-byte emu/build/smoke.pbm
# (the title is unchanged by map-boat; the play screens stay pixel-identical to
#  the pre-map-boat build while the camera is at world x 0)

make build        # or .venv/bin/ufbt
# expect INSTALL dist/pocket_angler.fap and "APPCHK ... Target: 7, API: 88.2";
# the compile database (.vscode/compile_commands.json) must list one CC entry
# per src/**/*.c (currently 18); tools/ and emu/ must not appear there

sh tools/device-furi-sim.sh    # CAUGHT; --queue dropped=0
sh tools/device-furi-fw.sh     # CAUGHT; vp_lockup_warnings=0
# haptics host proof (pattern table, toggles, save flag, pause, v2 migration):
# clang ... tools/haptics-check.c tools/device-furi-mock.c src/game/*.c \
#   src/render/*.c emu/shim/canvas.c emu/shim/input.c emu/build/libu8g2.a \
#   -lpthread -lm -o /tmp/haptics-check && /tmp/haptics-check
sh tools/bounty-rng-check.sh   # bounty-rng-check OK (no rng_next in bounty.c)
# loot / gear end-to-end through the real input path (also renders key PBMs):
# clang ... tools/loot-e2e-check.c src/game/*.c src/render/*.c emu/shim/canvas.c \
#   emu/shim/input.c emu/build/libu8g2.a -o /tmp/loot-e2e-check && \
#   /tmp/loot-e2e-check /tmp/loot-e2e-pbms

# ASan+UBSan over the deterministic sim trace
clang -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I src -I src/game -I src/render -I emu/include -I emu/shim -I emu/shim/u8g2 \
  tools/perf-game-trace.c src/game/*.c -o /tmp/g_san && /tmp/g_san trace 400
```

## Modes & roadmap

- The mode selector is in place; only `OPEN WATER` is playable today.
- Gear, trinkets, lures, baits, the shop and the log collection pages are in;
  quests and the other modes are planned for later. The v3 save format
  provides the persistence for them.
- `docs/` holds the research that shaped the design:
  - `fishing-game-ideas.md` - concept and Cast & Chill mechanics analysis
  - `flipper-display-spec.md` - display/refresh/font constraints
  - `browser-hot-reload-emulation.md` - emulator approach
  - `ui-design-ideas.md` - UI mockups (reference only; not implemented)

## Save data

Stored as two alternating slots, `save_a.bin` and `save_b.bin`, in
`APP_DATA_PATH` (i.e. `/data/pocket_angler/`). Each 80-byte v3 file holds magic
`PANG`, version, a `generation` counter, coins, rod/line/bait state, best
trip, best size, totals, seen-species bitmask, 16 preallocated per-species
best-size slots, the v3 loot state (trinket/lure/snag/trophy masks, equipped
trinket, selected lure/bait and four bait charge stacks), the seabed
`loot_seed` at bytes 70..71 (advanced on every trip start) (bytes 72..77 stay reserved 0) and a CRC16-CCITT;
68-byte v1/v2 files still load and migrate on read (a v2 save derives its
`loot_seed` from the counters; an old v3 save with 0 at 70..71 derives it on
the first update and writes it back). File byte 5 is the flags byte: bit 0 is
**inverted haptics** (0 = haptics ON, the default for old saves; 1 = OFF),
other bits stay 0. The pause menu toggles Sound and Haptics independently;
haptics OFF sends no vibrator message while sound cues stay unchanged, and
sound OFF still plays vibro-only cues. A write always overwrites the older slot
with `generation + 1`, so losing power mid-write leaves the previous save
intact; on load the newest valid slot wins. The fixed species-slot table means
adding species to the game never invalidates existing saves, and older file
versions are migrated rather than rejected.

The simulation uses a fixed 5 ms step with milli-unit accumulators, so fight
and cast speeds are identical at any frame rate. Saves are written at real
save points (catch result, shop purchase, sound toggle, trip end, exit), not
while a cast is in flight.
