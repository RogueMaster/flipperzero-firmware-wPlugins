# Sans Battle

A fan-made Undertale boss battle game for Flipper Zero (`128x64` 1-bit display), built with the classic `ViewPort` + `Canvas` + `Input` architecture and non-blocking `furi_hal_speaker` audio.

## Gameplay

- **Dialogue menu**: Sans talks between turns. Switch with Left/Right between `FIGHT` and `HEAL` (Butterscotch Pie), press OK to confirm.
- **FIGHT**: a moving timing bar determines your damage. Hit close to the center for a critical strike (`get dunked on!!`). Press Back to return to the menu before attacking.
- **HEAL**: eat a pie to restore `+32 HP` (4 pies per run, also clears KR poison). Max HP is `92`.
- **Bullet waves**: 6 handcrafted waves (`Bone Hall`, `Blue Bones`, `Bounce`, `Crossfire`, `Gaster Mix`, `Panic Room`) with red and blue SOUL physics, bones, gates, platforms, trampolines and Gaster Blasters.
- **KR (Karmic Retribution)**: getting hit adds poison-style damage over time and triggers brief invulnerability frames.
- **Music & SFX**: Megalovania-inspired chiptune loop and sound effects synthesized through the Flipper speaker without blocking gameplay.
- **Sprites**: 1-bit pixel-exact adaptations of three official Undertale Sans poses (`spr_sans_d_0`, `spr_sans_laugh_0`, `spr_sans_shrug2_0`), converted with luminance thresholding to preserve the jacket seam, skull and slippers contrast.

## Building

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and run from this directory:

```sh
ufbt
```

The resulting binary will be in `dist/` (`sans_battle.fap`).

## Installing on a Flipper Zero

With the Flipper connected over USB:

```sh
ufbt launch
```

Or copy `dist/sans_battle.fap` to `/ext/apps/Games/sans_battle.fap` on the microSD card and open it from **Applications -> Games -> Sans Battle**.

## Controls summary

| Action | Button |
| --- | --- |
| Menu selection | Left / Right |
| Confirm / Attack | OK (center button) |
| Move SOUL (Red mode) | Up / Down / Left / Right |
| Move and jump (Blue mode) | Left / Right to move, Up to jump |
| Back to dialogue / Exit | Back |

## Credits and license

- Game code is licensed under the MIT License (see `LICENSE`).
- This is an unofficial fan-made tribute to **Undertale** by **Toby Fox**. Undertale, Sans, Megalovania and Gaster Blasters belong to their original creator. No original game audio files are included; music is synthesized from note frequencies at runtime. Sprites are hand-verified 1-bit monochrome adaptations of the original sprites.
