# Cast n Chill — cast, line, lure and fight physics

Research notes for comparing **Cast n Chill** (Wombat Brawler, Steam app 3483740, released
16 June 2025 `[S1]`) with Pocket Angler. Researched 2026-12-30 against community data for
v1.3.0/v1.3.1 and gameplay footage from the launch build.

No official developer physics documentation was found. Cast n Chill is a closed-source
Unity IL2CPP game, so the evidence below comes from:

- **[In-game/store]** official store text and in-game control/help text
- **[Guide]** community guides, notably the Steam "Cast n Chill Complete Guide"
- **[Data]** values extracted from the shipped game data (castnchill.unpack.wiki,
  Reel & Chill)
- **[Mod]** a third-party BepInEx mod whose source references the game's own classes
  and whose README reports measurements against v1.3.0 (Live Lure v0.8.0)
- **[Observed]** frame-by-frame inspection of a public gameplay recording (launch build)
- **[Community]** reviews and Steam discussions

References are numbered `[S1]`…`[S43]` and listed at the end. Claims that are inferred
rather than directly sourced are kept in the **Inferred / uncertain** section.

---

## TL;DR — direct answers

1. **Yes, the lure sinks on its own after landing.** It falls through the water under
   gravity and the camera follows it down. A lure on a slack line keeps falling; the
   Live Lure mod explicitly leaves a sinking lure alone when winding up unused slack
   `[S29]`, and the mod's motion analyzer has an explicit falling state detected from
   the lure's velocity `[S36]`.
2. **Yes, it is pulled toward the boat on its own, without the line getting shorter.**
   The lure is tethered to the rod tip by a line whose spooled-out length is not
   shortened by the fall. As it sinks, the line becomes taut and the lure swings toward
   the rod tip / boat like a pendulum, settling almost directly under the rod. This is
   not described in any written guide, but it is directly visible in frame-by-frame
   footage: in two casts the lure moved from ~250 px left of the angler to ~25 px past
   the angler, while staying deep (details in "Observed sink and swing").
3. **Cast power controls how far out the lure lands; depth is set by line length and by
   letting line out, not by cast power.** The guide's rule is "your lure only goes as
   deep as your line": roughly 10 ft of line is taken up by the rod tip above the water
   (6 ft on ice), so a 60 ft line fishes to about 50 ft `[S5]`. Casting farther moves
   the landing point of the arc; no source links cast power to depth, and the guide's
   depth rule is line length `[S5]`.
4. **Hold reel shortens the line and pulls the lure toward the rod tip. Hold let-line-out
   pays line out (lure sinks deeper).** With a fish on, the reel has a fixed drag that
   only slips while you are not reeling `[S29]`; full tension snaps the line after about
   4 s (2 s for a fish too big for the rod) `[S5]`.

---

## 1. Confirmed facts

### 1.1 Casting

**Control and distance**

- Hold the cast button to pull the rod back; release to cast. "The longer you hold, the
  farther the cast goes." Holding for more than about a second once the rod is fully
  back **cancels** the cast `[S5]`. The in-game tip is simply "Hold longer before
  releasing to cast further" `[S2]`.
- In the base game the aim state **ramps power with time held** `[S32]`. The rod stores
  the result as `Rod.CastPower` / `SetCastPower` before the cast state begins `[S32]`.
- On ice there is no cast animation: the game just drops the line `[S32]`.
- The lure is launched from the rod tip into the air and lands on the water at the
  chosen distance. The launch is visibly a ballistic arc in footage `[S28]`; the exact
  formula is not published. Lure landing makes a splash `[S27]`.

**Rod casting data** (the only casting numbers published are per-rod; units for cast
speed are not stated):

| Rod | Aim Duration Max | Cast Speed Min | Cast Speed Max | Source |
|---|---:|---:|---:|---|
| Lil' Guppy (`rod01`) | 1.5 s | 100 | 170 | `[S8]` |
| Timberjack (`rod06`) | 3 s | 100 | 220 | `[S10]` |
| Horizon Caster (`rod05`) | 2 s | 160 | 270 | `[S9]` |

The pattern is consistent with the hold-to-charge model: `Aim Duration Max` is the
charge time to full power, and `Cast Speed Min/Max` bound the resulting launch speed.
That is an interpretation of the field names (see Inferred, §2.1); no developer formula
was found.

### 1.2 Line and lure after landing

**The line is simulated, not just drawn**

The shipped game exposes line state through the classes a third-party mod reads and
patches `[S29]` `[S30]` `[S31]` `[S34]`:

- `Rod.LineLength` — current amount of line out; `Rod.DistanceToLure` — straight-line
  distance from the rod tip to the lure.
- `Rod.SpringForce`, `Rod.SpringRatio`, `Rod.SpringMaxBreakRatio`,
  `Rod.m_springMaxTimer` — the line's spring force, normalised load, breaking strain
  and time spent at breaking strain.
- `Rod.UpdateLineForce` — the method that applies the line's pull to the lure/fish.
- `Lure.AddRodRetrieveForce` — adds the pull from reeling/the rod.
- `FishingLineConfig` fields `hookedReelSpeed`, `autoReelSpeed`, `autoReelSpeedMax`,
  `spoolSpeed`, `breakDelay`, `tooBigBreakDelay`, `breakDelayDecay`
  `[S41]`, plus `springStrengthMultiplier` and `lureCloseDistance` `[S34]`.
