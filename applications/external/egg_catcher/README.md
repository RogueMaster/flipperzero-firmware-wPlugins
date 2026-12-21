# Egg Catcher

Help a raccoon catch eggs rolling down four ramps on Flipper Zero.
Each catch earns a point. A missed egg hatches into a chick and resets
your streak. Keep your points and try again as often as you like.

## Play

- **Left / Right** move the basket to that side. Tap once and let go.
- **Auto** is the default for kids. The raccoon follows the height of the next
  egg on your side. Watch the eggs nearest the ends of the ramps.
- **Manual** lets you use **Up / Down** to raise or lower the basket.
  Switching sides keeps the height you chose.
- **Hold OK** for 200 ms to open settings. Use the D-pad to switch between
  Auto and Manual, then tap **OK** to save and resume. A shorter press
  pauses the game only while held.
- **Back** quits, including from settings. Unconfirmed changes are discarded.

Eggs arrive more often as your streak grows, up to 30 catches in a row.
A miss slows down the next spawns. Eggs already rolling keep their speed.

The height setting lives in `/ext/apps_data/egg_catcher/height.bin`.
Each launch starts a new score.

## Build and install

Build with `./fbt fap_egg_catcher` from the RM repository root.
Find it under **Apps → Games → Egg Catcher**.

The [upstream host tests](https://github.com/maciej/flipper-egg-catcher/tree/fa669644cb6b409811e240821ffd6b4288ac564c/tests)
cover both basket modes.

[MIT license](LICENSE)
