# Changelog

## 1.4

- Crash fix: v1.3 could crash in the quiz with "MPU fault, possibly
  stack overflow." The adaptive quiz layout kept four wrapped-text
  buffers (~1.5 KB) as local variables in the draw callback, which
  runs on the GUI service thread with a small stack that the app's
  own stack_size does not cover. All large buffers now live in
  heap-allocated app state (or static storage where provably safe),
  and several smaller buffers were shrunk. No behavior, features,
  or card text changed; saved progress still loads.

## 1.3

- Practice Test mode: a full 60-question test modeled on the real FAA
  Part 107 knowledge test. Questions are drawn without repeats across
  topics weighted roughly like the FAA ACS areas (Regulations 18,
  Airspace 12, Weather 9, Loading & Performance 6, Operations 15),
  70% to pass, elapsed timer shown, per-area score breakdown at the
  end, best score saved, missed questions sent to Review Missed.
  Uses the whole deck at every difficulty, like the real exam.
- Deck grew from 114 to 206 cards with original scenario-style
  practice questions written in the format of the real test and
  verified against 14 CFR Part 107 / FAA guidance. (The FAA does
  not publish its actual test questions; none are reproduced.)
- Readability pass: card and quiz text now uses the big bold
  FontPrimary whenever it fits, with a roomier FontSecondary layout
  as fallback for long text. Slimmer headers, full-width quiz
  choices with A/B/C letter badges, cleaner selection highlight,
  larger feedback labels. Menu gained the Practice Test row.
- Progress file extended with the practice-test best score (old
  saves still load).

## 1.2

- Quiz mode: 10 multiple-choice questions drawn shuffled from the deck,
  respecting the difficulty filter. Each question shows the real answer
  plus two plausible distractors (same topic, similar length, near-
  duplicate answers excluded so no choice is defensible-but-marked-wrong),
  with the correct position shuffled every time.
- Score and streak tracking, Correct!/Wrong feedback flash, right answer
  always shown after answering, end screen with percent and PASS/FAIL
  at the real 70% mark, best score saved to the SD card, and wrong
  answers added to Review Missed.
- Menu gained the Quiz row; progress file extended (old saves still load).
- No card text changed.

## 1.1

- Visual polish pass: animated quadcopter splash screen (spinning
  propellers, hovering bob, drifting clouds, blinking prompt;
  OK skips, auto-continues after a few seconds).
- Menu: title bar, mini drone, rounded selection highlight,
  difficulty dots and missed-count badge.
- Card screen: progress bar, rounded card frame with Q/A badge,
  black ANSWER header, flip wipe animation, and Know/Miss
  check/X feedback flashes.
- No card text or study behavior changed.

## 1.0

- Initial release.
- 114 verified Part 107 flashcards across 15 topics, expanded from the
  original 40-card JavaScript script.
- Difficulty levels (Easy / Medium / Hard) with deck filter.
- Shuffle mode.
- Self-grading (Know / Miss) with Review Missed deck.
- Progress saved to SD card.