- The lure has a `Rigidbody2D`, a `DistanceJoint`, a `m_hingeJoint`, an `m_inWater`
  flag and a `density` value `[S34]`. Its fall state is detected from vertical
  velocity (`vy < -4`, not being pulled toward the rod, not reeling) `[S36]`.

**Sinking**

- After landing, the lure sinks under gravity; the camera follows it beneath the
  surface `[S26]` `[S27]` "as the lure sinks through the water, the camera goes with
  it" `[S27]`.
- A lure on slack line keeps falling: the mod leaves "slack a sinking lure is still
  falling on" alone `[S29]`.
- The guide's summary of the resulting rule: **"Your lure only goes as deep as your
  line"** `[S5]`. About 10 ft of line is accounted for by the rod tip above the water
  (about 6 ft on ice), so usable depth is roughly line length minus 10 ft `[S5]`.
- Long lines let a lure reach deeper fish, and line-length upgrades are required for
  several legendary fish. Examples from the guide: Northern Pike legendary at 44–53 ft
  needs the Grizzly Pole upgraded from 40 to 64 ft; Lake Trout legendary at 46–60 ft
  needs the Horizon Caster upgraded from 60 to 72+ ft `[S5]`.
- Rod "line length" values in the guide correspond to the data-mined **Spool Distance**
  field; e.g. Lil' Guppy 30–54 ft, Maple Scout 48–72 ft, Timberjack 54–78 ft,
  Horizon Caster 60–84 ft `[S5]` `[S7]` `[S8]` `[S9]` `[S10]`.
- Each rod also has a **Break Distance** field, larger than its Spool Distance (Lil'
  Guppy 60–84 ft, Horizon Caster 80–104 ft) `[S8]` `[S9]`.

**Observed sink and swing (key evidence)**

Source: Blitz, "The most relaxing fishing game this year (Cast N Chill)", published
16 June 2025 (launch build) `[S28]`. A copy of the 854×480 frames was sampled and the
yellow/white bobber/float icon was located in each frame. Image x increases to the
right; the boat/angler is on the right at roughly x ≈ 490–520.

First cast (starter rod and bobber):

| Video time | Lure x (image px) | Approx. horizontal relation to angler |
|---|---:|---|
| 1:53.5–1:56.5 | 241 | ~250 px left of angler; sits at landing spot |
| 1:57.5 | 326 | ~165 px left |
| 1:58.5 | 339 | ~160 px left |
| 1:59.5 | 395 | ~105 px left |
| 2:00.5 | 473 | ~35 px left |
| 2:02.5–2:03.5 | 545 | near/slightly past the angler |

Second cast, after a cut and re-cast, 2:05.5–2:09.5: lure x = 248 → 248 → 324 → 442 →
527, again ending directly at/slightly past the angler. Throughout both sequences the
lure is visibly deep in the water column, not being reeled up; it moves sideways toward
the boat while the camera pans and the line straightens. In the first cast the line
visibly sags like a rope before it becomes taut; once taut it is a straight diagonal
pull toward the rod tip.

This is a direct observation of **gravity-driven sinking followed by a taut-line swing
toward the boat with no shortening of the line**. The recording is from the launch
build (before the v1.0.2 "Fish Fighting Update" that changed line feel `[S18]`), and it
contains camera moves/cuts, so pixel coordinates are illustrative rather than a physics
measurement. The mod built against v1.3.0 still exposes the same line-length/spring/tip
machinery `[S29]` `[S34]`.

**Line length / letting line out**

- The controls are `HOLD TO REEL IN` and `HOLD TO LET OUT LINE` `[S2]`. On mouse,
  left button retrieves and right button lets line out `[S24]`.
- Letting line out pays line off the spool, letting the lure sink farther; it is also
  the "give the fish line" action during a fight `[S2]` `[S25]`.
- The mod's reading of the base game: the reel's drag "lets the reel's drag give line
  whenever tension spikes"; while the player holds the rod, the game's bail/line-out is
  a hold-right-click action `[S29]` `[S30]`.
- `LineLength` is not automatically reduced by sinking. It can only:
  - **decrease** when you reel (or the game's auto-reel fetches a lure that is out of
    the water `[S29]`),
  - **increase** when you let line out (`spoolSpeed`),
  - **increase** when tension exceeds the rod's drag threshold (`startDragRatio`) and
    the reel slips — in the base game the reel only slips while you are **not** reeling
    `[S29]` `[S31]`,
  - **increase** up to "20 ft past the rod's line length" when a hard-pulling fish
    takes line `[S5]`.
- The guide's "lure only goes as deep as your line" and the observed pendulum behavior
  together mean the natural path after a cast is a fall until the line is taut, then a
  swing along an arc of roughly constant spooled-out length. Reeling shortens the
  radius; letting line out lengthens it.

### 1.3 Retrieve / reeling

- Holding reel winds line in; the lure moves toward the rod tip. With nothing hooked,
  the top retrieve speed is the lure's own **Retrieve Max Speed** multiplied by the
  rod's **Speed Multiplier** `[S5]`.
