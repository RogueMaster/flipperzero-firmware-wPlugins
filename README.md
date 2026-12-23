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
| ![Start screen: Scan reader, Advanced scan, Test tag and Filter guide](screenshots/start.png) | ![Scan screen: an Iron Logic reader is done: Gen1, OTP1, OTP2 and MF3 filled, TP not seen; OK opens the results, Right scans again](screenshots/scan.png) |
| **What it checks** | **One check in detail (OK)** |
| ![Results: Gen1, OTP 1 and OTP 2 seen once each, more below, in 8 polls, 4 of them full; Right opens the 3 tags that fit](screenshots/results.png) | ![OTP 2: seen once in 8 polls, x1 at the top right, then how the reader times the tag's nonce](screenshots/otp2.png) |
| **Tags that fit (Right)** | **A tag in detail (OK)** |
| ![Tags: MF-3.2, MF-4 and Gen4; the footer lists the checks Gen1, OTP1, OTP2 and MF3](screenshots/tags.png) | ![MF-3.2 (CUID static nonce): passes every filter](screenshots/tag.png) |
| **Testing a tag on Iron Logic** | **Its results (OK)** |
| ![Test tag done on an OTP 2.0: only the OTP2 chip is filled (UID hidden)](screenshots/test.png) | ![Test tag results: Gen1 and OTP 1 pass, OTP 2 caught; footer Caught: OTP2 (UID hidden)](screenshots/test_results.png) |
| **Testing a tag on Vizit** | **Its results (OK)** |
| ![Vizit Test tag done on a ULtra with a Vizit key, UID 346FB8B93823C8: only the OTP chip is filled](screenshots/test_vizit.png) | ![Vizit Test tag results: Gen1 backdoor and Version check pass, OTP write test caught; footer Caught: OTP](screenshots/test_vizit_results.png) |

## What it detects

### Vizit (Ultralight dumps)

| Filter | What the reader does | Fails it |
|---|---|---|
| **Gen1 backdoor** | After a `HALT` sends `40` in 7 bits, the wake-up of the Gen1 backdoor, and waits for an answer. A genuine tag never answers | UL-0116 and UL-0416, the first blanks, written through the backdoor |
| **Version check** | Asks for the tag's version (`GET_VERSION`, `60`) and compares the vendor byte of the answer with the first UID byte; the reader also takes `34` from a UID that starts with `04` (NXP). Vizit keys are `34` (Mikron) in both | A stock UL21 with a key's UID: it answers `04` (NXP) |
| **OTP write test** | Writes `00 00 00 00` to page 3 (OTP) and reads it back. A genuine EV1 never clears OTP bits: it ORs the write in, or sends a NAK once page 3 is locked; if the page changed, the reader writes the old value back and rejects the tag | ULtra, whose OTP page is rewritable |

Older Vizit readers send no password: they read pages 0-15 and halt the tag. Of two sniffed, one
ran Gen1 alone, the other no filter at all.

### Iron Logic (Classic dumps)

MF3's `RATS` comes first, right after the first SAK, and the reader selects the tag again. The
next two come right after the select, in this order, before the reader's first `AUTH`. After any
answer to the Gen1 probe the reader never authenticates. OTP 2 shows at the end of the reader's
pass. TP, in beta, turns all the others off.

| Filter | What the reader does | Fails it |
|---|---|---|
| **Gen1** | Sends `50`, then `40`, each in 7 bits, to the selected tag: the first byte of `HALT` cut short, then the wake-up of the Gen1 backdoor. A genuine tag ignores both. The reader sends both or neither, so they count as one check | A Gen1 magic tag like Zero (Gen1), which ACKs the `40`, and an emulator that NAKs the `50`, like Flipper's Classic emulation before Unleashed unlshd-096 |
| **OTP 1** (OTP1) | Sends `REQA` to the selected tag, then one RF pause with no frame around it, then a `SELECT` with no anticollision before it. The pause puts a genuine tag back to idle, so it ignores the `SELECT`. Iron Logic aims this filter at OTP (FUID) blanks, whose UID is written once | OTP (FUID) and MF-8 (CUID): they miss the pause and answer the `SELECT`, so the reader fakes its `AUTH` and never accepts them |
| **OTP 2** (OTP2) | Times the tag's nonce (`nT`) after its first `AUTH`: one in the earliest slot ISO 14443-A allows (+0), or sooner, fails. Alone, it spoils that `AUTH` on purpose, then tries block 1 the same way and never reads the tag. With OTP 2+, usually on with it, the reader reads the tag, then authenticates to sector 2, writes a new value to block 8 and rejects the tag. It never touches sector 2 on a tag it accepts | OTP 2.0, which answers at +0. MF-3.2 (CUID static nonce) answers 6 slots later and passes |
| **MF3** | Sends `RATS` (`E0 80`) right after the first SAK, then selects the tag again. Later it times the tag's answers: it rejects a tag whose `nT` comes 6 slots after +0 and whose `READ` data comes in slot +1, if the tag also NAKed the `RATS`. Only to tags whose SAK is `08` | MF-3 (CUID), and some OTP (FUID) batches. The others differ in at least one sign: a silent `RATS` passes |
| **TP** (beta) | Keeps a counter for each tag. Each time it lets the tag in, it writes a new value to the tag, encrypted, and next time reads it back: a tag with an old value is rejected. With TP on, the reader runs no other filter | No tag: a copy of the tag's current dump passes. But only the tag used last keeps working: the reader rejects the other one |

The pause never reaches the emulation. The selected tag ignores the reader's first `REQA`; the
app answers the next one itself, then watches for the pause straight off the NFC chip's pins
(transparent mode, interrupts off for up to 2.3 ms) and takes the `SELECT` there too, so the
emulation ignores that `SELECT`, pause or not, and the reader polls again. With Gen1 on, `50`
and `40` come in place of the first `REQA`. A pause alone, 0.5-8 µs on the pin, is OTP 1. A
`SELECT` with no pause before it means OTP 1 is off: the reader sends the `REQA` and the
`SELECT` either way, and without the pause they check nothing the app knows of, so the `REQA`
shows under **Other commands** as `26(7)`. Anything else, a pause alone of another width
included, or a watch that could not read the pins, leaves OTP 1 at `?` until an OTP 1 shows.
OTP 1's page shows the last pause alone: its width and how long before the next frame it came.

The app counts MF3 at a `RATS` to the selected tag. In every trace so far, MF3 sends it only to
tags whose SAK is `08`, so with a dump of another SAK, MF3 can't show and stays `?`; Test tag
shows MF3 as `?` for such a tag too. The reader's SmartMX option also sends a `RATS`, only to
tags whose SAK is `28`, at the end of its pass: that one goes to Other commands.

The firmware's own emulation can't answer at +0: its `nT` comes 8 slots late at best. So for
Classic dumps the app runs its own emulation (from the firmware's, GPLv3). Right after each select
it takes the reader's next frame straight off the NFC chip's pins (the chip's transparent mode, up
to 4.4 ms with interrupts off) and answers an `AUTH` with `nT` at +0 itself. The reader then tells:
with OTP 2+ on too, as readers usually have it, it authenticates to sector 2 once its pass ends,
and the app counts OTP 2 there. OTP 2 alone spoils the first `AUTH` instead, as a dump with other
keys would see it too, so that reader stays at `?`. OTP 2 shows `no` only after a pass in which
every `AUTH` went through on the dump's keys, each answered at +0, ended by the reader's presence
checks (two selects in a row with nothing after them). Anything less, a lost frame too, leaves it
at `?`.

**Scan reader** can't settle OTP 2: Iron Logic keys are set per tag, the built-in dump has none
of them, so no `AUTH` goes through. Use **Advanced scan** with your tag's dump.

TP is in beta: it is worked out from one reader's Proxmark3 traces, all of tags whose SAK is
`08`. With TP on, the reader sends the selected tag nothing before its first `AUTH`, to sector
14, 3.9 ms after the SAK. Every other setting probes there first, a `REQA` at least. Readers of
other makes with no filters go straight to `AUTH` too, but to another sector or later: block 1,
7-8 ms after the SAK, or block 12, 4.9 ms after it, in the traces at hand. So until TP is off or
shows, the emulation judges the first frame after each select, timed from the SAK: a probe
turns TP off, an `AUTH` to sector 14, 3.6-4.0 ms after the SAK, shows TP, and any other `AUTH`
leaves TP at `?`. A broken frame or noise decides nothing: it may have been TP's `AUTH`, which
the reader sends again. Once a select went straight to `AUTH`, only a probe in the first 4 ms
turns TP off: a later one may be the reader polling again after TP's `AUTH` failed.

Until a select starts with a probe, the emulation lets none of the reader's `AUTH`s through, as
a tag without the reader's keys would, and once TP shows, none until the scan ends. The reader
never reads the tag's value, nor writes a new one, so **Advanced scan** on your tag's dump
leaves the tag as it was. With TP on the reader runs no other filter, so the scan ends right
there, unless a frame was lost before the `AUTH`: that one may have been a probe, so scan
again. A reader still held a poll later ends the scan too, TP at `?`. After **Advanced scan** a
screen says your tag is safe; **Scan reader**'s dump has none of the reader's keys, so it never
could write. TP's page shows the `AUTH` the reader went straight to: its block, and how long
after the SAK it came.

With a dump of another SAK, TP stays `?` and nothing holds the reader off: if it has TP on, an
**Advanced scan** may let it write a new value to the emulation, and your tag is then rejected.

Anything else the reader sends the emulated tag outside the usual flow (read, password and
version for Vizit; select, `HALT` and `AUTH` for Iron Logic) is listed under **Other commands**,
which is where a filter this app does not know yet would show up. Results lists that row even at
0 (the row above **Scan again**, scroll down), so "nothing else" is visible rather than assumed. When it is not 0,
the Tags footer ends in a lone `?`: the list covers only the filters the app knows. A reader
stopped at the UID always shows 0: a `REQA` it sends the selected tag is polling.

Vizit's Gen1 probe goes to a halted tag, which the emulation does not answer, so only firmware
that traces unanswered frames (API 88.33) shows it. On older firmware the app still runs: that
filter shows `?` instead of `no`, and the others work as before.

A filter at `?` may have run unseen, so **Tags** counts it: a blank that fails it is not listed,
and the footer, which lists the checks counted, marks it, as in `Gen1 OTP1? OTP2? MF3`. TP
rules out no tag, so the footer names it only once seen, never with a `?`. Iron Logic's filters
show on any firmware the app runs on. A reader that stopped at the UID is the exception: its filters
are all `?`, yet Tags lists every blank (see
[Readers that stop at the UID](#readers-that-stop-at-the-uid)).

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

| Tag | Gen1 | OTP 1 | OTP 2 | MF3 |
|---|---|---|---|---|
| Zero (Gen1) | ❌ | ✅ | ✅ | ✅ |
| OTP (FUID) | ✅ | ❌ | ✅ | ❓ |
| MF-8 (CUID) | ✅ | ❌ | ✅ | ✅ |
| OTP 2.0 | ✅ | ✅ | ❌ | ✅ |
| MF-3 (CUID) | ✅ | ✅ | ✅ | ❌ |
| MF-3.2 (CUID static nonce) | ✅ | ✅ | ✅ | ✅ |
| MF-4 | ✅ | ✅ | ✅ | ✅ |
| Gen4 | ✅ | ✅ | ✅ | ✅ |

Every tag passes TP, with a copy of the tag's current dump, so it has no column: once the copy
is used, the original is rejected, and the other way round.

The MF3 column comes from Proxmark3 timings of 14 tags against a reader, and from tapping the tags
on it. Some OTP (FUID) batches fail MF3 and some pass: Tags marks it with `*` and counts it as a
pass. OK on a tag opens its page: its full name, what its `*` means, then the filters it fails and
passes, or `Passes every filter`. Tags lists a tag that fails a filter only when the reader skips
that filter, so its page says `Fails: OTP1 (not run here)`, or when the reader stopped at the UID:
then it says `(not known here)`.

## How to use

1. Open **Filter Scout** and pick **Scan reader**, then **Vizit** or **Iron Logic**. For a key
   of your own, pick **Advanced scan** and its `.nfc` dump instead, saved with the NFC app so it
   holds the right password or keys.
2. Hold the Flipper to the reader. The chips at the bottom fill as the reader runs each filter;
   a dotted one is unknown so far.
3. Wait for **DONE**: the scan stops by itself once the reader is done (a second full check, the
   end of an Iron Logic reader's pass, TP seen, a reader still held a poll later, a second
   rejection of the dump, a second of quiet after the first, or 10 s of nothing past the UID),
   shows a check mark and vibrates twice. **OK** or Back stops it sooner. Back before the reader
   sent anything goes back to the menu instead of the results.
   After **Advanced scan**, TP seen or held shows a note first: **OK** closes it.
4. **OK** opens the results, then **Right** the tags that fit. OK on a result opens what this
   reader did, then the article on that filter; OK on a tag opens its page.
5. **Right** on the scan, or **Scan again**, the last row of the results, scans again with the
   same dump, counts cleared.

Some readers sleep until something new lands on them: if the scan stays on WAITING, lift the
Flipper and put it back.

The dump file is only read: the emulation works on a copy, so a reader writing to the tag never
changes it.

The **Filter guide** on the start screen has the same articles without scanning, one folder per
reader family, and a page on readers that stop at the UID.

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

![OTP page on a ULtra, scrolled down, caught at the top right: page 3 came out changed, so it is caught; the app wrote 34 BD AB D7 back](screenshots/test_vizit_otp.png)

**Iron Logic**, for MIFARE Classic keys. The app never writes to the tag and never completes an
authentication: it sends `AUTH`, `RATS` and `READ` only to see how the tag answers, then turns
the field off.

| Filter | What the app sends | Caught when the tag |
|---|---|---|
| **Gen1** | select, then `50` in 7 bits and, if the tag stayed silent, `40` | answers either, e.g. an emulator's NAK to the `50` or a Gen1 tag's ACK to the `40` |
| **OTP 1** | the reader's flow with OTP 1 alone: select, up to two `REQA`s until an `ATQA` (a genuine tag ignores the first), one RF pause, a `SELECT` with no anticollision, then `REQA` and `SELECT` again | answers no `REQA`, answers the `SELECT` after the pause, or doesn't send a valid SAK to the next poll |
| **OTP 2** | select, then `AUTH` | sends its nonce before slot +1, even once |
| **MF3** | select, then `RATS`, 3 times; select, then `READ` of block 4 with no `AUTH` | sends its nonce within a slot of +6 (mask steps 26 to 31), NAKs that `READ` with `4` in slot +1, and NAKs the `RATS` |

TP checks the tag's data, not its chip, so Test tag does not run it.

1. Pick **Test tag** on the start screen, then the reader: **Vizit** or **Iron Logic**.
2. Hold the tag to the Flipper's back. Once it finds the tag, the UID goes to the top right (a long
   one takes the title's place) and the chips settle one by one: filled for a filter that caught the
   tag in any run, empty for one it passed, dotted while unknown. The test takes a few seconds; keep
   the tag still.
3. At **DONE**, **OK** opens the results: a row per filter, then **Looks like**, the tags this app
   knows that pass and fail the same filters. OK on a row opens what the tag answered, then what the
   app sent. **Right** at **DONE**, or **Test again**, the last row of the results, tests again.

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

![OTP 2 page on an OTP 2.0, caught at the top right: nT in slot +1, but in run 1 at +1 it came sooner, so it is caught](screenshots/test_otp2.png)

The OTP 2 page also shows the SAK's slot, which ISO 14443-A sets at +0 for every tag, as a
check of the timing.

With Gen1 on, the reader sends `50` and `40` in place of OTP 1's first `REQA`. A tag that goes
quiet after the `50`, as the Chameleon Ultra's fix does, gets past such a reader's OTP 1 without
seeing the pause; Test tag sends no `50` there, so OTP 1 catches it as OTP 1 alone does.

Under OTP 1, **Pause alone** sends `REQA`, the pause and the `SELECT` on a fresh field, with no
select before them. A tag that passes OTP 1 but answers there keys on what comes before the
pause. It doesn't change the result.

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

![MF3 page on an OTP 2.0, passes at the top right: one sign differs, so it passes; nT at step 17, not the clones' 26-31](screenshots/test_mf3.png)

## When there is no advice

"No filter found" only means "the reader has none" when the reader finished with the key. The
app counts a poll as a **full check** (Results: `Polls: N (M full)`) when:

- Vizit: the reader's password was accepted and the poll then ended: the reader sent `HALT`, or
  the tag refused a command with a NAK, which puts it to sleep for the rest of the poll (the OTP
  write test ends that way). With no password, the poll must read pages 0-15, as both such
  readers sniffed do, then end with a `HALT`, or a NAK to a command other than a read, such as a
  `WRITE`. A poll that reads less is not full: Gen1's `HALT` right after the select, or a newer
  reader's `READ` of page 3 cut short before its password;
- Iron Logic: the reader sent its first `AUTH`, as every filter but OTP 2 comes before it.
  Everything after the tag's nonce is encrypted: the app reads only frame lengths, to tell
  whether each `AUTH` went through on the dump's keys (OTP 2 needs a pass where all did).

Results shows `?` instead of `no` for anything not seen, and Tags shows a reason instead of a
list, when:

| Shown | Why |
|---|---|
| No reader seen | Nothing polled the Flipper |
| Dump password rejected | The reader sent a password the dump does not have, and stopped there |
| Dump fails version check | The dump's version answer has a vendor byte its UID doesn't allow (see Version check), so the reader stopped before its next check |
| Reader did not finish | No full check: the Flipper was taken away mid-check, the reader never got that far, or it only selected the tag, but a broken frame, or another command before the select, leaves that unsure: scan again |
| Reader stopped at the UID | The reader selected the tag and asked for nothing more in 10 s: see below. Tags does show a list here |
| Missed N frames | Frames were lost, and one of them could have been the check of a filter still unseen, or, from a reader that only selected the tag, a request for more than the UID |

### Readers that stop at the UID

In beta, from two Proxmark3 traces, likely of one reader model: the reader selects the tag, takes
its UID and SAK, and then only polls to see whether the tag is still there. It isn't a filter of
Vizit or Iron Logic, so any scan can end this way.

The frames can't tell whether the UID is all the reader needs, or the reader doesn't want this
tag: another card type, or a UID it doesn't know. The door can, so Results has a **Door opened?**
row:

- it opened: the UID is enough, and any blank of the same card type that takes it should work;
- it didn't: the reader may still run filters on a tag it wants.

**Scan reader**'s sample is enrolled nowhere, so it opens nothing: use **Advanced scan** with your
tag's dump. Tags lists every blank for the card type scanned with, `Only if the UID is enough`.

The app says so 10 s after the first select, if the reader sent nothing but polling, selects and
`HALT`s in the whole scan, none of it broken since that select, and the app lost no frame. A broken
frame before the select is taken for noise. Readers that read sectors also send bare selects for a
while once they accepted a tag, up to 6.5 s in the traces at hand. A Flipper taken away right after
the select looks the same, so hold it there until **DONE**. On firmware before API 88.33 a `HALT`
rules it out too in a Vizit scan, as Gen1 may follow it unseen; nor does the app see there what
else a reader sends a sleeping tag.

## How it works

For Ultralight dumps the emulation is the firmware's own (`nfc_listener`), unchanged; for Classic
dumps it is the app's own, on the firmware's ISO 14443-3A listener (see Iron Logic above). The app
watches the frames through the NFC trace callback and matches them against the filters' probes.
Matching happens on the app thread; the NFC thread only copies each frame (at most 12 bytes) into a
fixed 128-entry queue without waiting, except right after a Classic select, or the emulation's
`ATQA` to Iron Logic's OTP 1 `REQA`, when it takes the next frame itself. Nothing is allocated per
frame, so memory use stays flat however long a reader talks, and a full queue, or a frame taken off
the pins after a select that makes no sense, counts as a lost frame and says so instead of hiding a
check. The app checks the free heap before it starts emulating and refuses with a message rather
than running out.

Test tag drives the NFC chip itself, one frame at a time on the NFC HAL, from a thread of its own:
the firmware's poller leaves no way to act between two frames. The chip builds every frame, so it
can't send a pause on its own: for OTP 1's pause the app switches it to transparent mode, where
the SPI MOSI line drives its modulator, and holds MOSI high for one Miller pause (2.36 us) with
interrupts off. For OTP 2 it sets the chip's mask receive timer, which keeps the receiver deaf
for a set time after each frame it sends.

## Requirements

Unleashed firmware with API 88.32 or newer: the NFC trace callback the app relies on arrived
there. Vizit's Gen1 backdoor check needs API 88.33, the first to trace frames to a halted tag.

Every such firmware has the Classic emulation fix Iron Logic readers need (Unleashed PR #1254):
before it, the emulation answered Gen1's `50` with a NAK, so the reader stopped there.

## Building

```
ufbt
```

The filter rules, Test tag's scores and the decoding of frames off the NFC chip's pins are plain
C and have host tests, run on a PC from the repository root:

```
clang -std=c11 -Wall -Wextra -Werror -fstrict-flex-arrays=3 -fsanitize=array-bounds \
    -fsanitize-trap=array-bounds -I. test/test_rules.c scout_rules.c scout_kb.c -o test_rules
./test_rules
clang -std=c11 -Wall -Wextra -Werror -fstrict-flex-arrays=3 -fsanitize=array-bounds \
    -fsanitize-trap=array-bounds -I. test/test_tag.c scout_tag.c scout_rules.c scout_kb.c \
    -o test_tag
./test_tag
clang -std=c11 -Wall -Wextra -Werror -fstrict-flex-arrays=3 -fsanitize=array-bounds \
    -fsanitize-trap=array-bounds -I. test/test_xtx.c -o test_xtx
./test_xtx
```

test_rules' named Vizit frames are byte-for-byte copies of Proxmark3 sniffs of Vizit readers, except
the tag's `READ` data; the frames it builds inline or with `RX_CRC` are made up, as are its Iron
Logic ones, in the order an Iron Logic reader (firmware 7.28) sends them. test_tag's runs are made
up, and test_xtx encodes its frames itself.
