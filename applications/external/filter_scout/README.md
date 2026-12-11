# Filter Scout

Hold a Flipper Zero to an intercom reader while it emulates a key, and Filter Scout shows which
anti-clone filters the reader runs on that key - then which blank tags get past the ones it found.

Two reader families:

- **Vizit**: readers of Vizit keys (MIFARE Ultralight EV1);
- **Iron Logic**: MIFARE Classic readers.

**Scan reader** emulates a key that ships with the app. **Advanced scan** emulates a dump of your
own, and its tag type picks the family: Ultralight for Vizit, Classic for Iron Logic.

| Start | Scanning a reader |
|:---:|:---:|
| ![Start screen: Scan reader, Advanced scan and Filter guide](screenshots/start.png) | ![Scan screen: an Iron Logic reader is done, all three checks seen; Left scans again, OK opens the results](screenshots/scan.png) |
| **What it checks** | **One check in detail (OK)** |
| ![Results: Emulator, Gen1 and OTP1 seen once each in 5 polls, 3 of them full; Left scans again, Right opens the tags](screenshots/results.png) | ![OTP1: seen once in 5 polls, then what the reader does](screenshots/otp1.png) |
| **Tags that fit (Right)** | **A tag in detail (OK)** |
| ![Tags: OTP 2.0 and MF-3 with a star, then MF-3.2 and more below; the footer lists the checks EMU, Gen1, OTP1 and an unknown command](screenshots/tags.png) | ![MF-3 (CUID): may not pass the reader's OTP2 or MF3 filter, which the app can't detect yet](screenshots/tag.png) |

## What it detects

### Vizit (Ultralight dumps)

| Filter | What the reader does | Fails it |
|---|---|---|
| **Gen1 backdoor** | After a `HALT` sends `40` in 7 bits, the wake-up of the Gen1 backdoor, and waits for an answer. A genuine tag never answers | UL-0116 and UL-0416, the first blanks, written through the backdoor |
| **Version check** | Asks for the tag's version (`GET_VERSION`, `60`) and compares the vendor byte of the answer with the first UID byte. Vizit keys are `34` (Micron) in both | A stock UL21, which answers `04` (NXP) |
| **OTP write test** | Writes `00 00 00 00` to page 3 (OTP) and reads it back. A real EV1 refuses the write; if the page changed, the reader writes the old value back and rejects the tag | ULtra, whose OTP page is rewritable |

### Iron Logic (Classic dumps)

All three come right after the select, in this order, before the reader's first `AUTH`. After
any answer to the first two the reader never authenticates.

| Filter | What the reader does | Fails it |
|---|---|---|
| **Emulator** (EMU) | Sends `50` in 7 bits to the selected card: the first byte of `HALT`, cut short. A genuine card ignores a frame that short | An emulator that NAKs what it does not know, like Flipper's Classic emulation before Unleashed unlshd-096 |
| **Gen1** | Sends `40` in 7 bits, the wake-up of the Gen1 backdoor | A Gen1 magic tag like Zero (Gen1), which ACKs it |
| **OTP1** | Sends `REQA` to the selected card, then one RF pause with no frame around it, then a `SELECT` with no anticollision before it. The pause puts a genuine card back to idle, so it ignores the `SELECT`. Iron Logic aims this filter at OTP (FUID) blanks, whose UID is written once | OTP (FUID) and MF-8 (CUID): they miss the pause and answer the `SELECT`, so the reader fakes its `AUTH` and never accepts them |

The pause itself never reaches the emulation, it only delays the `SELECT`. The app times the
`SELECT` from the end of the Flipper's `ATQA` reply to the `REQA`: it ends 1,124 µs later with
the pause and 1,067 µs later without it, and the app counts OTP1 from 1,096 µs. Those times come
from one reader. Its config card can also set OTP2: the same `REQA` and `SELECT` with no pause.
What OTP2 checks is not known yet, so its `REQA` shows under **Other commands** as `26(7)`.
Anything else right after the `REQA` leaves OTP1 at `?` until an OTP1 shows.

Anything else the reader sends the emulated tag outside the usual flow (read, password and
version for Vizit; select, `HALT` and `AUTH` for Iron Logic) is listed under **Other commands**,
which is where a filter this app does not know yet would show up. Results lists that row even at
0 (the last row, scroll down), so "nothing else" is visible rather than assumed. When it is not 0,
the Tags footer ends in `+?`: the list covers only the filters the app knows.

