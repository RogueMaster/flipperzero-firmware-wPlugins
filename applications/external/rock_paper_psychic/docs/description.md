# Rock Paper Psychic

Rock paper scissors against a Flipper that learns your habits. First to 3, 5 or 10 wins the match.

The Flipper picks its move before the countdown starts, so it never sees yours. It reads your earlier rounds instead, and when it sees your move coming, it tells you how: "You love Rock", "You switch after a loss", "You beat my last move". Mix it up, or it will catch you.

## How to play

- **Left / Right**: choose Rock, Paper or Scissors
- **OK**: throw. Rock, Paper, Scissors, Shoot, with a beep on each beat
- **Up**: settings, the level and the match length
- **Down**: your stats, including how often the Flipper read you and the move you play most
- **Hold OK twice** on the stats screen: reset the stats, and make the Flipper forget you
- **Back**: leave a screen, or quit

The LED shows each round: green you won, red you lost, blue a draw.

## How it reads you

Six small predictors each guess your next move: your favourite move, what you played after your last move and after your last two moves, a step from your own last move or from the Flipper's, and whether you stay or switch after a win, a loss or a draw. Each keeps a score that fades over time, and the Flipper plays against the best one once it is clearly ahead. What it learns is kept between games.

## Levels

- **Easy**: plays at random every other round
- **Normal**: plays at random one round in eight
- **Hard**: one round in twenty, and it second-guesses players who try to outthink it

Truly random play beats it as often as it beats you, on every level.
