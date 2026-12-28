# Detective Zero

A procedural text detective game for Flipper Zero.

Every run generates a new case: a victim, a place, a weapon and four
suspects. Examine the crime scene to collect three clues, interrogate
the suspects to learn their traits (gloves, boots, coat), then accuse
the one suspect who matches **all** the clues. Only one suspect ever
matches every clue, so every case can be solved by pure deduction.

## How to play

1. Press **OK** on the title screen to start a new case.
2. **Examine scene** — read the weapon and the three clues.
3. **Interrogate** — pick a suspect and check their gloves, boots and coat.
4. **Accuse** — pick the suspect matching all three clues.
5. Press **OK** after the verdict to generate a fresh case.

## Controls

- **Up / Down**: move in menus
- **OK**: select / confirm
- **Back**: go back / exit

## Build

Install [uFBT](https://pypi.org/project/ufbt/) and run:

```sh
pip install ufbt
ufbt
```

The compiled `detective_zero.fap` appears in `dist/`. Copy it to
`apps/Games/` on the Flipper SD card, or deploy directly with
`ufbt launch` while the Flipper is connected via USB.

## Apps Catalog

This repository is prepared for a future proposal to the official
Flipper Apps Catalog (`manifest.yml` included). Screenshots for the
catalog listing will be taken from the real device with qFlipper
before any submission.

## License

MIT — see [LICENSE](LICENSE).
