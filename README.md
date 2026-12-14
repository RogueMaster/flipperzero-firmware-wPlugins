# Filter Scout

Hold a Flipper Zero to an intercom reader while it emulates a key, and Filter Scout shows which
anti-clone filters the reader runs on that key - then which blank tags get past the ones it found.

Two reader families:

- **Vizit**: readers of Vizit keys (MIFARE Ultralight EV1);
- **Iron Logic**: MIFARE Classic readers.

**Scan reader** emulates a key that ships with the app. **Advanced scan** emulates a dump of your
own, and its tag type picks the family: Ultralight for Vizit, Classic for Iron Logic.

**Test tag** works the other way round: pick Vizit or Iron Logic, hold a tag to the Flipper's
back, and the app runs that reader's filters on it the way the reader does, then shows which ones
catch it (see [Test tag](#test-tag)).

| Start | Scanning a reader |
|:---:|:---:|
| ![Start screen: Scan reader, Advanced scan and Test tag](screenshots/start.png) | ![Scan screen: an Iron Logic reader with only MF3 on is done: MF3 filled, EMU and Gen1 not seen, OTP1 and OTP2 unknown in dotted frames; Left scans again, OK opens the results](screenshots/scan.png) |
| **What it checks** | **One check in detail (OK)** |
| ![Results, scrolled down: OTP 1 and OTP 2 unknown, MF3 seen once, in 5 polls, 2 of them full; Left scans again, Right opens the tags](screenshots/results.png) | ![OTP 2: seen once in 9 polls, then how the reader times the card's nonce](screenshots/otp2.png) |
| **Tags that fit (Right)** | **A tag in detail (OK)** |
| ![Tags: Zero, MF-3.2, MF-4 and more below; the footer lists the checks OTP1?, OTP2? and MF3](screenshots/tags.png) | ![Zero (Gen1): fails Gen1, not run here; passes EMU, OTP1, OTP2 and MF3](screenshots/tag.png) |
| **Testing a tag on Iron Logic** | **Its results (OK)** |
| ![Test tag done on an MF-3 (CUID): only the MF3 chip is filled (UID hidden)](screenshots/test.png) | ![Test tag results: OTP 1 passes, OTP 2 passes at +7, MF3 caught; footer Caught: MF3 (UID hidden)](screenshots/test_results.png) |
| **Testing a tag on Vizit** | **Its results (OK)** |
| ![Vizit Test tag done on a ULtra with a Vizit key, UID 346FB8B93823C8: only the OTP chip is filled](screenshots/test_vizit.png) | ![Vizit Test tag results: Gen1 backdoor and Version check pass, OTP write test caught; footer Caught: OTP](screenshots/test_vizit_results.png) |

## What it detects

### Vizit (Ultralight dumps)

| Filter | What the reader does | Fails it |
|---|---|---|
| **Gen1 backdoor** | After a `HALT` sends `40` in 7 bits, the wake-up of the Gen1 backdoor, and waits for an answer. A genuine tag never answers | UL-0116 and UL-0416, the first blanks, written through the backdoor |
| **Version check** | Asks for the tag's version (`GET_VERSION`, `60`) and compares the vendor byte of the answer with the first UID byte; the reader also takes `34` from a UID that starts with `04` (NXP). Vizit keys are `34` (Mikron) in both | A stock UL21 with a key's UID: it answers `04` (NXP) |
| **OTP write test** | Writes `00 00 00 00` to page 3 (OTP) and reads it back. A genuine EV1 never clears OTP bits: it ORs the write in, or sends a NAK once page 3 is locked; if the page changed, the reader writes the old value back and rejects the tag | ULtra, whose OTP page is rewritable |

### Iron Logic (Classic dumps)

MF3's `RATS` comes first, right after the first SAK, and the reader selects the card again. The
next three come right after the select, in this order, before the reader's first `AUTH`. After
any answer to the Emulator or Gen1 probe the reader never authenticates. OTP 2 shows at the end of
the reader's pass.

| Filter | What the reader does | Fails it |
|---|---|---|
| **Emulator** (EMU) | Sends `50` in 7 bits to the selected card: the first byte of `HALT`, cut short. A genuine card ignores a frame that short | An emulator that NAKs what it does not know, like Flipper's Classic emulation before Unleashed unlshd-096 |
| **Gen1** | Sends `40` in 7 bits, the wake-up of the Gen1 backdoor | A Gen1 magic tag like Zero (Gen1), which ACKs it |
| **OTP 1** (OTP1) | Sends `REQA` to the selected card, then one RF pause with no frame around it, then a `SELECT` with no anticollision before it. The pause puts a genuine card back to idle, so it ignores the `SELECT`. Iron Logic aims this filter at OTP (FUID) blanks, whose UID is written once | OTP (FUID) and MF-8 (CUID): they miss the pause and answer the `SELECT`, so the reader fakes its `AUTH` and never accepts them |
| **OTP 2** (OTP2) | Times the card's nonce (`nT`) after its first `AUTH`: one in the earliest slot ISO 14443-A allows (+0), or sooner, fails. The reader still reads the card, then authenticates to sector 2, writes a new value to block 8 and rejects the card. It never touches sector 2 on a card it accepts | OTP 2.0, which answers at +0. MF-3.2 (CUID static nonce) answers 6 slots later and passes |
| **MF3** | Sends `RATS` (`E0 80`) right after the first SAK, then selects the card again. Later it times the card's answers: it rejects a card whose `nT` comes 6 slots after +0 and whose `READ` data comes in slot +1, if the card also NAKed the `RATS`. Only to cards whose SAK is `08` | MF-3 (CUID), and some OTP (FUID) batches. The others differ in at least one sign: a silent `RATS` passes |

The pause itself never reaches the emulation, it only delays the `SELECT`. The app times the
`SELECT` from the end of the Flipper's `ATQA` reply to the `REQA`: it ends 1,124 µs later with
the pause and 1,067 µs later without it, and the app counts OTP 1 from 1,096 µs. Those timings
come from one reader, which sends the `REQA` and the `SELECT` whether OTP 1 is on or not.
Without the pause they check nothing the app knows of, so the `REQA` shows under **Other
commands** as `26(7)`. Anything else right after the `REQA` leaves OTP 1 at `?` until an OTP 1
shows.

The app counts MF3 at a `RATS` to the selected card. In every trace so far, MF3 sends it only to
cards whose SAK is `08`, so with a dump of another SAK, MF3 can't show and stays `?`; Test tag
shows MF3 as `?` for such a tag too. The reader's SmartMX option also sends a `RATS`, only to
cards whose SAK is `28`, at the end of its pass: that one goes to Other commands.

The firmware's own emulation can't answer at +0: its `nT` comes 8 slots late at best. So for
Classic dumps the app runs its own emulation (from the firmware's, GPLv3). Right after each
select it takes the reader's next frame straight off the NFC chip's pins (the chip's transparent
mode, up to 4 ms with interrupts off) and answers an `AUTH` with `nT` at +0 itself. The reader
then tells: with OTP 2 it authenticates to sector 2 once its pass ends, and the app counts OTP 2
there. OTP 2 shows `no` only after a pass in which every `AUTH` went through on the dump's keys,
each answered at +0, ended by the reader's presence checks (two selects in a row with nothing
after them). Anything less, a lost frame too, leaves it at `?`.

**Scan reader** can't settle OTP 2: Iron Logic keys are set per card, the built-in dump has none
of them, so no `AUTH` goes through. Use **Advanced scan** with your card's dump.

Anything else the reader sends the emulated tag outside the usual flow (read, password and
version for Vizit; select, `HALT` and `AUTH` for Iron Logic) is listed under **Other commands**,
which is where a filter this app does not know yet would show up. Results lists that row even at
0 (the last row, scroll down), so "nothing else" is visible rather than assumed. When it is not 0,
the Tags footer ends in a lone `?`: the list covers only the filters the app knows. Five checks
with two `?` or more leave it no room, so Results alone shows it then.

Vizit's Gen1 probe goes to a halted tag and Iron Logic's OTP 1 `SELECT` to an idle one. The
emulation answers neither, so only firmware that traces unanswered frames (API 88.33) shows them.
On older firmware the app still runs: those filters show `?` instead of `no`, the `26(7)` does
not show either, and the others work as before.

A filter at `?` may have run unseen, so **Tags** counts it: a blank that fails it is not listed,
and the footer, which lists the checks counted, marks it, as in `EMU Gen1 OTP1? OTP2? MF3`. Iron
Logic's Gen1 goes to the selected card and shows on any firmware the app runs on.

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
"Which tag?" page show the full one. ✅ passes, ❌ fails, ❓ unknown:

| Tag | Emulator | Gen1 | OTP 1 | OTP 2 | MF3 |
|---|---|---|---|---|---|
| Zero (Gen1) | ✅ | ❌ | ✅ | ✅ | ✅ |
| OTP (FUID) | ✅ | ✅ | ❌ | ✅ | ❓ |
| MF-8 (CUID) | ✅ | ✅ | ❌ | ✅ | ✅ |
| OTP 2.0 | ✅ | ✅ | ✅ | ❌ | ✅ |
| MF-3 (CUID) | ✅ | ✅ | ✅ | ✅ | ❌ |
| MF-3.2 (CUID static nonce) | ✅ | ✅ | ✅ | ✅ | ✅ |
| MF-4 | ✅ | ✅ | ✅ | ✅ | ✅ |
| Gen4 | ✅ | ✅ | ✅ | ✅ | ✅ |

The MF3 column comes from Proxmark3 timings of 14 tags against a reader, and from tapping the
tags on it. Some OTP (FUID) batches fail MF3 and some pass: Tags marks it with `*` and counts it
as a pass. OK on a tag opens its page: its full name, what its `*` means, then the filters it
fails and passes, or `Passes every filter`. Tags lists a tag that fails a filter only when the
reader skips that filter, so its page says `Fails: OTP1 (not run here)`.

## How to use

1. Open **Filter Scout** and pick **Scan reader**, then **Vizit** or **Iron Logic**. For a key
   of your own, pick **Advanced scan** and its `.nfc` dump instead, saved with the NFC app so it
   holds the right password or keys.
2. Hold the Flipper to the reader. The chips at the bottom fill as the reader runs each filter.
3. Wait for **DONE**: the scan stops by itself once the reader is done (a second full check, the
   end of an Iron Logic reader's pass, a second rejection of the dump, or a second of quiet after
   the first), shows a check mark and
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

## Test tag

Test tag plays the reader: the Flipper polls the tag on its back and sends what a Vizit or an Iron
Logic reader sends for each filter. Each filter runs 3 times, on a fresh field each time, except
two: Vizit's OTP runs once, and Iron Logic's OTP 2 times the nonce over many fields.

**Vizit**, for Ultralight keys:

| Filter | What the app sends | Caught when the tag |
|---|---|---|
| **Gen1 backdoor** | select, `HALT`, then `40` in 7 bits | answers, e.g. a Gen1 tag's ACK |
| **Version check** | select, then `GET_VERSION` | answers with a vendor byte its UID doesn't allow, or with no version |
| **OTP write test** | select, `READ` page 3, `WRITE` `00 00 00 00` to it, then select and `READ` it again on a fresh field | lets page 3 change |

The reader takes a vendor byte that matches the UID's first byte, and also `34` from a UID that
starts with `04`. The app checks the tag's UID as it is now. A copy carries the key's UID, which
starts with `34`: a blank with an `04` UID that answers `04` passes as it is, but fails once the
key's UID is on it, and the VER page says so. Looks like judges the tag the same way, so a stock
UL21 can look like a ULtra until the key's UID is on it.

The OTP write test writes to the tag, as the reader does. A genuine key refuses the write.
Writing zeros can't change a page 3 of `00 00 00 00`, so such a tag shows `?`: write a key to it
first. A page 3 that kept its value after a write the tag didn't act on (no answer, or a NAK
other than 0 and 4) shows `?` too. When page 3 changed, or may have, the app writes the old value
back and reads it again until it matches, for up to about 5 seconds in case the tag was moved;
Back waits for it, and the screen keeps moving meanwhile. If that fails, a dialog, the Results
footer and the OTP page say **Page 3 NOT restored**: the dialog with the tag's UID and the old
value, and only OK closes it; the page with the old value. Write it back. Nothing else is ever
written.

![OTP page on a ULtra: the write got an ACK and page 3 went from 34 BD AB D7 to 00 00 00 00, so it is caught; the app wrote 34 BD AB D7 back](screenshots/test_vizit_otp.png)

**Iron Logic**, for MIFARE Classic keys. The app never writes to the tag and never completes an
authentication: it sends `AUTH`, `RATS` and `READ` only to see how the tag answers, then turns
the field off.

| Filter | What the app sends | Caught when the tag |
|---|---|---|
| **Emulator** | select, then `50` in 7 bits | answers, e.g. with a NAK |
| **Gen1** | select, then `50` and `40` in 7 bits | answers the `40`, e.g. a Gen1 tag's ACK |
| **OTP 1** | the reader's flow: select, `50` and `40` in 7 bits, `REQA`, one RF pause, a `SELECT` with no anticollision, then `REQA` and `SELECT` again | doesn't answer the `REQA`, answers the `SELECT` after the pause, or doesn't send a valid SAK to the next poll |
| **OTP 2** | select, then `AUTH` | sends its nonce before slot +1, even once |
| **MF3** | select, then `RATS`, 3 times; select, then `READ` of block 4 with no `AUTH` | sends its nonce within a slot of +6 (mask steps 26 to 31), NAKs that `READ` with `4` in slot +1, and NAKs the `RATS` |

1. Pick **Test tag** on the start screen, then the reader: **Vizit** or **Iron Logic**.
2. Hold the tag to the Flipper's back. Once it finds the tag, the UID goes to the top right and
   the chips settle one by one: filled for a filter that caught the tag in any run, empty for one
   it passed, `?` while unknown (Iron Logic's five chips have no room for it: a dotted frame).
   The test takes a few seconds; keep the tag still.
3. At **DONE**, **OK** opens the results: a row per filter, then **Looks like**, the tags this
   app knows that pass and fail the same filters. OK on a row opens what the tag answered, then
   what the app sent. **Left** tests again.

A filter shows `1/3` (or `2/3`, `1/2`) with a cross when the tag failed only some of the runs that
counted: the reader may let it in only sometimes. A run counts only when the app selected the tag
first and the NFC chip never failed, and a filter needs 2 such runs (the OTP write test needs its
one run, and shows `?` in the cases above): with fewer it shows `?`.

**OTP 2** times the tag's nonce. After each `AUTH` the app keeps its receiver deaf a little
longer, 64 carrier cycles (half a slot) a step, until the nonce comes out cut: the last step that
still hears it whole dates it, by the majority of a few fields. Then it listens from slot +1 on,
20 times: the nonce must come whole every time. An OTP 2.0's nonce jitters: it usually comes
before +1, but not always, and the reader marks a tag the first time it sees an early one. A tag
that leaves mid-test, or sends no nonce, shows `?`.

![OTP 2 page: nT in slot +0, so it is caught; the last mask steps heard, nT 15 and SAK 15](screenshots/test_otp2.png)

The OTP 2 page also shows the SAK's slot, which ISO 14443-A sets at +0 for every tag, as a
check of the timing.

Under OTP 1, **Pause alone** sends `REQA`, the pause and the `SELECT` on a fresh field, with no
select, `50` or `40` before them. A tag that passes OTP 1 but answers there keys on what comes
before the pause, likely the `50`, as the Chameleon Ultra's fix does. It doesn't change the
result.

**MF3** needs no key. The reader times the `READ` data after its `AUTH`; the app sends `READ`
with no `AUTH` and times the NAK the same way as OTP 2's nonce: every tag timed on a Proxmark3
NAKs in the slot of its `READ` data. An emulator set to send its `READ` data late is not caught,
as its NAK still comes at +0. The nonce comes from OTP 2's sweep, which can read the same tag a
slot apart from one start of the app to the next, so a slot either side of +6 counts: mask
steps 26 to 31, as the nonce is heard up to a step later in its slot than a NAK. OTP 2's row
reads those steps as +5 to +8, and the clones as +6 or +7. The MF3 page shows the last mask step
that heard each answer, two steps a slot.

A NAK is only 4 bits, with no parity: a mask past its start leaves nothing to hear, just as a
dropped NAK does. So a NAK heard is proof and silence is not: a step is cut only when three runs
hear no NAK, a masked NAK counts only with the code heard with no mask (a mask over its first bit
shifts the rest, so MF-3.2's 5 comes as 2, a cut), the tag must still NAK with no mask after the
sweep, and "no NAK" needs all 8 runs with no mask, none lost and none with a NAK. One NAK to `RATS`
is enough, as the reader judges each poll's `RATS` on its own. With no mask, a reply too broken to
read never counts.

![MF3 page on an MF-3 (CUID): all three signs match, so it is caught; nT at step 29, as the clones (26-31)](screenshots/test_mf3.png)

## When there is no advice

"No filter found" only means "the reader has none" when the reader finished with the key. The
app counts a poll as a **full check** (Results: `Polls: N (M full)`) when:

- Vizit: the reader's password was accepted and the poll then ended: the reader sent `HALT`, or
  the tag refused a command with a NAK, which puts it to sleep for the rest of the poll (the OTP
  write test ends that way);
- Iron Logic: the reader sent its first `AUTH`, as every filter but OTP 2 comes before it.
  Everything after the card's nonce is encrypted: the app reads only frame lengths, to tell
  whether each `AUTH` went through on the dump's keys (OTP 2 needs a pass where all did).

Results shows `?` instead of `no` for anything not seen, and Tags shows a reason instead of a
list, when:

| Shown | Why |
|---|---|
| No reader seen | Nothing polled the Flipper |
| Dump password rejected | The reader sent a password the dump does not have, and stopped there |
| Dump fails version check | The dump's version answer has a vendor byte its UID doesn't allow (see Version check), so the reader stopped before its next check |
| Reader did not finish | No full check: the Flipper was taken away mid-check, or the reader never got that far |
| Missed N frames | Frames were lost while a filter was still unseen, and one of them could have been its check |

## How it works

For Ultralight dumps the emulation is the firmware's own (`nfc_listener`), unchanged; for Classic
dumps it is the app's own, on the firmware's ISO 14443-3A listener (see Iron Logic above). The
app watches the frames through the NFC trace callback and matches them against the filters'
probes. Matching happens on the app thread; the NFC thread only copies each frame (at most 12
bytes) into a fixed 128-entry queue without waiting, except right after a Classic select, when it
takes the next frame itself. Nothing is allocated per frame, so memory use stays flat however long
a reader talks, and a full queue, or a frame taken off the pins that makes no sense, counts as a
lost frame and says so instead of hiding a check. The app checks
the free heap before it starts emulating and refuses with a message rather than running out.

Test tag drives the NFC chip itself, one frame at a time on the NFC HAL, from a thread of its own:
the firmware's poller leaves no way to act between two frames. The chip builds every frame, so it
can't send a pause on its own: for OTP 1's pause the app switches it to transparent mode, where
the SPI MOSI line drives its modulator, and holds MOSI high for one Miller pause (2.36 us) with
interrupts off. For OTP 2 it sets the chip's mask receive timer, which keeps the receiver deaf
for a set time after each frame it sends.

## Requirements

Unleashed firmware with API 88.32 or newer: the NFC trace callback the app relies on arrived
there. Vizit's Gen1 backdoor check and Iron Logic's OTP 1 need API 88.33, the first to trace
frames to a halted or idle tag.

Every such firmware has the Classic emulation fix Iron Logic readers need (Unleashed PR #1254):
before it, the emulation answered the emulator filter's `50` with a NAK, so the reader stopped
there.

## Building

```
ufbt
```

The filter rules and Test tag's scores are plain C and have host tests, run on a PC from the
repository root:

```
clang -std=c11 -Wall -Wextra -Werror -fstrict-flex-arrays=3 -fsanitize=array-bounds \
    -fsanitize-trap=array-bounds -I. test/test_rules.c scout_rules.c scout_kb.c -o test_rules
./test_rules
clang -std=c11 -Wall -Wextra -Werror -fstrict-flex-arrays=3 -fsanitize=array-bounds \
    -fsanitize-trap=array-bounds -I. test/test_tag.c scout_tag.c scout_rules.c scout_kb.c \
    -o test_tag
./test_tag
```

test_rules' Vizit frames are byte-for-byte copies of Proxmark3 sniffs of a Vizit reader; its Iron
Logic ones are made up, in the order an Iron Logic reader (firmware 7.28) sends them, with OTP
timings from a Flipper's trace. test_tag's runs are made up.
