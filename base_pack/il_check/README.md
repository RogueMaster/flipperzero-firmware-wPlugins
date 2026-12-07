# IL Check

A Flipper Zero app that runs the anti-clone checks of the IronLogic CP-Z-2 (mod. MF-I) reader,
firmware 7.28, against a MIFARE Classic card, and predicts whether that reader would accept it.
Read-only: nothing is ever written to the card.

It is a port of the Proxmark3 script
[`il_checks.py`](https://github.com/mishamyte/proxmark3/blob/hf14a-raw-pause/client/pyscripts/il_checks.py),
which needs a patched Proxmark3 firmware. Here the Flipper plays the reader itself.

## What the reader checks

The reader runs two checks before it authenticates, and a card has to pass both.

- **Check 1.** Right after the select, it sends two 7-bit frames: `50(7)` and `40(7)`. An original
  card stays silent. Any reply - a NACK, or the ACK a Gen1a magic card gives to `40(7)` - and the
  reader never authenticates.
- **Check 2.** REQA -> ATQA, then a lone RF pause (one Miller pause, about 2.4 us, with no frame
  around it), then a SELECT `93 70` + CL1 with no anticollision before it. The pause puts an
  original card back to idle, so it ignores the SELECT. A card that answers with a SAK did not
  see the pause: the reader carries on, but fakes AUTH 0, so the card can never authenticate.

The reader then polls again, so the app also checks **recovery**: REQA -> ATQA and SELECT -> SAK
must work after check 2. A card that went silent on check 2 and stays silent gets the reader
nowhere either.

**Sees pause (info)** sends the same pause and SELECT on a fresh field, without `50(7)`/`40(7)`
first. Silent means the card really sees the pause, as originals do. A SAK means it does not, and
a card like that can still pass check 2 by keying on the `50(7)` probe instead, which is how the
Chameleon Ultra and ChameLab fix works. This line does not change the verdict.

## How to use it

1. Open **IL Check** from the NFC apps.
2. Hold the card to the back of the Flipper and press **OK**.
3. Keep the card still while the progress bar runs; the whole test takes under a second.

The app selects the card, runs the reader's full sequence 5 times, then the pause-only probe 3
times, each on a fresh field.

## Reading the result

The result screen shows the verdict, the UID, and one line per check with the number of runs that
passed out of the runs that counted. A run counts if the card was selected and the NFC chip never
failed. Next to a check that failed are the replies from the first run that failed it, such as
`50:-- 40:A(4)` (the Gen1a ACK) or `SAK 08`.

| Verdict | Meaning |
| --- | --- |
| Original-like | Passed every check in all 5 runs |
| Clone: check 1 | Answered `50(7)` or `40(7)` in every run |
| Clone: check 2 | Answered the SELECT after the pause in every run |
| Mixed: check 1 / Mixed: check 2 | Passed in some runs and failed in others. Try again with the card held still; the reader may accept it only sometimes |
| Recovery failed | Stayed silent on check 2, but did not answer the next poll either |
| Too few runs | Passed everything, but fewer than 5 runs counted. Try again |
| No select | The card was found, but no run managed to select it |
| NFC error | The NFC chip stopped answering. Try again |

Before a result, the start screen can say **No card found**, **NFC is busy** (another app holds
the NFC chip) or **NFC error, try again**.

## Tested cards

| Card | Verdict | Details |
| --- | --- | --- |
| Fudan | Original-like | check 1 5/5, check 2 5/5, recovery 5/5, sees pause 3/3 |
| MF-8 (two cards) | Clone: check 2 | check 1 5/5, check 2 0/5 (SAK `08` after the pause), sees pause 0/3 |

Both match what `il_checks.py` reports on a Proxmark3 for the same cards. Not tested yet: MF-3.2,
CUID, FUID, NXP EV1, and Flipper, ChameLab or Proxmark3 emulation.

## The pause width

Left and Right on the start screen set the pause width, 0.125 us (8 CPU cycles) a step, up to
20 us. The default, 2.36 us, is 32 carrier cycles: one Miller pause. The busy loop holds the field
off slightly longer than set; the app's cycle counter reads about 2.56 us for the default. Use it
to find how wide a pause a card notices.

## Logs

- `log` in the Flipper CLI: one line per run with every reply, then the scores and the verdict.
- `log debug`: every frame as well, timed, the way `il_checks.py` prints its trace.

## How it works

The Flipper's NFC chip, an ST25R3916, builds every frame itself, so it has no way to send a pause
on its own. For the pause, the app switches the chip into transparent mode, where the SPI MOSI
line drives its modulator directly. With interrupts off, the CPU holds MOSI high for the pause
width and drops it, and the next SPI transaction takes the chip out of transparent mode.

Everything else runs on the NFC HAL directly, one frame at a time, rather than through the
firmware's poller, which leaves no way to act between two frames. The frames are kept in RAM and
logged once the field is off: logging between the ATQA and the SELECT would stretch the gap the
reader keeps short. On the Flipper that gap is about 300 us; the real reader takes 370-750 us.

## Building

Run `ufbt` in this folder, or `ufbt launch` with the Flipper connected. The app calls NFC HAL and
ST25R3916 driver functions that the Unleashed SDK exports; other firmwares are untested.
