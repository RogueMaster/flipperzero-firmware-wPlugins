# Celebrity

A party game for the Flipper Zero. One person holds the Flipper and describes
the celebrity on the screen without saying the name; their team guesses. Each
guess scores a point, and when the clock runs out the Flipper goes to the next
team. Guessed names stay guessed, so the game ends when the whole list is used
up.

The app is a single external application: it builds against whichever firmware
you point it at and needs no firmware sources in this directory.

## What it looks like

A turn in progress — the name to describe, the clock, and the team's round and
score:

![A turn in progress](docs/screens/game.png)

Paused, with every team's score:

![Paused](docs/screens/pause.png)

How to play:

![How to play](docs/screens/how-to-play.png)

## Building

With [ufbt](https://pypi.org/project/ufbt/), which fetches the SDK it needs and
requires no firmware checkout:

```sh
python3 -m pip install ufbt     # or: pipx install ufbt
ufbt                            # builds dist/celebrity.fap
ufbt launch                     # builds, installs and starts it over USB
```

By default ufbt builds against official firmware. For Momentum:

```sh
ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=release
ufbt
```

`--channel=development` builds against Momentum's development channel instead.

With a firmware checkout, instead of ufbt:

```sh
ln -s "$PWD" /path/to/firmware/applications_user/celebrity
cd /path/to/firmware && ./fbt fap_celebrity
```

`./deploy.sh` wraps both. By default it builds with the checkout named by
`FBT_ROOT` (default `../momentum-firmware`) — the firmware that checkout is
matches the firmware on the device — and then sends the app and the database
over USB and launches it. Set `BUILDER=ufbt` to build with ufbt instead.

Building for one firmware and installing onto another does not work: a `.fap`
records the API version it was built against, and the loader refuses one newer
than the firmware it is running on. Official firmware is API 88.2 and the
Momentum checkout here is API 87.1, so an official-firmware build will not load
on a Momentum device, and vice versa.

## Installing

1. The `.fap` for your firmware goes in `/ext/apps/Games/`: from a release,
   `celebrity-<version>-ofw.fap` for official firmware or
   `celebrity-<version>-momentum.fap` for Momentum; from a local build,
   `dist/celebrity.fap`.
2. `data/celebrities.csv` goes in `/ext/apps_data/celebrity/` — but only if you
   want to change the list. The `.fap` carries a compressed copy and unpacks it
   there the first time it runs, so the app is complete on its own.

The database is kept out of the `.fap` on purpose: it is end-user data, edited
on the card and replaced without rebuilding. Without it the app falls back to a
built-in list of 48 names.

## The people database

The shipped list travels inside the `.fap` as `assets/celebrities.csv.hs`, a
heatshrink-compressed copy, and is unpacked to
`/ext/apps_data/celebrity/celebrities.csv` the first time the app runs — which is
what makes the app complete when it is installed on its own, from the app
catalogue or anywhere else. The shipped list holds more than two thousand
people — real and fictional, from myth and history through film, television,
music, sport, science and the internet. A database already on the card is never
overwritten: it is yours once it exists. To get the shipped list back, delete
the file and relaunch.

To change the list, edit `data/celebrities.csv`, then run
`tools/pack_database.py` (it needs `heatshrink2`) and commit both. CI re-runs the
packer and fails if the two have drifted apart, because a stale packed copy
would silently hand out an old list to everyone who installs the `.fap`.

`data/celebrities.csv` is a header row followed by one row per person:

```
Name,Gender,Existence,Vitality,Nationality,Culture,Primary Media,Primary Field,Era,Description
Zeus,male,mythical,,,greek,,,,King of the Greek gods who rules Mount Olympus and hurls the thunderbolt.
```

The **first column is the name** and the **last is a description**, which the
pause screen can reveal as a hint. Everything in between is an attribute.

The attribute *names* are read from the header row, so you can add, rename or
reorder columns without touching the code — a new column shows up in the People
picker by itself. The People setting lists the attributes; opening one lists the
values found in that column. Ticked values are ORed — a person matches when
their cell is any one of them — and several ticked attributes are ANDed, so a
person has to match every filtered column. A blank cell is a value too: it
appears as **(none)**, and ticking it is how you ask for people with nothing
recorded there. An attribute with nothing ticked constrains nothing and shows no
tick at all.

Keep the header names and values short: an attribute name is held in 31
characters and a value in 31. A longer name is truncated and a longer value is
left out of the picker, so such a column cannot be filtered on — the people
still play, they just cannot be selected that way.

## Playing

- Settings hold the sound, the turn length (30/60/90 s), how many names to draw
  (20/40/60), the number of teams (1–4) and the people filter. They are saved to
  `settings.cfg` on the device.
- Under the timer: **Skip** moves on without scoring, **Got it!** scores and
  moves on, **OK** pauses, **Back** stops.
- While paused, **OK** resumes and **Up** reveals the current person's
  description and attributes — useful when a clue lands badly.
- Each team's turn draws a fresh random name from the ones still unguessed, so
  neither team inherits the name the other one got stuck on.
- The **Round** counter goes up when every team has had a turn. It is only a
  display — no rule depends on it.
- When every name has been guessed, the screen names the winner and shows the
  final scores. **OK** plays again with the same settings; **Back** returns to
  the title.

## Language

The interface is English only. The Flipper firmware has no language setting and
no localisation API: it ships a single set of English strings and ASCII-only
bitmap fonts, and there is nothing for an app to query or switch on. Carrying a
translation would mean bundling every string again per language and inventing a
way to choose one — work the firmware would have to do, not each app. The people
database is different: it is data you supply, and the app reads it as UTF-8,
accents included.

## Layout

| Path | What it is |
| --- | --- |
| `application.fam` | App manifest — name, icon, category, version, author |
| `main.c` | The whole app |
| `celebrity_font.h` | Embedded font with accented glyphs (`Beyoncé` needs one) |
| `text_wrap.h` | Word wrapping, shared with the previewer |
| `assets/` | Bundled with the `.fap`: UI strings, button glyphs and the app icon |
| `data/` | The people database, installed to the card — a compressed copy ships in `assets/` |
| `docs/` | The 2× pictures this README shows |
| `.catalog/` | Catalogue-only files: description, changelog, screenshots and the manifest |
| `deploy.sh` | Build and install over USB |
| `tools/` | Maintainer scripts: `pack_database.py`, `preview/` |

`assets/strings.txt` holds the How to play and About text and the menu title.
It is compiled into the `.fap`, so changing it needs a rebuild. Keep exactly one
space after each `Key:` — the firmware's string reader skips the colon plus one
byte, so `Key:value` loses its first letter.

The app icon is a 1-bit 10×10 PNG, `assets/celebrity_icon.png`.

## Previewing a screen

The screen is 128×64 with a button row along the bottom, so whether a line of
text clears that row is arithmetic that is easy to get wrong and impossible to
see in the source. `tools/preview/` draws a screen on the computer, at the app's
own coordinates, and writes a PNG of it:

```
python3 tools/preview/preview.py                    # every screen
python3 tools/preview/preview.py --screen pause --teams 4
python3 tools/preview/preview.py --list             # what can be drawn
```

By default each PNG is at 4× with a faint 8-pixel grid and a caption. `--bare`
writes the screen on its own, with no grid or caption, to `--out-dir`;
`--background` colours the paper behind it (a name such as `orange`, or
`#rrggbb`).

The pictures at the top of this file, and the catalogue screenshots in
`.catalog/screenshots/`, are not drawn by this tool: they are captured from the
running app. With [flipshot](https://github.com/ManeFunction/flipshot) installed
(`pipx install flipshot`) and the app showing the screen you want:

```
flipshot -p -s 4 -o .catalog/screenshots/1.png   # 512×256 on orange
flipshot -p -s 2 -o docs/screens/game.png        # 256×128, the README size
```

The catalogue wants 512×256 or 1024×512, landscape and unedited; `-s 4 -p`
produces exactly that from the same USB screen stream qFlipper uses. The
previewer remains the quick way to check a layout without a device, and the
only way to see where the ink lands, but its pictures are for development, not
for publishing.

The pause screen is drawn once per team count, since it lays out the scores from
them. The text page — How to play, About and the pause cheat share it — is drawn
once, wrapping the real `HowToPlay` text out of `assets/strings.txt`, so the
preview shows the words that will ship.

It builds against the firmware checkout's own u8g2 and the exact font tables the
canvas loads, so the picture is the picture — and along with each PNG it prints
where the ink landed and how much room is left before the buttons:

```
pause, 4 teams, round 2, 45s left
    y= 2..9    x from  46
    y=14..21   x from   2
    ...
  lowest text row: y=51, 2 px clear of the button row at y=54
```

It needs a C compiler, Pillow, and a firmware checkout (`$FBT_ROOT`, or
`../momentum-firmware`) for the u8g2 sources and font tables.

Two things to know. It is a drawing board, **not a test**: the coordinates are
typed out a second time in `tools/preview/render.c`, so it can drift from
`main.c` without anything failing — change a screen there and its copy here
together. And it only knows the screens listed in `render.c`; anything else has
no preview.

## Not affiliated

The shipped people list is a fan-made collection of public figures, historical
figures and fictional characters, written as brief descriptions of its own. It is
not connected to, endorsed by or licensed by any rights-holder — not Flipper
Devices, not any game publisher, not any film, television or book franchise.
Names are used descriptively, and the list is yours to replace: it lives in
`data/celebrities.csv` on the card, not inside the app.

## Author

C. Conrad Cady

## Licence

GPL-3.0-or-later: see [LICENSE](LICENSE).

Copyright (C) 2026 C. Conrad Cady.