- Once a fish is hooked, lure speed no longer matters: every hooked fish comes in at a
  fixed speed, increased while the line is slack, multiplied by the rod's reel-speed
  multiplier `[S5]`.
- The game caps how fast the line may drag a lure at the lure's `retrieveMaxSpeed`
  value; the mod raises that cap only while the player yanks the rod `[S29]` `[S30]`.
- Rod Speed Multiplier values: Lil' Guppy ×0.8, Maple Scout ×1.0, Timberjack ×1.2,
  Ol' Blue Baitcaster ×1.4, Horizon Caster ×1.5, Copperleaf 86 ×1.4 `[S8]` `[S5]`.
- Lure Retrieve Max Speed values range from 30 to 60. Examples: Bobber and Deep Bobber
  30, Spinnerbait 46, Crankbait 50, Deep Jighead 60; most lures are 50 `[S5]` `[S12]`
  `[S13]` `[S14]` `[S15]` `[S16]`.
- The base game auto-reels at full speed whenever the lure leaves the water `[S29]`.
- Reeling at full speed while a fish pulls pays out no line, so tension climbs; ease
  off and the drag pays line out until tension drops, then reel again `[S5]`.

### 1.4 Depth, habitat and what makes fish bite

- **Depth is a line-length limit.** The lure can only descend as far as the line
  allows; ~10 ft is lost to rod-tip height above water (6 ft on ice) `[S5]`. The rod's
  line-length upgrade is therefore the depth upgrade `[S5]` `[S8]` `[S9]`.
- **Fish are at species/spot depth ranges.** The guide gives legendary ranges (e.g.
  44–53 ft, 46–60 ft, 37–57 ft) and notes nine legendaries need line-length upgrades
  `[S5]`. No normal-species depth table was found in the sources reviewed.
- **Fish perception:** each fish has Speed, Stamina, Vision and Hearing on 1–5 scales
  (Vision 1–8) `[S6]`. "Fish see 30 m, gain +30% vision per level and swim +20% faster
  per level" `[S4]`. Spooked fish back off; a smaller rod or Fluoro line is the
  suggested counter `[S4]`.
- **Line visibility:** Mono and Braid are 100% visible and scare smaller fish; Fluoro
  is 50% visible and does not `[S17]`. Fussy species (Arctic Grayling, Goldeye,
  Longnose Dace, Mooneye) will not bite mono/braid `[S5]`.
- **Lure choice / bite weighting:** each second the game rolls a shuffled bag of 14
  slots; a fish that prefers the equipped lure family fills 4 slots, every other fish
  fills 1 `[S4]`. Specific lures also give a bite bonus to particular species `[S6]`
  `[S11]`.
- **Presentation:** the community technique list has six techniques: Suspended Bait
  (bobber), Retrieve, Rip, Hop, Jig, and Long steady retrieve (topwater) `[S3]`.
  - Topwater must be on the surface; if it is still submerged fish will never touch it
    `[S40]`. It only attracts fish while moving, and steady reeling works best `[S5]`.
  - A Glidebait attracts nothing when still and works best at full reel speed `[S5]`;
    it must be pulled hard in front of a fish `[S40]`.
  - Float/bobber is the "Suspended Bait" stillness technique `[S3]` `[S21]`.
  - The mod's own technique rules (still for float, steady retrieve for crank/spinner,
    lift-and-fall for spoon/blade, hop for jig, pop-pause for topwater) are derived
    from the game's lure table `[S35]`.
- **Lure data fields** present in every lure record: `Retrieve Max Speed`,
  `Sinker Distance`, `Track Underwater` `[S12]`–`[S16]`. `Sinker Distance` is 0 for
  almost all lures; Dropshot is 35 and Heavy Dropshot 45 `[S11]` `[S15]`.
- **Community disagreement:** some players report that jigging/dangling makes little
  difference and fish only dash for a lure as it is reeled back to the boat `[S38]`.
  The v1.0.2 update changed line slack and fish movement `[S18]`; post-update threads
  debate the new reeling/line behavior `[S39]`. Treat exact presentation→bite weights
  as soft/inferred.
- **Bite and behaviour:** when hooked, fish go through **fight, chase and flee**
  phases; struggle uses per-fish increase/decrease rates `[S6]`. Fish are attracted to
  specific lure types; when one is hooked, nearby fish may also be attracted `[S6]`.
  Respawn is 600 s for normal fish and 72,000 s (20 h) for legendaries `[S6]`.
- **Fish config values** (`FishConfig`): Base Visual Range 30, Max Pull Speed 60,
  Recovery Rate 0.25, Respawn Delay 600 s, Legendary Respawn Delay 72,000 s,
  Angular Drag 200, Drag 0.5 `[S6]`.

### 1.5 Fight: tension, drag, runs and stamina

- **Tension/line break:** at full tension the line snaps after **4 seconds**, or
  **2 seconds** if the fish is too big for the rod `[S5]`. A fish too large for the rod
  "breaks free within 2 seconds however tired it is" `[S5]`. Keep the line tight to
  tire fish faster, but full tension is fatal; ease off so the drag releases line, then
  reel again `[S5]`.
