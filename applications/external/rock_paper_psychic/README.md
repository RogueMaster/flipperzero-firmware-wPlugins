# Rock Paper Psychic

Rock paper scissors for the [Flipper Zero](https://flipperzero.one), against a Flipper that
learns your habits. First to 3 wins the match (or 5, or 10). Install it from the Flipper Apps
Catalog (Games), or build it yourself (below).

![The Flipper read you](screenshots/1_read_you.png) ![Pick your move](screenshots/2_pick.png)
![Countdown](screenshots/3_countdown.png) ![Match over](screenshots/4_match_over.png)
![Stats](screenshots/5_stats.png) ![Settings](screenshots/6_settings.png)

| Button | Does |
|---|---|
| Left / Right | choose Rock, Paper or Scissors |
| Up | settings: the level (Easy, Normal, Hard) and the match length (first to 3, 5 or 10), kept for next time |
| OK | throw: "Rock… Paper… Scissors… Shoot!", with a beep per beat and a buzz on Shoot |
| Down | stats (rounds, matches, best win streak, how often the Flipper read you, the move you play most) |
| Hold OK twice on the stats screen | reset the stats, and make the Flipper forget what it learned about you |
| Back | leave a screen, or close the game |

The LED shows the round: green you won, red you lost, blue a draw. When the Flipper
saw your move coming, the line under the hands says how ("You love Rock", "You switch
after a loss", "You beat my last move"): a hint about your own habits.

## The Flipper is not random

It commits to its move before the countdown starts (it never sees yours), but it learns
from the rounds before. Six small predictors each guess your next move:

- your favourite move so far
- what you played after your last move, the other times you played it
- the same, after your last two moves
- a step from your own last move: the same again, the one that beats it, or the one it beats
- a step from the Flipper's last move: copy it, beat it, or lose to it
- stay or switch, after a win, a loss or a draw

Each keeps a score: +1 when right, −0.5 when wrong, with older rounds fading (×0.85 each
round). A predictor that only guesses at random scores about 0, so the Flipper plays
against the best one only once it is clearly ahead. On **Hard** it also tries every
guess turned by one and two steps, which catches players who try to outthink it.

| Level | Plays at random | Second-guesses you |
|---|---|---|
| Easy | 1 round in 2 | no |
| Normal | 1 round in 8 | no |
| Hard | 1 round in 20 | yes |

Truly random play beats it as often as it beats you, on every level. "Flipper read you"
in the stats is the share of rounds it guessed your move.

It remembers you: what it learned is saved in
`/ext/apps_data/rock_paper_psychic/brain.bin` after every round (old habits fade
as new ones come in), the stats and level in `stats.bin` next to it.

### How strong is each level?

`tests/sim.c` runs the same brain on a computer against simulated players, 200 games of 300
rounds each. The Flipper's win / loss / draw:

| Player | Easy | Normal | Hard |
|---|---|---|---|
| random | 33 / 33 / 34 | 33 / 34 / 33 | 34 / 33 / 33 |
| plays Rock half the time | 37 / 31 / 32 | 40 / 30 / 30 | 39 / 30 / 31 |
| cycles Rock, Paper, Scissors | 66 / 17 / 17 | 91 / 4 / 4 | 96 / 2 / 2 |
| win-stay, lose-shift | 59 / 20 / 21 | 86 / 7 / 7 | 93 / 3 / 3 |
| beats the Flipper's last move | 66 / 17 / 17 | 91 / 4 / 5 | 96 / 2 / 2 |
| dodges its own favourite | 50 / 23 / 27 | 63 / 16 / 22 | 66 / 16 / 18 |
| a new habit every 25 rounds | 56 / 22 / 22 | 72 / 14 / 15 | 74 / 12 / 13 |

```sh
make -C tests
```

## Build and run

With the Flipper plugged in over USB (and qFlipper closed):

```sh
uvx ufbt launch    # build, copy to the Flipper, start it
```

[ufbt](https://pypi.org/project/ufbt/) is the SDK tool for the official firmware; `uvx`
runs it without installing it (`pip install ufbt` works too). The first run downloads the
SDK for the current release firmware and the ARM toolchain into `~/.ufbt`. Written for
firmware 1.5.1 (API 88.2). The app lands in `/ext/apps/Games/`, so it is also under
**Apps > Games** on the Flipper.

## Files

| File | What |
|---|---|
| `rps.c` | the game: screens, countdown, sounds, stats, saving |
| `brain.c`, `brain.h` | the Flipper's predictors, plain C with no Flipper headers |
| `tests/sim.c` | plays the brain against simulated players on the computer |
| `application.fam` | the app's manifest: id, name, category, icon |
| `sprites.h` | the three hands as text pictures, generated |
| `tools/gen_sprites.py` | draws the hands from rounded boxes and writes `sprites.h` |
| `tools/preview_sprites.py` | renders `sprites.h` to a PNG to check it |
| `rps_10px.png` | the 10×10 icon in the Apps menu |
| `docs/description.md`, `changelog.md` | the text in the Flipper Apps Catalog |
| `screenshots/` | taken from the Flipper's screen over USB, in qFlipper's format |

## License

MIT: see [LICENSE](LICENSE).
