# Claude & the Dolphin — a Flipper Zero story game

A tiny choose-your-path story + quiz game for the [Flipper Zero](https://flipperzero.one/).
Claude, a little robot, falls **inside** a Flipper Zero and must cross its rooms
— Radio, NFC, GPIO, Infrared — with the help of the dolphin to reach the exit.
Each room has mini-quizzes about what a Flipper actually does.

Hand-drawn 1-bit art (dithered illustrations), dialogue bubbles, score & lives,
and progress saved to the SD card.

![Story](screenshots/story.png)

## Rooms
![Zones](screenshots/zones.png)

## Controls
- **Up / Down** — move the selection
- **OK** — confirm / continue
- **Back** — return to the menu (progress is saved)

## Gameplay
- Cross 4 zones, answer 8 mini-quizzes about the Flipper.
- Right answer: +1 score. Wrong answer: −1 life (3 to start).
- Run out of lives → game over. Reach the exit → you win.
- Your progress is saved to `/ext/apps_data/claude_story/save.bin`, so you can
  **Continue** from the menu.

## Build & install
Uses [ufbt](https://pypi.org/project/ufbt/):

```sh
python -m pip install --upgrade ufbt
cd flipper-claude-dolphin
python -m ufbt            # builds claude_story.fap
python -m ufbt launch     # install + run on a connected Flipper
```

The build also drops `dist/claude_story.fap`, which you can copy to
`SD Card/apps/Games/` with qFlipper.

> **Note on firmware:** built against the official SDK (API 88). On some
> firmwares you may get an "App Too New" prompt — press **Continue**, it runs
> fine. Rebuild with your own firmware's `ufbt` to remove the warning.

## Credits
- Made by **SnowDiablo**.
- Built with [Claude Code](https://claude.com/claude-code); illustrations
  generated then dithered to 1-bit for the Flipper's 128×64 screen.

## License
MIT — see [LICENSE](LICENSE).