- **Drag is fixed per rod and only slips when you are not reeling.** The mod states the
  base game has "a fixed [drag] that only gives line while you are not reeling: hold
  the reel, or hold the rod up, against a fish and the line sits at its limit until it
  snaps (four seconds there, in total)" `[S29]`. In its own test, at 60% of line
  strength, the base game reeling gave 0 px of line in 0.2 s and tension rose to 0.90
  `[S29]`. The rod's `startDragRatio` threshold is read from `RodData` `[S31]`.
- **Runs and line payout:** a hard-pulling fish takes line out, up to **20 ft past the
  rod's line length** `[S5]`. Divers/chargers can snap a tight line quickly `[S5]`.
- **Fish tire on a timer (base game).** The guide says "the fish tires the whole time
  it's hooked, whether you reel or not, and most fish run out of fight before 2
  minutes" `[S5]`. The mod's instrumentation says the base fight is literally a clock:
  a set `m_fightDuration` (roughly 25–100 s by species, double for a trophy) counting
  down regardless of what the angler does `[S29]` `[S31]`. The guide also advises a
  tight line tires faster `[S5]`; the exact tension→stamina coupling in the base game
  is therefore disputed (see §2.6).
- **Legendaries:** fight twice as long and pull 50% faster while hooked `[S5]`.
- **Struggle cues:** fish thrashing is shown by bubbles (improved in v1.0.2) `[S18]`;
  a "firework-like display" around the fish's head signals it is struggling hard, and
  the player should let line out then reel immediately after `[S25]`. In v1.0.2
  bubble particles were improved and the player can "steer/guide the fish slightly
  when pulling at just the right moment" `[S18]`.
- **Fish behaviour update (v1.0.2):** fish no longer sprint endlessly in one direction
  or head-butt the lakebed; line can now go visibly slack with clear tension cues
  `[S18]`.
- **Recovery:** escaped fish stay in the water and recover slowly — about 1 second of
  fight time per 8 seconds free (a 30 s fight takes ~4 minutes to recover) `[S5]`.
  Re-hooking quickly makes them easier to land. A too-big fish starts at full stamina
  every time `[S5]`.
- **Angler input cues:** "Stop reeling when the fish is fighting hard" `[S2]`; reviews
  describe a push/pull fight where you give line when the fish struggles `[S24]`
  `[S25]`.

### 1.6 Concrete numbers collected

**Cast / line / reel**

