# Changelog

## 1.0

- Run the anti-clone checks of the IronLogic CP-Z-2 (mod. MF-I) reader, firmware 7.28, from the
  Flipper, as `il_checks.py` runs them from a Proxmark3: check 1 (`50(7)` and `40(7)` after the
  select), check 2 (a lone pause after the ATQA, then SELECT CL1 with no anticollision), recovery
  (REQA and SELECT again), and the pause-only probe for information
- Send the lone pause through the ST25R3916's transparent mode, where MOSI drives the modulator.
  The chip's framing engine cannot send a pause with no frame around it, and transparent mode is
  entered and left without disturbing a selected card: a control run with no pulse still gets its
  SAK
- Drive every frame on the NFC HAL one at a time, the way the firmware's poller does but with a
  bounded wait, and clear the HAL's events before each send. A frame-wait flag left over from the
  previous exchange would otherwise read as silence, and silence is what an original card gives
- Run the reader's sequence 5 times and the pause-only probe 3 times, each on a fresh field, and
  score every check out of the runs that count. A run where the card was not selected, or where
  the NFC chip stopped answering, does not count, so a chip timeout can never pass for a silent
  card
- Give a verdict in `il_checks.py`'s order (check 1, check 2, recovery), and say when a check
  passed in only some runs ("Mixed") or when fewer than 5 runs counted, rather than turning a
  partial result into a confident one
- Show why a check failed: the replies from the first run that failed it
- Keep the frames in RAM and log them only once the field is off, so logging never stretches the
  ATQA-to-SELECT gap. Per-frame lines go out at debug level: at info, the blocking serial writes
  would add an estimated third of a second to every test
- Let the pause width be set from the start screen, so you can find how wide a pause a card
  notices
