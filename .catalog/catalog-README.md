<!-- Copied to applications/Games/celebrity/README.md in the Flipper
     Application Catalogue when the manifest PR is opened; it shows through the
     Manifest link on the published app page. Not the repository README. -->

## Celebrity

A party word-guessing game for the Flipper Zero. One person describes the
celebrity on the screen without saying the name; their team guesses. Guessed
names stay guessed, and the game ends when the whole list has been used.

In a turn, Right scores a guess, Left skips, OK pauses and Back stops. While
paused, Up reveals the current person's description and attributes.

The app carries a list of more than two thousand people and unpacks it to
`/ext/apps_data/celebrity/celebrities.csv` the first time it runs. Replace that
file to play with your own list.

- Source: https://github.com/ccady/Celebrity
- Licence: GPL-3.0-or-later

[![Celebrity in the Flipper Application Catalogue](https://catalog.flipperzero.one/application/celebrity/widget)](https://lab.flipper.net/apps/celebrity)