| Item | Value | Source |
|---|---|---|
| Cast charge | hold longer → farther; >~1 s at full pull cancels | `[S5]` |
| Aim Duration Max | 1.5–3.0 s (rod dependent) | `[S8]` `[S9]` `[S10]` |
| Cast Speed Min–Max | 100–270 (rod dependent) | `[S8]` `[S9]` `[S10]` |
| Line Spring Constant | 500 (all sampled rods) | `[S8]` `[S9]` `[S10]` |
| Line Drag Constant | 0.7 (Lil' Guppy) … 0.95 (Horizon Caster) | `[S8]` `[S9]` |
| Speed Multiplier | 0.8–1.5 | `[S8]` `[S9]` `[S5]` |
| Spool Distance (line length) | 30–54 ft (Lil' Guppy), 60–84 ft (Horizon Caster) | `[S8]` `[S9]` |
| Break Distance | 60–84 ft (Lil' Guppy), 80–104 ft (Horizon Caster) | `[S8]` `[S9]` |
| Rod tip allowance | ~10 ft above water; ~6 ft on ice | `[S5]` |
| Fish run past line | up to 20 ft | `[S5]` |
| Full-tension snap | 4 s; 2 s if fish too big | `[S5]` |
| Lure Retrieve Max Speed | 30–60 (most 50; Deep Jighead 60; Bobber 30) | `[S5]` `[S12]` `[S13]` |
| Retrieve when hooked | fixed per fish, faster while slack, × rod multiplier | `[S5]` |
| Fish recovery | ~1 s fight per 8 s free | `[S5]` |

**Lure data**

| Lure | Type | Retrieve Max Speed | Sinker Distance | Track Underwater | Source |
|---|---|---:|---:|---|---|
| Bobber | Float | 30 | 0 | Yes | `[S12]` |
| Crankbait | Crankbait | 50 | 0 | Yes | `[S43]` |
| Dropshot | Dropshot | 50 | 35 | Yes | `[S15]` |
| Deep Jighead | Jighead | 60 | 0 | Yes | `[S13]` |
| Deep Glidebait | Glidebait | 50 | 0 | Yes | `[S14]` |
| Topwater | Topwater | 50 | 0 | Yes | `[S16]` |

**Fish config** `[S6]`: Base Visual Range 30; Max Pull Speed 60; Recovery Rate 0.25;
Respawn 600 s; Legendary Respawn 72,000 s; Angular Drag 200; Drag 0.5.

**Community-site lure flags** (meaning not fully defined): Bobber "Stays visible on
surface: Yes" `[S21]`; Topwater, Dropshot, Jighead "No" `[S20]` `[S22]` `[S23]`.

The Reel & Chill v1.3.0 catalog stores the same rod lengths as raw game units
(e.g. Lil' Guppy `spoolDistance` 150, `breakDistance` 300) without a published unit
definition `[S42]`; the unpacked wiki converts these to the feet/metres shown above.

---

## 2. Inferred / uncertain

Everything here is an interpretation, not a direct statement from the developers.

### 2.1 Cast model

- The rod fields `Aim Duration Max`, `Cast Speed Min/Max` and the mod's `Rod.CastPower`
  strongly imply: hold time → power fraction → launch speed; longer hold = farther
  landing point. The exact mapping (linear? curve? exact projectile formula?) is not
  published.
- **Cast power vs depth:** no source says cast power directly sets sink depth. The
  guide consistently says depth is a function of line length. So the best-supported
  reading is: cast power sets the horizontal landing distance (initial angle/position
  on the line arc); maximum depth is then fixed by line length minus rod-tip height.
  Casting farther changes the shape/timing of the sink arc (wider pendulum) but not the
  ultimate depth limit `[S5]` `[S29]`. Confidence: medium-high.
- It is not documented whether a cast always spools out the full rod line length or
  only the cast distance; both the guide's "line length − 10 ft" rule and the observed
  swing suggest the line is effectively at/near full line length after a cast. The
  exact `LineLength` value immediately after release is unknown.

### 2.2 Physical line model (pendulum interpretation)

The names exposed by the shipped game (`LineLength`, `DistanceToLure`, `SpringForce`,
`SpringRatio`, `DistanceJoint`, `lineSpringConstant`, `lineDragConstant`) point to a
**spring-damper tether from the rod tip to a 2D rigid-body lure**, not an analytic
pendulum. Mod source computes a line's stretch as
`strength.weight × springStrengthMultiplier / lineSpringConstant` `[S34]`.

A consistent model is:

- Anchor at the rod tip; spooled-out line length `L = LineLength`.
- If the straight-line distance `d < L`, the line is slack: gravity and water drag act
  on the lure (it falls mostly vertically or on its landing trajectory).
- Once `d ≥ L`, tension acts along the line toward the rod tip. The lure is now
  constrained to a roughly circular arc of radius `L` (plus a small elastic stretch).
  The tangential component of gravity pulls it toward the point directly below the
  rod tip; water drag damps the swing. That is a **taut-line pendulum**, and it
  explains the observed horizontal travel toward the boat with no shortening of the
  line.
- Reeling decreases `L` and draws the lure up the arc toward the rod; letting line out
  increases `L` and lets it drop; the drag can also pay out line when tension spikes
  `[S29]`.
- Depth when directly under the rod is `L` minus the rod-tip height above the water
  (the guide's ~10 ft / 6 ft offset) `[S5]`.

Confidence: **high** for the qualitative behavior (fall → taut → swing to under the
rod); **medium** for the exact force/constraint implementation. The line is elastic,
so the radius is not perfectly rigid; the game may also implement the tether with
Unity joints rather than a pure spring force. No published values exist for line
stretch magnitude, water drag on lures, or lure mass/density.

### 2.3 Sink rate and lure buoyancy

- The lure data on unpack.wiki show no sink-rate field; the raw game object does have
  a `density` member `[S34]`. Whether all lures sink at the same rate is unknown; it is
  likely density-dependent.
- **Topwater** is special: the mod author reports the base game gives it **neutral
  buoyancy** (it hangs at whatever depth it stops at), no water drag, and ties it
  rigidly to the rod `[S29]` `[S30]` `[S33]`. This is why the mod adds buoyancy to
  keep topwater on the surface. This is a modder's measurement, not an official
  statement, but it matches player advice that topwater must be reeled to the surface
  `[S40]`.
- The Bobber is labelled "Stays visible on surface: Yes" on castchill.wiki `[S21]`,
  yet in the observed launch-build footage the bobber icon went well below the surface
  and swung under the boat `[S28]`. The wiki flag's exact meaning is therefore
  uncertain (possibly a rendering/visibility flag rather than a physics one).
- The **Dropshot** `Sinker Distance` values (35 and 45) have no published unit or
  formula. Likely they describe the sinker-to-bait offset of the dropshot rig (the
  lure category is described as bottom-fishing rigs `[S11]`), but this is a guess.
- `Track Underwater: Yes` on every lure page; its gameplay effect is not documented.

### 2.4 Letting line out

- In the base game, holding "let out line" most likely spools line out at
  `FishingLineConfig.spoolSpeed` while held. The actual rate is not published.
- The mod's README says the base game's reel drag "lets the reel's drag give line
  whenever tension spikes" `[S29]`, so even without holding the button, a heavy lure
  falling on a taut line may slowly pull line off the spool until the drag threshold
  is no longer exceeded. If true, the sink arc is not strictly constant-radius: line
  can lengthen slightly by drag slip. The observed bobber did move a long way toward
  the boat, consistent with the line remaining largely fixed, but frame measurements
  cannot rule out small drag payout.
- Whether "let out line" can pay out beyond the rod's spool distance in normal
  fishing is unknown; the guide treats "line length" as the maximum reach `[S5]`.

### 2.5 Cast distance / depth coupling

- The guide never says cast distance and depth are linked; it says depth equals line
  length. It also notes fish notice lures from a distance depending on eyesight and
  that casting long can reach different fish `[S5]`.
- It is therefore likely that **casting farther does not make the lure go deeper**;
  depth is controlled by rod line length and how much line you let out. This should be
  verified in-game before relying on it for balance.

### 2.6 Fight: clock vs tension

- There is a direct tension in the sources:
  - The guide says fish tire the whole time they are hooked, that a tight line tires
    them faster, and that slack line lets them recover `[S5]`.
  - The Live Lure author, who inspected the game against v1.3.0, says the base fight
    lasts a fixed time regardless of what the angler does; tension only affects line
    break, not stamina `[S29]` `[S31]`.
- Most likely the guide describes perceived behavior and the mod describes the actual
  timer; the base fight's outcome is dominated by gear (line strength and rod rating)
  and elapsed time. Treat "tight line tires faster" as unverified for the base game.
- The base `tooBig` behavior is also described two ways: "a fish too large for the rod
  breaks free within 2 seconds however tired it is" `[S5]` and "a fish too large for
  the rod breaks free within seconds" `[S5]`; an earlier review says an oversized fish
  "gets off the hook" rather than snapping the line `[S24]`. Which applies depends on
  the fish/rod mismatch and version.

### 2.7 Version / evidence limitations

- The frame-by-frame swing evidence is from a **launch-day video** (v1.0.0 era).
  Patch v1.0.1 (25 Jun 2025) did not change casting, line or fight mechanics `[S19]`.
  Patch v1.0.2 (5 Aug 2025) explicitly changed line slack, tension cues, bubble
  particles and fish movement `[S18]`; it may have changed how pronounced the swing
  feels. No frame-level measurement from a post-v1.0.2 recording was made here.
- The Live Lure source is third-party and was built/tested on v1.3.0 (160) `[S37]`;
  its comments about base-game behavior are observations/code reading, not official
  documentation.
- No developer statement, devlog, or official mechanics page describing the lure's
  gravity/pendulum model was found. The developers may consider it an implementation
  detail.

---

## 3. Implications / notes for Pocket Angler

### 3.1 What Pocket Angler does now (for comparison)

As of `main` at `91386a7` (branches `agent/lure-swing` and `agent/reel-physics`),
the fixed-line pendulum model of §2.2 is implemented:

- **Cast** (`src/game_cast.c`): hold OK charges `power_milli` (`POWER_SPEED_PER_S`
  900, 0→1000 in ~1.1 s). `cast_lock` sets `float_x` (44–104 px) from power and lays
  out a **fixed line length** `lure_line_len_milli`, the straight distance from the
  rod tip `(34, 8)` to the landing point `(float_x, 18)` (about 13–71 px). The lure
  flies a 320 ms ballistic arc (`AIR_GRAVITY` 240).
- **After landing** (`lure_update`): the lure is a point mass in water
  (`WATER_GRAVITY` 180 px/s², `WATER_DRAG` 10/s, terminal ~18 px/s) constrained by
  `lure_follow_line` to the circle of radius `lure_line_len_milli` around the rod
  tip; outward radial velocity is removed when the line goes taut. The lure sinks,
  the line tightens, and it swings toward the boat as a damped pendulum, settling
  almost directly below the rod tip: a near cast rests near (36, 31), mid (39, 49),
  far (80, 51). `HABITATS` in `src/game_data.c` are shaped around those rest points.
- **Letting line out** (hold Down in Wait): `lure_line_len_milli` grows at
  `PAYOUT_LINE_PX_PER_S` 34 px/s (capped 150 px) while `PAYOUT_GRAVITY` 360 px/s²
  pulls the lure deeper along the arc; released, the lure hangs on the longer fixed
  line.
- **Reeling** (hold OK in Wait → Retrieve): `retrieve_update` shrinks
  `lure_line_len_milli` continuously at `REEL_LINE_PX_PER_S` 42 px/s while the lure
  stays under the same gravity and fixed-line constraint; releasing OK leaves it
  swinging on the shorter line. The cast completes only once the line is shorter
  than the rod-tip height (`REEL_DONE_LINE_MILLI` = `(WATER_Y − ROD_TIP_Y) × 1000`),
  at which point the lure is at the surface under the rod tip and
  `advance_after_cast` resets the cast. Down in Retrieve returns to Wait with
  `pay_line`. Catching a fish still resets the cast immediately.
- **Line** (`src/game_line.c`): 12-node rope for rendering; rest length in
  Wait/Retrieve is the taut span plus `max(0, lure_line_len_milli − dist)` slack once
  the lure is wet. It does not feed force back to the lure.
- **Fight / fish**: `hook_fish` records `fight_x` from the live lure x; fish track
  `lure_x_milli`. The fight itself still uses Pocket Angler's separate tension/burst
  model, and `save.line_level` still only raises the snap threshold — line length is
  not yet a rod or upgrade stat.

Remaining differences from Cast n Chill:

- Cast power still sets both landing distance and line length, so a farther cast
  also means a longer line and therefore a deeper rest position under the rod. Cast
  n Chill's rule that depth comes from the rod's spool distance (line-length
  upgrades), not cast power, is not adopted; that is a gameplay/balance decision
  (see 3.3).
- The line is rigid: no spring stretch, no drag slip, no break while waiting. The
  rope is visual only and the fight model does not use `lure_line_len_milli`.
- One generic lure: no buoyancy/topwater exception, no per-lure sink rate or
  retrieve speed.
- Fight pacing and `line_level` semantics remain Pocket Angler's own.

### 3.2 Implementation notes (implemented)

The first pass shipped in `agent/lure-swing` + `agent/reel-physics` uses:
`lure_line_len_milli` as the single line-length state; the existing ballistic
flight to `float_x`; on wet, integrate gravity/drag and project the lure onto the
circle of radius `line_len` around the rod tip (removing outward radial velocity —
equivalent to the angular pendulum of §2.2 and avoids sin/cos in fixed point);
reel decreases `line_len`, let-out increases it; x clamped to 0..127 and y to
`LURE_Y_MAX`; the rope follows the moved lure and uses `max(0, line_len − dist)`
slack when taut. Taking the cast distance as the line length keeps casts within the
line's reach on the 128×64 screen, and the habitats were reshaped around the
settled positions.

The original screen-size caveat still applies to any future change: rod tip is at
(34, 8), seabed at 51, so a vertical drop reaches at most 43 px of depth while a
horizontal cast of 60–70 px needs a line of 70+ px. Option (a) above is what is
implemented (line length = cast distance); option (b) (cast power setting a target
depth band, pendulum only adding visible swing) was not used.

### 3.3 Design choices / trade-offs

- **Decoupling cast power from depth** is the main Cast n Chill-vs-Pocket Angler
  difference. In Cast n Chill, cast power/hold time = distance; depth is a function of
  the rod's line stat and letting line out. In Pocket Angler, cast power currently
  widens *and* deepens the cast (`CAST_X_SPAN` and `LURE_DEPTH_SPAN`), and the "sweet
  spot" is tied to that same power. If you adopt Cast n Chill's model, the sweet-spot
  cast still controls distance, but the depth band must come from line length/upgrades
  instead. That is a gameplay change, not just a physics change; decide before
  changing the state fields.
- **Line length as a rod/line upgrade** fits Cast n Chill's "Spool Distance 30→54 ft"
  progression and would give the existing `line_level` upgrade a second, more
  intuitive meaning (max depth + max cast distance), while `rod_level` remains reel
  speed and strength remains fight snap.
- **Taut swing vs. slack fall:** the desired feel is not a spring snapping the lure to
  the boat; it is a slow, damped swing. Use a small gravity constant and enough water
  drag that the lure settles under the rod in a few seconds, with maybe a slight
  overshoot. Cast n Chill's observed bobber took roughly 5–6 s to travel ~250 px in the
  854×480 video `[S28]`; at 128×64 scale that is a small, gentle motion.
- **Letting line out during a fight** in Cast n Chill increases line length and sinks
  the lure (or lets a fish run); in Pocket Angler `pay_line` currently only changes the
  floor for `ScreenWait` and uses a separate retrieve path. If you add line length as
  a shared variable, the fight model should eventually use the same variable for depth
  and run distance (the fish's `distance` currently moves its draw position, not
  `line_len`).
- **Fight numbers:** Cast n Chill's full-tension snap takes 4 s (2 s oversized) and
  its fish fight ~25–100 s, with a fixed drag that only slips when not reeling. Pocket
  Angler's `SNAP_HOLD_MS` is 350 ms and its bursts/tension model is quite different;
  don't copy Cast n Chill's timings without checking the 128×64 pacing. The useful
  idea to borrow is the *structure*: line length as a finite resource, drag as a
  tension threshold, and "let line out" as a real depth/position change rather than
  only a tension decay.
- **Rope rendering:** Pocket Angler already has a rope solver with gravity and water
  drag (`game_line.c`). Moving the lure endpoint in an arc will make the existing
  rope whip/sag naturally; no new line rendering is needed for a first pass.

### 3.4 Suggested verification once implemented

- Cast to the same power at shallow/deep spots; confirm the lure lands at the same
  horizontal distance and that its rest depth is set by the fixed line length. (In
  the current build that line length is the cast distance, so a farther cast rests
  deeper; confirming true Cast n Chill independence of depth would require making
  line length a rod/upgrade stat.)
- With no reel/let-out input, confirm the lure falls, goes taut, and ends directly
  under the rod tip; check the time and whether it overshoots (pendulum) versus stops
  dead.
- Hold let-line-out and confirm the lure drops deeper along the arc; hold reel and
  confirm it comes back up the arc toward the rod, not straight up a column.
- Verify seabed/surface clamps and that the rope renderer does not stretch or
  degenerate when the lure is directly under the rod tip.
- Verify the existing "sweet spot" cast marker still corresponds to the intended
  landing distance after decoupling depth.

---

## Sources

1. `[S1]` Cast n Chill Steam store page — https://store.steampowered.com/app/3483740/Cast_n_Chill/
2. `[S2]` Cast n Chill Wiki (castchill.wiki), "Getting started" — https://castchill.wiki/guides/getting-started
3. `[S3]` Cast n Chill Wiki, "Techniques" — https://castchill.wiki/guides/techniques
4. `[S4]` Cast n Chill Wiki, "How fish bite" — https://castchill.wiki/guides/how-fish-bite
5. `[S5]` Steam Community guide, "Cast n Chill Complete Guide" (creaker, v1.3.1) — https://steamcommunity.com/sharedfiles/filedetails/?id=3832166617 (read through https://r.jina.ai/https://steamcommunity.com/sharedfiles/filedetails/?id=3832166617)
6. `[S6]` Cast n Chill Wiki (unpacked data), "Mechanics" — https://castnchill.unpack.wiki/docs/mechanics/
7. `[S7]` Cast n Chill Wiki (unpacked data), "Rods" index — https://castnchill.unpack.wiki/docs/rods/
8. `[S8]` Unpacked data, Lil' Guppy (`rod01`) — https://castnchill.unpack.wiki/docs/rods/rod01/
9. `[S9]` Unpacked data, Horizon Caster (`rod05`) — https://castnchill.unpack.wiki/docs/rods/rod05/
10. `[S10]` Unpacked data, Timberjack (`rod06`) — https://castnchill.unpack.wiki/docs/rods/rod06/
11. `[S11]` Unpacked data, "Lures" index — https://castnchill.unpack.wiki/docs/lures/
12. `[S12]` Unpacked data, Bobber (`bobber01`) — https://castnchill.unpack.wiki/docs/lures/float/bobber01/
13. `[S13]` Unpacked data, Deep Jighead (`jighead02`) — https://castnchill.unpack.wiki/docs/lures/jighead/jighead02/
14. `[S14]` Unpacked data, Deep Glidebait (`glide02`) — https://castnchill.unpack.wiki/docs/lures/glidebait/glide02/
15. `[S15]` Unpacked data, Dropshot (`dropshot01`) — https://castnchill.unpack.wiki/docs/lures/dropshot/dropshot01/
16. `[S16]` Unpacked data, Topwater (`topwater01`) — https://castnchill.unpack.wiki/docs/lures/topwater/topwater01/
17. `[S17]` Unpacked data, "Lines" — https://castnchill.unpack.wiki/docs/lines/
18. `[S18]` Unpacked patch notes, v1.0.2 "Fish Fighting Update" — https://castnchill.unpack.wiki/docs/patches/v1.0.2/
19. `[S19]` Unpacked patch notes, v1.0.1 "Launch Patch" — https://castnchill.unpack.wiki/docs/patches/v1.0.1/
20. `[S20]` Cast n Chill Wiki, Topwater — https://castchill.wiki/gear/lures/topwater
21. `[S21]` Cast n Chill Wiki, Bobber — https://castchill.wiki/gear/lures/bobber
22. `[S22]` Cast n Chill Wiki, Dropshot — https://castchill.wiki/gear/lures/dropshot
23. `[S23]` Cast n Chill Wiki, Jighead — https://castchill.wiki/gear/lures/jighead
24. `[S24]` Shacknews review (Bill Lavoy, 27 Jun 2025) — https://www.shacknews.com/article/144913/cast-n-chill-review-score
25. `[S25]` Gameindustry.com review (John Breeden II, 14 Jul 2025) — https://www.gameindustry.com/reviews/game-review/cast-n-chill-delivers-a-perfectly-peaceful-fishing-adventure/
26. `[S26]` Adventures in Indie Gaming (James Francis, 18 Jun 2025) — https://indiegames.substack.com/p/gone-fishing-cast-n-chill
27. `[S27]` TheXboxHub review (Paul Renshaw, 27 Dec 2026) — https://www.thexboxhub.com/cast-n-chill-review/
28. `[S28]` Blitz, "The most relaxing fishing game this year (Cast N Chill)", YouTube, 16 Jun 2025 — https://www.youtube.com/watch?v=YKVzoPUhbs4 (frames inspected around 1:51–2:10)
29. `[S29]` Live Lure mod README (BepInEx 6, built/tested on Cast n Chill 1.3.0) — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/README.md
30. `[S30]` Live Lure, `LureController.cs` — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/LiveLure/LureController.cs
31. `[S31]` Live Lure, `Fight.cs` — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/LiveLure/Fight.cs
32. `[S32]` Live Lure, `Casting.cs` — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/LiveLure/Casting.cs
33. `[S33]` Live Lure, `Popper.cs` — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/LiveLure/Popper.cs
34. `[S34]` Live Lure, `SelfTest.cs` — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/LiveLure/SelfTest.cs
35. `[S35]` Live Lure, `Techniques.cs` — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/LiveLure/Techniques.cs
36. `[S36]` Live Lure, `FishSense.cs` — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/blob/main/LiveLure/FishSense.cs
37. `[S37]` Live Lure v0.8.0 release / tested game version — https://github.com/ElRashoMacuin24/CastNChill-LiveLure/releases/tag/v0.8.0
38. `[S38]` Steam discussion, "Lure mechanics and fish interest" — https://steamcommunity.com/app/3483740/discussions/0/603030907426725844/
39. `[S39]` Steam discussion, "Reeling mechanics suck now" — https://steamcommunity.com/app/3483740/discussions/0/603038516969012587/
40. `[S40]` Steam discussion, "Glidebait and topwater mechanic guide" — https://steamcommunity.com/app/3483740/discussions/0/603033738055534451/
41. `[S41]` Decompiled CastNChillModNMenu source (Thunderstore) — https://old.thunderstore.io/c/cast-n-chill/p/scotty/CastNChillModNMenu/source/ (used only for `FishingLineConfig` field names)
42. `[S42]` Reel & Chill extracted catalog (raw spool/break distances, v1.3.0) — https://github.com/savidini/reel-and-chill/blob/main/public/data/catalog.json
43. `[S43]` Unpacked data, Crankbait (`crankbait01`) — https://castnchill.unpack.wiki/docs/lures/crankbait/crankbait01/