Vizit's Gen1 probe goes to a halted tag and Iron Logic's OTP1 `SELECT` to an idle one. The
emulation answers neither, so only firmware that traces unanswered frames (API 88.33) shows them.
On older firmware the app still runs: those filters show `?` instead of `no`, OTP2's `26(7)` does
not show either, and the others work as before.

A filter at `?` may have run unseen, so **Tags** counts it: a blank that fails it is not listed,
and the footer marks it, as in `Checks: EMU+Gen1+OTP1?`. Iron Logic's Gen1 goes to the selected
card and shows on any firmware the app runs on.

## Which tag

The **Tags** page lists every tag that passes the filters the reader ran, the plainest first.

Vizit:

| Tag | Passes |
|---|---|
| UL21 (China) | Gen1 backdoor |
| ULtra (RU) | Gen1 backdoor and version check |
| UL-5 | all three |

None of them answers the Gen1 backdoor: each later filter was added against blanks that already
got past it.

Magic tags used to get past Iron Logic readers. Tags shows the short name; a tag's page and the
"Which tag?" page show the full one:

| Tag | Emulator | Gen1 | OTP1 | OTP2, MF3 |
|---|---|---|---|---|
| Zero (Gen1) | passes | fails | passes | ? |
| OTP (FUID) | passes | passes | fails | ? |
| MF-8 (CUID) | passes | passes | fails | ? |
| OTP 2.0 | passes | passes | passes | ? |
| MF-3 (CUID) | passes | passes | passes | ? |
| MF-3.2 (CUID static nonce) | passes | passes | passes | passes |
| MF-4 | passes | passes | passes | passes |
| Gen4 | passes | passes | passes | passes |

Iron Logic readers also have OTP2 and MF3 filters this app can't detect yet. Tags marks with `*`
a tag that may not work if the reader runs one of them. OK on a tag opens its page: its full
name, what its `*` means, then the filters it passes and fails. Tags lists a tag that fails a
filter only when the reader skips that filter, so its page says `Fails: OTP1 (not run here)`.

## How to use

1. Open **Filter Scout** and pick **Scan reader**, then **Vizit** or **Iron Logic**. For a key
   of your own, pick **Advanced scan** and its `.nfc` dump instead, saved with the NFC app so it
   holds the right password or keys.
2. Hold the Flipper to the reader. The chips at the bottom fill as the reader runs each filter.
3. Wait for **DONE**: the scan stops by itself once the reader is done (a second full check, a
   second rejection of the dump, or a second of quiet after the first), shows a check mark and
   vibrates twice. **OK** or Back stops it sooner. Back before the reader sent anything goes
   back to the menu instead of the results.
4. **OK** opens the results, then **Right** the tags that fit. OK on a result opens what this
   reader did, then the article on that filter; OK on a tag opens its page.
5. **Left**, on the scan or on the results, scans again with the same dump, counts cleared.

Some readers sleep until something new lands on them: if the scan stays on WAITING, lift the
Flipper and put it back.

The dump file is only read: the emulation works on a copy, so a reader writing to the tag never
changes it.

The **Filter guide** on the start screen has the same articles without scanning, one folder per
reader family.

## When there is no advice

"No filter found" only means "the reader has none" when the reader finished with the key. The
app counts a poll as a **full check** (Results: `Polls: N (M full)`) when:

- Vizit: the reader's password was accepted and the poll then ended: the reader sent `HALT`, or
  the tag refused a command with a NAK, which puts it to sleep for the rest of the poll (the OTP
  write test ends that way);
- Iron Logic: the reader sent its first `AUTH`, as all three filters come before it. Everything
  after the card's nonce is encrypted and not read.

Results shows `?` instead of `no` for anything not seen, and Tags shows a reason instead of a
list, when:

| Shown | Why |
|---|---|
| No reader seen | Nothing polled the Flipper |
| Dump password rejected | The reader sent a password the dump does not have, and stopped there |
| Dump fails version check | The dump answers a different version than its UID implies, so the reader stopped before its next check |
| Reader did not finish | No full check: the Flipper was taken away mid-check, or the reader never got that far |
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
there. Vizit's Gen1 backdoor check and Iron Logic's OTP1 need API 88.33, the first to trace
frames to a halted or idle tag.

Every such firmware has the Classic emulation fix Iron Logic readers need (Unleashed PR #1254):
before it, the emulation answered the emulator filter's `50` with a NAK, so the reader stopped
there.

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

The Vizit test frames are byte-for-byte copies of Proxmark3 sniffs of a Vizit reader; the Iron
Logic ones are made up, in the order its reader (on reader firmware 7.28) sends them, with OTP
timings from a Flipper's trace.
