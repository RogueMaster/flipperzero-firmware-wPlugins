# Bug: line always snaps after the first cast ("it goes up without reeling in")

Status: **open / root cause narrowed, not yet fixed** (investigated 2026-12-30).

## Report

> Bug - line always breaks after first cast - it goes up without reeling in

i.e. the fight tension gauge climbs even when the player is not holding OK
(reeling), and the line snaps (`SNAP! THE LINE BROKE`).

## How the fight code works

In `src/game_fight.c` `fight_update()` tension only increases while
`state->holding` is true:

- `holding` && calm: tension `+300/s`, distance `-reel_speed/s`
- `holding` && burst: tension `+(300 + burst_strength)/s`, distance grows
- `!holding`: tension `-420/s` (or `-620/s` with Down = give line)
- `!holding` for 1.5 s below `SLACK_TENSION` (120) → `GOT AWAY` (slack)
- tension `>= snap_at` (900 + 30/line level) for 350 ms → `SNAP! THE LINE BROKE`

So "the gauge goes up without reeling in" means **`state->holding` is stuck
true**.

`holding` is set true in two places:

- `hook_fish()` (`src/game_fight.c:97`): `state->holding = true; // the strike
  press may still be held down`
- `enter_retrieve()` (`src/game.c:98`): `state->holding = true; // the OK press
  that switches into the retrieve is already on its way to reeling`

It is cleared by the OK **release** (`src/game.c:495` / `:502`,
`state->holding = pressed`) or by `enter_cast` / `enter_wait` /
`finish_cast` / pause.

## What was checked

### Headless simulation (clean key events) — fight is winnable

Drove the real game modules (`src/game*.c`, `src/save.c`) with a fixed 16 ms
step through 4 full casts (cast → wait → bite → strike → pulse OK/release on
high tension or THRASH → land → next cast). Every fight landed the fish on
both the easy first catch (`easy_first`, no bursts) and later casts (with
bursts). With OK released the tension decays as expected and the fish
escapes via slack after ~2.3 s — it does not snap by itself.

So the fight tuning/logic is not broken with clean input; a clean press/release
pair always clears `holding`.

### Live dev-server session — stuck `holding` observed

While the user was playing in the browser emulator (`make dev`, sim #22 in
`/private/tmp/.../tasks/b9zi2qqn5.output`):

- The final logged input before the capture was `sim: key Ok down` (the dev
  server only logs presses, not releases — this itself makes debugging
  releases hard).
- A captured frame showed the fight screen with the `THRASH! LET GO` banner
  and tension around ~460.
- With **no further key presses** (log line count unchanged), the tension
  gauge kept climbing and the game transitioned to the snap result, then sat
  on the catch/result card and later back at the dock screen (coins went
  262 → 162 after buying the line upgrade, so the user had also tried to
  raise the snap threshold).
- The dev log for that session had runs of 16 / 8 / 54 / 29 consecutive
  `Ok down` events and only a few `Down` presses — consistent with lots of
  pulsing OK in fights and short OK taps.

This confirms `holding` remained true in the running session after OK was no
longer held.

## Leading hypothesis

The OK **key release** is lost / not processed in the browser→dev-server→sim
input path, so `hook_fish()` leaves the fight stuck in `holding = true`.

Candidate reasons:

1. **HTTP key POST ordering / drop in the emulator.** `emu/web/app.js`
   `sendKey()` fires `fetch('/key', ...)` without awaiting; `onKeyUp()` only
   sends `up` if `heldByCode` still has the code (cleared by `blur` /
   `visibilitychange` via `releaseAll()`). If a keydown/keyup pair is
   reordered or a keyup is dropped (tab switch/blur edge cases, fast taps),
   the game gets a press without a release.
   - A Node `fetch` concurrency test (200 back-to-back unawaited pairs)
     arrived in order every time, so this is not yet reproduced outside the
     browser; real Chrome connection pooling was not tested.
2. **Game assumes the strike press is still held.** `hook_fish()` sets
   `holding = true` unconditionally even if the key-up event has already been
   delivered/ignored (e.g. swallowed on another screen or the same tick), and
   there is no reconciliation against actual key state.
3. Not ruled out: device-side input event loss (`src/main.c` queue drop) or a
   screen-transition edge case in `play_on_key` (`src/game.c`).

## Ruled out

- Fight constants/regression from recent merges: `game_fight.c` tuning and
  logic are unchanged since the reel-physics commit; only result-card fields
  were added.
- Fish/burst data causing inevitable snaps: pulsing play beats bursts on all
  species tried; letting go during bursts and holding in calm works.
- Physics/reel retrieval changes: `retrieve_update()` only runs in
  `ScreenRetrieve`, not during a fight.

## Suggested fix direction

- Make input state robust instead of assuming a release will arrive:
  - Track the physical OK state (keydown/keyup) in one place shared by
    wait/fight/retrieve, and have `hook_fish()` / `enter_retrieve()` inherit
    it rather than force `holding = true`; or
  - Serialize key POSTs in `emu/web/app.js` (one in-flight chain) and/or
    include a held-key state, and make sure `blur` always releases.
  - Optionally log `up` events in `emu/sim_main.c`/dev log (or only when a
    release is unmatched) to catch lost releases.
- Consider a safety net: in the fight, if `holding` is true but no OK press
  is actually down (or for the emulator, reconcile with key state), treat it
  as released. A minimal safe version is only clearing `holding` on real
  keyup and fixing the emulator ordering; the device path (`main.c`) queues
  press/release events in order and should be checked separately if the bug
  reproduces on hardware.

## Open questions / next steps

- Reproduce in a real browser (Chrome) with keydown/keyup logging to confirm
  whether the `up` POST is lost or arrives before `down`.
- Check whether the same stuck-holding happens on the Flipper device or only
  in the browser emulator.
- Add a headless regression test: press OK to hook, release OK immediately,
  assert tension decays (no snap).
