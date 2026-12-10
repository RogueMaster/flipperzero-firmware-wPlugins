# Filter Scout

Hold a Flipper Zero to an intercom reader while it emulates a key, and Filter Scout shows which
anti-clone filters the reader runs on that key - then which blank tags get past all of them.

It is built for **Vizit RF 3.1** keys (MIFARE Ultralight EV1) and the Vizit readers that check
them.

| Scanning a reader | What it checks |
|:---:|:---:|
| ![Scan screen: the reader is talking, all three checks seen](screenshots/scan.png) | ![Results: Gen1 backdoor, version check and OTP write test x31 each in 124 polls](screenshots/results.png) |
| **Tags that pass (Right)** | **One check in detail (OK)** |
| ![Tags: UL-5 is the only tag that passes all three checks](screenshots/tags.png) | ![Version check: what this reader did and whether the dump passes](screenshots/version_check.png) |

## What it detects

| Filter | What the reader does | Fails it |
|---|---|---|
| **Gen1 backdoor** | After a `HALT` sends `40` in 7 bits, the wake-up of the Gen1 backdoor, and waits for an answer. A genuine tag never answers | UL-0116 and UL-0416, the first blanks, written through the backdoor |
| **Version check** | Asks for the tag's version (`GET_VERSION`, `60`) and compares the vendor byte of the answer with the first UID byte. Vizit RF 3.1 keys are `34` (Micron) in both | A stock UL21, which answers `04` (NXP) |
| **OTP write test** | Writes `00 00 00 00` to page 3 (OTP) and reads it back. A real EV1 refuses the write; if the page changed, the reader writes the old value back and rejects the tag | ULtra, whose OTP page is rewritable |

Anything else the reader sends the emulated tag outside the usual read, password and version flow
is listed under **Other commands**, which is where a filter this app does not know yet would show
up. Results lists that row even at 0 (the last row, scroll down), so "nothing else" is visible
rather than assumed. When it is
not 0, the Tags footer ends in `+?`: the list covers only the filters the app knows.

The Gen1 probe goes to a halted tag, which the emulation does not answer, so only firmware that
traces unanswered frames (API 88.33) shows it. On older firmware the app still runs: Gen1 shows
`?` instead of `no`, and the other filters work as before.

## Which tag

The **Tags** page lists every tag that passes the filters the reader ran, the plainest first:

| Tag | Passes |
|---|---|
| UL21 (China) | Gen1 backdoor |
| ULtra (RU) | Gen1 backdoor and version check |
| UL-5 | all three |

None of them answers the Gen1 backdoor: each later filter was added against blanks that already
got past it.

## How to use

1. Save the key with the NFC app first, so its dump (`.nfc`) holds the right password.
2. Open **Filter Scout** and pick **Scan reader**, then the dump.
3. Hold the Flipper to the reader. The chips at the bottom light up as the reader runs each
   check; give it a few polls.
4. Press **OK** (or Back) to see the results, then **Right** for the tags that fit. OK on a
   result opens what this reader did, then the article on that filter.

Some readers sleep until something new lands on them: if the scan stays on WAITING, lift the
Flipper and put it back.

The dump file is only read: the emulation works on a copy, so a reader writing to the tag never
changes it.

The **Filter guide** on the start screen has the same articles without scanning, one folder per
reader family (Vizit for now).

## When there is no advice

"No filter found" only means "the reader has none" when the reader finished with the key. The
app counts a poll as a **full check** (Results: `Polls: N (M full)`) when the reader's password
was accepted and the poll then ended: the reader sent `HALT`, or the tag refused a command with
a NAK, which puts it to sleep for the rest of the poll (the OTP write test ends that way). Results
shows `?` instead of `no` for anything not seen, and Tags shows a reason instead of a list, when:

| Shown | Why |
|---|---|
| No reader seen | Nothing polled the Flipper |
| Dump password rejected | The reader sent a password the dump does not have, and stopped there |
| Dump fails version check | The dump answers a different version than its UID implies, so the reader stopped before its next check |
| Reader did not finish | No poll ended after the password: the Flipper was taken away mid-check, or the reader never got that far |
| Missed N frames | Frames were lost while a filter was still unseen, and one of them could have been its check |

## How it works

The emulation is the firmware's own (`nfc_listener`), unchanged: the app only watches the frames
through the NFC trace callback and matches them against the filters' probes. Matching happens on
the app thread; the NFC thread only copies each frame (at most 12 bytes) into a fixed 128-entry
queue without waiting. Nothing is allocated per frame, so memory use stays flat however long a
reader talks, and a full queue drops frames and says so instead of hiding a check. The app checks
the free heap before it starts emulating and refuses with a message rather than running out.

## Requirements

Unleashed firmware with API 88.32 or newer: the NFC trace callback the app relies on arrived
there. The Gen1 backdoor check needs API 88.33, the first to trace frames sent to a halted tag.

## Building

```
ufbt
```

The filter rules are plain C and have host tests, run on a PC from the repository root:

```
clang -std=c11 -Wall -Wextra -Werror -fstrict-flex-arrays=3 -fsanitize=array-bounds \
    -fsanitize-trap=array-bounds -I. test/test_rules.c scout_rules.c scout_kb.c -o test_rules
./test_rules
```

The test frames are byte-for-byte copies of Proxmark3 sniffs of a Vizit RD-5F reader.
