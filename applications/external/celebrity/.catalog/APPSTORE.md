# Celebrity

Celebrity is a party word-guessing game for the Flipper Zero. One person holds
the Flipper and describes the celebrity on the screen without saying the name;
their team guesses. Each correct guess scores a point. When the clock runs out,
the Flipper goes to the next team.

## How it plays

- Choose the number of teams, the length of a turn, and how many names to draw.
- Press Right when your team guesses the name, Left to skip it, OK to pause, and
  Back to stop.
- Guessed names stay guessed. The game ends when the whole list has been used,
  and the screen names the winner.
- The Round counter goes up when every team has had a turn. It is a display
  only.

## People

The app carries a list of more than two thousand people, so it works as soon as
it is installed. They come from every corner: monarchs and generals, saints and
gods, scientists and astronauts, film and television, rock and country, sport,
cartoons and comics, and the internet. The list can be replaced: put a CSV file
in the celebrity folder under apps_data on the card. The CSV has a header row, a
name in the first column, a description in the last, and any attributes in
between. Attributes appear in the People setting by themselves, so you can play
with just one decade, one country or one medium.

## Settings

Settings hold the sound, the turn length, the number of names per game, the
number of teams, and the people filter. They are saved on the device. The filter
can pick values from any attribute; values within one attribute are ORed and
separate attributes are ANDed.

## Language

The interface is English only. The Flipper firmware has no language setting and
no localisation API, so there is nothing for an app to switch. The people list is
different: it is read as UTF-8, accents included.

## Licence

GPL-3.0-or-later. Source and releases:
[github.com/ccady/Celebrity](https://github.com/ccady/Celebrity).