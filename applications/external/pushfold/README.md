# Push/Fold for Flipper Zero

Heads-up no-limit hold'em preflop charts (no ante) on a Flipper Zero, from the Heads-Up Trainer (a separate project): push/fold at 5–15bb, and the solved charts for 20–40bb. It also has the trainer's drill: you're dealt a hand in a spot, choose what to do, and see the chart.

## The menu

| Row | Left/Right | OK |
| --- | --- | --- |
| Charts | | Open the charts |
| Drill | Which stacks to drill: all of them, 5–15bb or 20–40bb | Start the drill |
| Player | Standard or Low-stakes, for the charts and the drill | Switch |

Back on the menu exits. Back from the charts or the drill returns to the menu.

## The charts

| Stacks | Chart | Spot | Actions |
| --- | --- | --- | --- |
| 5–15bb | Push | Button, first to act | Shove / Fold |
| 5–15bb | Call | Big blind, facing an all-in | Call / Fold |
| 5–15bb | vs Limp | Big blind, facing a limp | Shove / Check |
| 20–40bb | Open | Button, first to act | Raise (a min-raise) / Fold; against a low-stakes player, Raise / Limp / Fold |
| 20–40bb | Defend | Big blind, facing a min-raise | All-in / 3-bet (to 6bb) / Call / Fold |
| 20–40bb | Call | Button, raised and facing an all-in | Call / Fold |
| 20–40bb | vs Limp | Big blind, facing a limp | Raise / Check |

Each chart comes in two versions: Standard, and Low-stakes (the trainer's low-stakes league). As in the trainer, vs Limp at 20–40bb is the deep-stack chart, the same at every stack and against every player.

### The screen

The left side is the 13×13 chart: pairs run down the diagonal, suited hands are above it and offsuit hands below, as in the trainer. Each hand is marked with its action:

- solid: Shove, Call, Raise or All-in
- checker: Limp or 3-bet
- small square: Call in Defend
- dot: Fold, or Check against a limp
- blank: a hand that never gets here (in Call at 20–40bb, the hands the button didn't raise)

The right side shows:

- the chart, its stack and the player type
- the hand under the cursor and what to do with it at this stack (a dash if it never gets here)
- every stack the chart is played at, with this chart's stack highlighted and the hand's mark under each
- the share of all hands that play rather than fold (against a limp, that raise or shove rather than check)

### Controls

| Button | Does |
| --- | --- |
| D-pad | Move the cursor |
| OK | Next chart at this stack |
| Hold OK | Next stack, from 5bb up to 40bb and round again. Between 15bb and 20bb each chart becomes the one for the same seat: Push becomes Open, Call becomes Defend, and vs Limp stays vs Limp |
| Hold Back | Switch between Standard and Low-stakes |
| Back | Back to the menu |

## The drill

As in the trainer, it deals a random spot from the charts (half of them from 5–15bb and half from 20–40bb when drilling every stack) at a random stack, and a hand weighted by how often it's dealt. Half the hands are drawn from those the chart plays, so the decisions that matter come up often. The screen shows your seat, the stack, what has happened, your two cards, your score and streak.

The answer buttons are the trainer's, shown along the bottom:

| Button | Does |
| --- | --- |
| Left | Fold; against a limp, Check |
| Right | Call, or Limp when first to act at 20–40bb |
| OK | All-in, Raise or Re-raise |

Every bet counts as one answer, as in the trainer: in Defend, Re-raise is right for both the all-in and the 3-bet hands.

Then the chart for that spot comes up with the cursor on your hand, headed:

- **Correct**, with your streak
- **Also fine**: a mixed hand next to a different action on the chart, where the other answer counts too (as the trainer's "close" answers). It counts as right and keeps your streak, but doesn't add to it
- **Not quite**, with what you chose

The D-pad moves around that chart, OK deals the next hand and Back returns to the menu.

A hand you get wrong comes back, marked Review: after 3 hands (4 if you miss it again), then after 8 and 30 more, until you've got it right three times running. The score, streak and missed hands last until you exit the app.

## Build and install

Needs Python and [ufbt](https://pypi.org/project/ufbt/) (`pip install ufbt`). Close qFlipper first, including from the system tray: it holds the Flipper's USB port. If Push/Fold is open on the Flipper, exit it too: ufbt can't close it. From this folder:

```powershell
python -m ufbt launch
```

That builds the app, copies it to `apps/Games` on the SD card and starts it. Afterwards it's under Apps → Games → Push/Fold. `python -m ufbt` alone just builds it, to `dist/pushfold.fap`.

## When the charts change

`chart_data.h` is generated from `SOLVED`, `LEAGUE_RAISE` and `LIMP_RAISE` in `heads-up-trainer.html`, along with the drill's "also fine" answers (the trainer's `closeAlts`),, read from `../HeadsUpTrainer` next to this folder. After changing the charts there:

```powershell
python gen_charts.py
```

If the trainer is somewhere else, give its path: `python gen_charts.py path\to\heads-up-trainer.html`.

## License

MIT: see [LICENSE](LICENSE).
