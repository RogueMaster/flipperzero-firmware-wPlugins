# CommTech Reader 1999

A Flipper Zero app that reads Hasbro's 1999 Star Wars Episode I CommTech chips and plays the voices stored on them.

![CommTech Reader 1999 on the Flipper: the opening, then scanning, playing and emulating a chip](docs/app.gif)

## Why won't my phone or the Flipper's own NFC app scan a CommTech chip?

CommTech chips use the same radio frequency as NFC (13.56 MHz), but they don't speak typical NFC language. A phone or an ordinary NFC app asks its usual questions, but the chip doesn't answer. It waits for the wake-up signal of its own reader. Which is why you never get anything out of them... Until now!

This app makes the Flipper act like the original reader. There is nothing to solder and nothing to add.

If you want to read about all the nerd stuff, [check out the full decoding saga here](https://banquii.github.io/commtech-reader-1999/).

## What it does

- **Reads** a chip held against the Flipper's back.
- **Plays** its phrases on the Flipper's speaker. The speech data lives on the chip!
- **Saves** chips to the SD card, so you can play them again without the chip.
- **Exports** each phrase as a WAV file.
- **Emulates** a chip when you hold the Flipper on an original CommTech reader. 

> ### 🏁 Exclusive download: PodDash // a new Flipper Zero desktop animation
> Decoding the CommTech reader was fun but challenging. When that first chip finally spoke on the Flipper, I felt like Anakin crossing the finish line at the Boonta Eve Classic. So I made this cute little desktop animation to celebrate solving one of the galaxy's biggest mysteries. You can download it for your Flipper even if you don't want the CommTech app.
>
> ![PodDash: a dolphin races a podracer across the desert](poddash/PodDash.gif)
>
> **[Download PodDash](https://github.com/banquii/commtech-reader-1999/releases/latest/download/PodDash_v1.0.zip)** · [How to install it](poddash/INSTALL.md)
>
> It needs Momentum firmware, because it's a Momentum asset pack. Its pictures take about 34 KB of memory.

## Install

You need a Flipper Zero with an SD card and **Momentum firmware mntm-012**. That is the only version I have tested. Other versions, and other firmware, may refuse to start the app.

1. Download [`commtech_probe.fap`](https://github.com/banquii/commtech-reader-1999/releases/latest/download/commtech_probe.fap).
2. Copy it to the `apps/NFC` folder on the Flipper's SD card. Keep the file name: the Flipper uses it to find your saved chips and settings.
3. On the Flipper, open **Apps → NFC → CommTech Reader 1999**.

## Scan a chip

1. Lay the chip flat on the middle of the Flipper's back.
2. Pick a mode. **Classic** plays one phrase per scan, like the toy. **Advanced** plays them all.
3. Keep the chip still until it speaks. This takes a few seconds.

Afterwards, **More** gives you the option to Save, Replay and WAV export. **Emulate** lets you play the chip audio on the original reader using only the Flipper Zero.

**If a read fails:**
- Move the chip a little, or turn it over, and scan again.
- Hold it still. The scan picture pauses for a moment during the read, and that's normal.
- Set **Settings → Read warm-up** to 2 or 3 seconds. Shorter times are less reliable.

**If the reader doesn't answer the Flipper:** Ensure the CommTech chip is out of range of the reader and the Flipper Zero, check that the reader is switched on, and place the Flipper Zero back on the reader. It works best positioned closer to the bottom of the reader, where the antenna is. Position matters a lot.

## Build it yourself

`sh tools/build.sh` builds the app. The steps to set it up are at the top of [that file](tools/build.sh).

| Folder | What's in it |
|---|---|
| `app/` | The app. `cp_capture.c` reads a chip, `d6.c` turns its bits into speech, `cp_player.c` plays it, `cp_answer.c` emulates a chip, and `commtech_probe.c` ties it together |
| `tools/` | The build script, a Python decoder for saved chips (`commtech_decode.py`) and a small test |
| `poddash/` | PodDash's preview and install steps |
| `docs/` | The website |

## Learn more

- **[The story](https://banquii.github.io/commtech-reader-1999/):** how I worked it out, including what failed.
- **[The wiki](https://github.com/banquii/commtech-reader-1999/wiki):** the technical details, with exact numbers.

## Known limits

- The Flipper's tiny speaker limits the sound. For headphones or bigger speakers, export WAV files: they leave out the loudness and treble boost meant for the Flipper.
- Every chip I own plays, but I don't own all of them. If yours doesn't, please [open an issue](https://github.com/banquii/commtech-reader-1999/issues).
- I have confirmed emulation on an original reader with multiple characters.
- The app shows a character's name for five chips so far. Others work too, just without a name.

## Credits and licenses

By **banquii**, with help from Claudia (Claude Code) and Chat (Codex). [CREDITS.md](CREDITS.md) lists everyone and everything this builds on. Changes between versions are in [CHANGELOG.md](CHANGELOG.md).

The code is under [GPL-3.0](LICENSE). The writing and pictures, PodDash included, are under [CC BY 4.0](LICENSE-docs).

An unofficial fan project. Not affiliated with or endorsed by Hasbro, Lucasfilm, Disney, Texas Instruments, Flipper Devices or Momentum. Names are used only to say what the app works with. No character audio or chip contents are included: you need your own chips.
