<div align="center">

<img src="media/hero.gif" alt="Archanoid Chess on a Flipper Zero" width="760">

# Archanoid Chess

**Real chess for the Flipper Zero, with its own engine.**<br>
Nine opponents, online play between two Flippers, a full game report and QR export, all on a 128×64 screen.

![Flipper Zero](https://img.shields.io/badge/Flipper%20Zero-app-FE8A2C?style=for-the-badge)
![Version](https://img.shields.io/badge/version-1.0-FE8A2C?style=for-the-badge)
![Engine](https://img.shields.io/badge/engine-Prevo--Nano-000000?style=for-the-badge)
![License](https://img.shields.io/badge/license-GPLv3-000000?style=for-the-badge)

![Official firmware](https://img.shields.io/badge/official%20firmware-1.5.x-555555)
![Momentum](https://img.shields.io/badge/Momentum-supported-555555)
![Build](https://github.com/Prevo128/archanoid-chess/actions/workflows/build.yml/badge.svg)
![Written in C](https://img.shields.io/badge/written%20in-C-555555)
![No dependencies](https://img.shields.io/badge/dependencies-none-555555)

[Install](#install) · [Features](#features) · [Opponents](#the-opponents) · [Prevo-Nano](#prevo-nano-the-engine) · [Online](#online-play) · [Gallery](#gallery) · [Build](#build-it-yourself)

</div>

---

## Why

The Flipper is a hacking tool, but it is also a little handheld with a d-pad, a speaker, a rumble motor and an LED. Archanoid Chess treats it like one: every piece slides, captured pieces burst into pixels, kings topple in slow motion when they are mated, and every button press gets an answer you can feel.

Under the hood is **Prevo-Nano**, a chess engine written from scratch for this app. It fits into a few kilobytes of RAM next to everything else, plays at about 2000 Elo at full strength, and still answers in a few seconds.

## Features

<table>
<tr>
<td width="50%" valign="top">

### ♞ Play
- **9 opponents**, from Pip the Pawn (~600) to Grandmaster Flip (~2000), plus a **custom bot** at any Elo from 400 to 2000
- **Two players** on one Flipper, the board turns for each side
- **Online** between two Flippers over the Sub-GHz radio
- **Chess clocks** from 1+0 to 30+0, the computer manages its own time
- **Premoves:** pick your next move while the computer thinks
- **Hints and undo**, and up to **3 stars** for a win without help
- **Board editor:** set up any position and play it

</td>
<td width="50%" valign="top">

### ♛ After the game
- **Game report** with an evaluation graph, accuracy for both sides and every inaccuracy, mistake and blunder
- Step through the game with the **engine's best move** shown as an arrow
- **History** of your last 20 games, each one can be reviewed again
- **Stats:** rating curve, record against every opponent, streaks
- **QR export:** scan the screen and the game opens on **chess.com** or **lichess**
- Every game is added to **games.pgn** on the SD card

</td>
</tr>
</table>

<table>
<tr>
<td align="center" width="33%"><img src="media/mate.gif" alt="Checkmate scene" width="100%"><br><sub><b>Checkmate.</b> The king topples, the card slides in.</sub></td>
<td align="center" width="33%"><img src="media/report.gif" alt="Game report" width="100%"><br><sub><b>Game report.</b> Analysed in the background, then move by move.</sub></td>
<td align="center" width="33%"><img src="media/exit.gif" alt="Goodbye animation" width="100%"><br><sub><b>Goodbye.</b> A checkerboard wave, a leaping knight, an old TV switching off.</sub></td>
</tr>
</table>

### ✦ Feel
- A **3×3 magnifier** next to the board shows the pieces around the cursor in big
- Hold an arrow and the cursor **glides** across the board; holding a piece, the arrows **jump between its legal squares**
- **Sound, rumble and LED** for moves, captures, checks, promotions, wins and losses, each one can be switched off
- The intro drops all 32 pieces onto the board, each one on its own note
- An in-app **Guide** explains every screen with a picture of the buttons

## The opponents

Each opponent has a style, not just a strength. Beat one to unlock the next.

| | Opponent | Style | Elo | Says |
|:-:|---|---|:-:|---|
| ♙ | **Pip the Pawn** | Clueless | ~600 | *"Hi! Go easy?"* |
| ♖ | **Rookie Rick** | Greedy | ~800 | *"Free pieces?"* |
| ♗ | **Bishop Bea** | Careful | ~900 | *"Careful now."* |
| ♘ | **Knightmare** | Tricky, loves knights | ~1100 | *"Hop hop hop!"* |
| ♖ | **Castle Carl** | Solid, keeps his king safe | ~1225 | *"Safety first."* |
| ♕ | **Queen Quinn** | Aggressive, hunts your king | ~1400 | *"Off with it!"* |
| ♗ | **The Professor** | Strong | ~1700 | *"Shall we?"* |
| ♔ | **Grandmaster Flip** | Maximum | ~2000 | *"Good luck."* |
| ? | **Custom bot** | Your choice | 400 to 2000 | |

The Elo numbers are estimates from engine matches between the levels, so the steps between them are real even if the absolute numbers are approximate.

## Prevo-Nano, the engine

A small engine with the techniques of a big one, tuned for a 64 MHz Cortex-M4 and a few kilobytes of memory.

- **Search:** principal variation search with iterative deepening, a transposition table, null move pruning, late move reductions, killer moves and a quiescence search for captures
- **Evaluation:** tapered between middlegame and endgame, with piece-square tables, pawn structure (doubled, isolated and passed pawns), rooks on open files, the bishop pair and king safety
- **Incremental:** the evaluation is carried along move by move instead of being counted from the whole board, and the pawn structure has its own exact cache. Together this made the engine about 40% faster without changing a single move
- **Characters:** every opponent is a node and time budget, a bit of noise for human-looking mistakes, and personality bonuses (Knightmare loves knights, Queen Quinn hunts your king)
- **Memory aware:** the hash table sizes itself to the free RAM at start and gives memory back when online play or the QR export needs it
- **Verified:** move generation is checked with **perft** on the standard test positions; speed changes are checked to play the exact same moves

The engine runs on its own thread, so the screen stays smooth while it thinks. The same thread writes saves and the PGN to the SD card between searches.

## Online play

Two Flippers find each other over the **Sub-GHz radio** (433.92 MHz, or another band your region allows). One hosts with a time control and a color, the other scans and joins.

- Moves are sent with sequence numbers and acknowledgements, so a lost packet is simply sent again
- Clocks, draw offers, resigning and rematches (colors swap every game)
- If the other player leaves the game, you get the win; if the signal drops, the screen shows it
- The radio only sends on bands that are valid for the hardware and allowed in your Flipper's region

## QR export

Open **Export QR** from the pause menu, the result card, the history or the game report.

- **Page 1 is always a link:** scan it and the game opens in the analysis board of **chess.com** (default) or **lichess** (Settings → Export to). If the whole game does not fit into one code, the link opens the final position
- The next pages hold the full **PGN** in a few parts, ready to copy

## Gallery

| | |
|:-:|:-:|
| ![Game](screenshots/ss0.png) | ![Main menu](screenshots/ss1.png) |
| A game against Queen Quinn: the knight is lifted, its squares are marked | Main menu |
| ![New game](screenshots/ss2.png) | ![Custom bot](screenshots/custom_bot.png) |
| Choosing an opponent and a clock | The custom bot, any Elo from 400 to 2000 |
| ![Result](screenshots/ss4.png) | ![Report](screenshots/ss3.png) |
| A win with three stars | The game report |
| ![Pause](screenshots/ss5.png) | ![Export](screenshots/ss6.png) |
| Pause menu with the opponent card | QR export, scan to open on chess.com |
| ![PGN pages](screenshots/export_pgn.png) | ![History](screenshots/history.png) |
| The PGN as QR pages | History of the last 20 games |
| ![Profile](screenshots/profile.png) | ![Rating](screenshots/rating.png) |
| Your rating and record | Rating curve |
| ![Opponents](screenshots/opponents.png) | ![Editor](screenshots/editor.png) |
| Record against every opponent | Board editor |
| ![Piece palette](screenshots/editor_palette.png) | ![Online](screenshots/online_scan.png) |
| Picking a piece in the editor | Finding a game online |
| ![Draw offer](screenshots/online_draw.png) | ![Settings](screenshots/settings.png) |
| A draw offer from the other Flipper | Settings |

## Install

**From the Flipper Apps Catalog** (once published): Apps → Games → **Archanoid Chess** in the Flipper mobile app or on lab.flipper.net.

**By hand:**
1. Download the newest build from [Releases](https://github.com/Prevo128/archanoid-chess/releases/latest), or from **bin/**: [bin/archanoid_chess.fap](bin/archanoid_chess.fap) for the official firmware, [bin/momentum/archanoid_chess.fap](bin/momentum/archanoid_chess.fap) for Momentum. Both are rebuilt automatically for the current firmware release on every change.
2. Copy it to **SD Card/apps/Games/** with qFlipper or the Flipper mobile app.
3. Open it under **Apps → Games → Archanoid Chess**.

On other firmware versions, build it yourself (below).

## Controls

| Button | On the board | In menus |
|---|---|---|
| **Arrows** | Move the cursor (hold to glide). Holding a piece: jump between its legal squares | Choose |
| **OK** | Pick up a piece, put it down. While the computer thinks: premove | Select |
| **Hold OK** | Hint: the best move as an arrow | Reset stats (Settings), QR export (report) |
| **Back** | Put a held piece down, cancel a premove, or pause | Back. On the main menu: quit |
| **Hold Back** | Save the game and quit | Quit, from any screen |

## Files

Everything lives in **SD Card/apps_data/archanoid_chess/**:

| File | What |
|---|---|
| games.pgn | Every finished game, in PGN |
| history.bin | Your last 20 games for review |
| stats.bin | Rating, records, streaks |
| autosave.bin | The game in progress (Continue) |
| settings.bin | Name, sound, rumble, lights, export site |

## Memory tip

If the app says *"RAM: … free, need …"*, close **qFlipper** (or unplug the USB cable) and try again. An open qFlipper session holds a lot of the Flipper's memory. Bluetooth to the phone app is fine.

## Build it yourself

You need [uFBT](https://github.com/flipperdevices/flipperzero-ufbt):

```sh
git clone https://github.com/Prevo128/archanoid-chess
cd archanoid-chess
ufbt              # build
ufbt launch       # build, install and start on a connected Flipper
```

For Momentum, point uFBT at its SDK first: `ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json`.

The test programs in **test/** run on a PC: **perft.c** checks the move generator against known node counts, **match.c** and **ladder.c** let the levels play each other to calibrate their Elo.

## Changelog

See [CHANGELOG.md](CHANGELOG.md).

## Credits

Made by [Prevo128](https://github.com/Prevo128).
QR codes are generated with [Project Nayuki's QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) (MIT).

The device in the animations is a photo by **Turbospok**, [File:Flipper Zero.jpg](https://commons.wikimedia.org/wiki/File:Flipper_Zero.jpg) on Wikimedia Commons, licensed [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Its screen was replaced with frames rendered by the app's own drawing code. The animations in **media/** are shared under the same license.

## License

Archanoid Chess and the Prevo-Nano engine are free software under the **GNU General Public License v3.0 or later**, see [LICENSE](LICENSE). You may use, study, change and share them; if you share something built from this code, it has to be under the same license, with its source. The bundled QR code library is MIT (see qrcodegen.c). The animations in media/ are CC BY-SA 4.0 (see Credits).
