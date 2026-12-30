# Changelog

## 1.5

- Quiz and Practice Test questions now use two full screens: the
  question alone first in the biggest font that fits (OK/Right to
  continue, Back quits the quiz), then the three answers alone,
  also as big as they fit (Up/Down + OK to lock in, Back re-reads
  the question with the selection kept). Question and answers
  crammed on one 128x64 screen was hard to read on hardware.
- Main menu text is bigger: FontPrimary rows stretched out, 4
  visible at a time, scrolling with Up/Down, with a scrollbar on
  the right edge. Difficulty value and missed-count badge stay
  readable at the bigger size.
- Correct/wrong animations: a celebrating drone loop-the-loop
  with sparkles and streak count for correct (~1 s), a drooping
  drone under a rain cloud for wrong (~1.4 s) with the correct
  answer written out big underneath. Any button skips the
  animation; OK moves to the next question (for wrong, only
  after the correct answer has been shown briefly).
- Vibration feedback on answers: two short pulses for correct,
  one steady buzz for wrong, through the notification service so
  the system vibration setting is respected.
- Full-text scrolling readability everywhere: flashcard question
  and answer sides stay in the big font and scroll with Up/Down
  when taller than the screen (scrollbar + more cue), never
  shrunk or cut off. Short Up/Down grades Know/Miss when the
  card fits one screen; holding Up/Down always grades. The quiz
  question page scrolls the same way, and the answers page is a
  scrolling list that always keeps the highlighted choice fully
  visible, so every word of every choice can be read in full.
- No card text, scoring, quotas, or distractor logic changed;
  saved progress still loads.
- Footer/status label fix (same 1.5, after hardware testing):
  the quiz question-page footer ("OK: answers >" next to
  "Score 0  Streak 0") overlapped on the real screen. Footer
  and status labels were compacted and measured against the
  real font glyph widths at worst-case values (Q 60/60, score
  60, streak 60, long timers) so no two labels can collide:
  question page, answers status bar, correct-animation
  footer, and the practice-test end screen (whose time line
  and "Missed -> Review" also ran off the screen edges).
- Flashcard screen footer fix (same 1.5, from catalog review):
  the Know/Miss hint overlapped the OK/Back hint at the bottom
  of the card screen - FontSecondary glyphs span 9 px but the
  two footer lines sat only 6 px apart. The card body now
  shows 3 lines instead of 4 (longer cards scroll one extra
  line) and the footer lines are spaced 9 px apart (y 54 and
  y 63), clear of the body text and of each other. No card
  text or behavior changed; saved progress still loads.
- Shortened fap_description in application.fam to a concise
  summary.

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
