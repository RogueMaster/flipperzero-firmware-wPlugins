# Flashcards

Study with spaced repetition on the [Flipper Zero](https://flipperzero.one), without your phone. The app imports your Anki decks, including your progress.

- **App:** in [`flashcards/`](flashcards), written in C. English and German.
- **Converter:** a web page that turns Anki packages (`.apkg`) into decks for the app: **https://abehs.github.io/flashcards/**
  It runs entirely in your browser. No card leaves your device, and it works offline after the first visit.

<!--donate-->
<!--/donate-->

## Getting started

1. Install Flashcards from the Flipper Apps Catalog, or copy `flashcards.fap` to `apps/Tools` on the SD card.
2. Export a deck from Anki or AnkiDroid as `.apkg`. Include scheduling information if you want to keep your progress. Media is not needed.
3. Open the converter, choose the file and save the deck. You get a `.txt` file.
4. Copy the `.txt` to `apps_data/flashcards` on the SD card, using the file manager in the Flipper app or in qFlipper.

You do not need Anki at all: any `.txt`, `.tsv` or `.csv` file with one card per line (question, tab, answer) works.

| Button | Question | Answer |
|---|---|---|
| OK | show the answer | confirm the grade ("Good" is preselected) |
| Left / Right | Left: undo the last answer | choose Again, Hard, Good or Easy |
| Hold Left / Right | | jump to Again / Easy |
| Up / Down | scroll | scroll |
| Back | overview | overview |

## Limits

- Progress comes over from Anki, but not back. Study each deck on one device.
- The app uses its own simple scheduler with growing intervals. They differ from Anki's.
- No pictures or sound. Cards whose question has no text are left out.
- Up to 200 decks and 4096 cards per deck, less if memory is short. The converter splits decks with more than 2000 cards.
- Joined and combining scripts such as Arabic, Hindi and Thai are not displayed correctly. Japanese, Chinese, Korean, Cyrillic and Greek work through the converter.

## Building

    pip install ufbt segno pillow
    python3 bauen.py          # web page in docs/, QR code, links
    cd flashcards && ufbt        # app in flashcards/dist/flashcards.fap

The tests run the app in a small simulator on your computer. They need `gcc`, `node`, `zstd` and the Flipper SDK that `ufbt` downloads:

    tests/run.sh
    python3 tests/test_robust.py
    python3 tests/make_apkg.py .tools/apkg
    node tests/test_konverter.js .tools/apkg .tools/ausgabe
    node tests/test_dateien.js .tools/apkg

Code comments are in German. There is also a [German manual](ANLEITUNG.md).

## License

[GPL-3.0](LICENSE). This project is not affiliated with Anki or Flipper Devices.
