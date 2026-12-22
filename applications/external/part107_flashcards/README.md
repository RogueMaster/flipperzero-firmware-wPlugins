# Part 107 Flashcards

Study for the FAA Part 107 Remote Pilot knowledge test on your Flipper Zero.

**206 flashcards** across 15 topics — Regulations, Airspace, Weather, Performance,
Emergency, CRM, Radio, Physiology, Decisions, Airports, Preflight, Night operations,
Operations Over People, Remote ID, and Waivers. Every card was verified against
14 CFR Part 107 and FAA guidance in December 2026.

## Features

- **Animated drone splash screen** — a quadcopter hovers with spinning
  propellers and drifting clouds when the app opens (OK skips it)
- **Polished screens** — title bars, progress bar, Q/A badge, card-flip
  wipe animation, and Know/Miss check/X feedback flashes
- **Difficulty levels** — every card is tagged Easy, Medium, or Hard; filter the deck
- **Quiz mode** — 10 multiple-choice questions with plausible same-topic
  wrong answers, shuffled answer position, score/streak tracking, and a
  PASS/FAIL verdict at the real 70% mark; wrong answers go to Review
  Missed and your best score is saved
- **Practice Test mode** — a full 60-question test modeled on the real
  FAA exam: questions drawn across topics weighted roughly like the FAA
  ACS areas, elapsed timer, PASS/FAIL at 70%, per-area score breakdown,
  best score saved, missed questions sent to Review Missed. Questions
  are original practice items in the style of the real test (the FAA
  does not publish its actual test questions), verified against
  14 CFR Part 107 and FAA guidance
- **Readable text** — card and quiz screens use the big bold font
  whenever the text fits, with a roomier small-font layout for long
  answers, so words stay large and clear on the 128x64 screen
- **Shuffle mode** — random card order for real test practice
- **Self-grading** — mark cards Know / Miss as you go
- **Review Missed** — a deck built from only the cards you missed
- **Progress saved** to the SD card, so missed cards survive restarts
- **v1.4 crash fix** — v1.3 could overflow the GUI thread stack in the
  quiz draw code; all large text buffers now live on the heap
- Screen only: no radio, NFC, RFID, infrared, sub-GHz, or GPIO access

## Controls

Splash: **OK** continue (or wait a few seconds), **Back** exit.

Menu: **Up/Down** choose, **Left/Right** change difficulty, **OK** start, **Back** exit.

Card: **Left** previous, **Right** next, **OK** flip question/answer,
**Up** = I know this, **Down** = I missed this, **Back** = menu.
Cards wrap around at both ends.

Quiz: **Up/Down** pick an answer, **OK** lock it in, **OK** again for the
next question, **Back** quit to menu. Quiz respects the difficulty filter.
Practice Test works the same with 60 questions and a timer, and always
uses the whole deck at every difficulty, like the real exam.
At the end: **OK** play again, **Back** menu.

## Building

```sh
python3 -m pip install --upgrade ufbt
ufbt
```

The built app lands in `dist/part107_flashcards.fap`. Copy it to
`SD Card/apps/Tools/` with qFlipper, or install from the Apps Catalog
once published.

## Study note

Verify every card against the FAA's current Part 107 materials before the
real exam. Rules can change. This app is a study aid, not legal advice.

## License

MIT — see [LICENSE](LICENSE).
