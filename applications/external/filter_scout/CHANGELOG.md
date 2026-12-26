# Changelog

## Unreleased

- The screens are drawn with [Ink](https://github.com/DarkFlippers/flipper-ink) 1.1, a UI kit for Flipper apps. The animation, the filter chips and the icons are still the app's own. Some text on the scan screen and in the headers moves by a pixel; nothing else looks or works differently

## 1.10

- **Left** no longer scans again: it is the way out in most apps, and here it cleared the results. **Right** does it on the scan screen (DONE shows `OK Results` above `▶ Again`), and **Scan again** or **Test again**, the last row, on the results: Up from the first row reaches it
- Results: the tab says how many tags fit (`3 tags`), and an unknown filter gets a question mark instead of the dash that also means `no`
- A filter's page says its answer at the top right: `x2`, `not seen` or `unknown` for a reader, `passes`, `caught` or `unknown` for a tag
- Scan screen: a quiet reader shows `OK Results` in place of the frame count: OK already worked there, but nothing said so
- Test tag: the title is the reader picked, so a 7-byte UID no longer cuts it to `Test t..`. Next to `Iron Logic` such a UID doesn't fit: it takes the title's place
- A double press of **OK** on a row that starts a scan no longer ends the scan at once with `No reader seen`
- Lists without a footer show four rows, not three

## 1.9

- Readers that stop at the UID now end the scan, in beta. Some select the tag and ask for nothing more; the scan used to run on forever, and Results said `Reader did not finish`. Now, with a Vizit or an Iron Logic scan, 10 s after the first select with nothing but polling, selects and `HALT`s from the reader, Results says `Reader stopped at the UID`. Any other frame after that select, a whole command before it, or a frame broken after it or lost, rules it out: readers that read sectors also send bare selects for a while once they accepted a tag, up to 6.5 s in the traces at hand. In a Vizit scan on firmware before API 88.33 a `HALT` rules it out too, as Gen1 may follow it unseen. When lost frames alone are in the way, Results says `Missed N frames`
- Such a reader may need only the UID, or may not want this tag: the frames can't tell, the door can. So its filters show `?`, not `no`, a **Door opened?** row on Results opens a page on what each answer means, and Tags lists every blank for the card type scanned with, `Only if the UID is enough`; a tag's page says `not known here` after the filters it fails
- The scan screen says `Keep holding` while a reader has only selected the tag: a Flipper taken away then looks the same
- Filter guide: a **UID only** page. It rests on two traces, likely of one reader model

## 1.8

- Vizit readers that send no password now get results. Older ones read pages 0-15 and halt the tag, with no `PWD_AUTH`, and the scan used to wait for a password that never came: it never ended on its own, Results said `Reader did not finish` and Tags gave no list. With no password, a poll is now full (`Polls: N (M full)`) once it reads pages 0-15 and ends with a `HALT`, or a NAK to a command other than a read, so the scan ends a second after the reader goes quiet, or once it reads the tag again. A poll that reads less is still not full: Gen1's `HALT`, or a newer reader's `READ` of page 3 cut short before its password, whose filters never ran. Of the two older readers sniffed, one runs Gen1 alone and the other no filter: every blank in Tags passes both

## 1.7

- Iron Logic's TP no longer shows on readers that just go straight to `AUTH`. 1.6 counted TP at any first `AUTH` with nothing before it, and readers of other makes with no filters do that too: 13 in the traces at hand, to block 1, 7-8 ms after the SAK, or block 12, 4.9 ms after it. TP's goes to sector 14, 3.9 ms after the SAK. Now the emulation judges the first frame after each select, timed from the SAK: TP shows for an `AUTH` to sector 14, 3.6-4.0 ms after it, on any select. Any other `AUTH` with nothing before it leaves TP at `?` and is held all the same, as are the reader's next ones, until a select starts with a probe in its first 4 ms: TP is off then, and they go through. As in 1.6, no `AUTH` goes through before a probe. A reader still held a poll later ends the scan
- TP's page shows the `AUTH` the reader went straight to: its block, and how long after the SAK it came. After Advanced scan, the note that your tag is safe shows for a reader held too, under `AUTH held`. OTP 2's page says when the app held every `AUTH` for TP
- TP's state is sent again when the app's queue had no room for it, so the results can't show TP held while the emulation let `AUTH`s through

## 1.6

- Iron Logic's TP filter, in beta, worked out from one reader's traces. The reader keeps a counter for each tag: each time it lets the tag in, it writes the tag a new value, encrypted, and it rejects a tag with an old one. With TP on, the reader runs no other filter and sends the tag nothing before its first `AUTH`, where every other setting sends a `REQA` at least: the app counts TP at the scan's first `AUTH` if nothing reached the tag before it, with a SAK 08 dump. No tag fails TP, so it rules no tag out in Tags, whose footer names TP only once seen; Test tag doesn't run it. Once it sees TP, the emulation lets no `AUTH` through until the scan ends, so the reader can't write it a new value and Advanced scan on a tag's dump leaves the tag as it was; the scan ends there, and after Advanced scan a screen says so. With a dump of another SAK, TP stays `?` and nothing holds the reader off
- Iron Logic: the Emulator filter is gone, part of Gen1 now. The reader sends `50` and `40` together, with one setting, so no scan can tell them apart. Gen1 counts once a poll, at either; Test tag sends the `50`, then the `40` only to a tag that stayed silent, and an answer to either is caught
- Iron Logic's OTP 1 is the RF pause itself, not the time it adds before the `SELECT`. After the emulation's `ATQA` the app watches the field straight off the NFC chip's pins for the pause and takes the `SELECT` there too: a pause alone, 0.5-8 µs on the pin, is OTP 1, a `SELECT` with no pause before it means OTP 1 is off, and anything else leaves it at `?`. OTP 1's page shows the last pause alone: its width and how long before the reader's next frame it came. A reader with OTP 1 alone, which sends a `REQA` where Gen1 sends `50` and `40`, now shows it too: before, OTP 1 stayed `?` there. OTP 1 no longer needs API 88.33
- Thanks to @xMasterX for the proof of concept OTP 1's watch is built on: it was first to catch the lone pause off the NFC chip's pins after the `ATQA`
- Pause or not, the emulation now ignores the `SELECT` after its `ATQA` to OTP 1's `REQA`, as it already did after Gen1's `50`, so the reader polls again
- Test tag runs OTP 1 as a reader with OTP 1 alone: select, up to two `REQA`s until an `ATQA`, the pause and the `SELECT`, with no `50` or `40` first. A tag that goes quiet after a `50` got through before; such a tag passes only readers with Gen1 on as well
- Scan and Test tag screens: a chip not known yet is dotted on every reader, Vizit's too, in place of a `?` after its name. The Tags footer always has room for its lone `?`
- OTP 2's page and the README tell OTP 2 from OTP 2+, which readers usually have on with it. Alone, OTP 2 spoils the first `AUTH` on purpose, then tries block 1 the same way, and never reads the tag; the sector 2 write the app counts is OTP 2+'s, so a reader with OTP 2 alone stays at `?`

## 1.5

- Iron Logic's **MF3** filter, the fifth: the reader sends `RATS` right after the first SAK, then selects the card again, and later rejects a card by three signs together: its nonce 6 slots after +0, its `READ` data in slot +1, and a NAK to the `RATS`. MF-3 (CUID) blanks, and some OTP (FUID) batches, show all three; genuine cards and the other blanks differ in at least one. The signs come from Proxmark3 timings of 14 tags against a reader
- Scan reader counts MF3 at a `RATS` to the selected card. In every trace so far, the reader sends it only to cards whose SAK is `08`: with a dump of another SAK, MF3 shows `?`, and the `RATS` the reader's SmartMX option sends SAK `28` cards goes to Other commands. Before, the `RATS` showed under Other commands. A `RATS` the card left unanswered, or a broken frame, leaves MF3 `?` until a whole one is seen
- Test tag runs MF3 with no key: 3 `RATS`, then a `READ` of block 4 with no `AUTH`, whose NAK comes in the slot of the `READ` data on every tag timed. Caught when the nonce (from OTP 2's sweep) is within a slot of +6, the NAK 4 in +1, and `RATS` got a NAK in any run. The nonce is timed only that closely: the same tag reads a slot apart from one start of the app to the next. An emulator set to send its `READ` data late is not caught. One NAK heard counts, with the code heard unmasked (the mask can shift a NAK: 5 comes as 2), silence only when every run is silent, and with no mask a reply too broken to read never counts. MF3 is `?` for a tag whose SAK isn't `08`
- Tags: MF-3 (CUID) fails MF3; Zero, MF-8, OTP 2.0, MF-3.2, MF-4 and Gen4 pass it. `*` now marks only OTP (FUID), counted as passing MF3, which some batches fail
- Scan screen: Iron Logic's five chips fit only without their `?`, so an unknown chip there gets a dotted frame. Tags footer with spaces (`EMU Gen1 OTP1 OTP2? MF3`), so five checks fit with up to two `?`: the lone `?` goes once two checks are marked, and a footer still too wide starts at the left edge
- Test tag results: a filter that caught the tag in only some runs shows `2/3` by its cross, as `caught 2/3` ran into Vizit's longer names. The footer lists what caught the tag with spaces (`Caught: Gen1 OTP2`), so four fit, or says `Caught by all 5`
- A tag's page lists the filters it fails first, the reason Tags lists it, then the ones it passes; a tag that fails none says `Passes every filter`
- MF3's guide and Test tag pages say the reader sends `RATS` only to SAK `08` cards, and the Test tag text is shorter

## 1.4

- **Test tag**, on the start screen: pick Vizit or Iron Logic, hold a tag to the Flipper's back, and the app runs that reader's filters on it the way the reader does, then shows which ones catch it
- Vizit: Gen1 backdoor (`HALT`, then `40` in 7 bits), version check (`GET_VERSION`'s vendor byte must match the UID's first byte, or be `34` from a UID that starts with `04`) and OTP write test (`00 00 00 00` to page 3, then read back; `?` when page 3 is already zeros, or when page 3 kept its value after a write the tag didn't act on). Like the reader, the OTP test writes the old value back when the page changed, or may have, and Back waits for it (up to about 5 s) without blocking the screen. If it can't, a dialog, the Results footer and the OTP page say **Page 3 NOT restored**; the dialog gives the tag's UID and the old value and closes only on OK, the page gives the old value
- Iron Logic: it replaces the IL Check app, with its checks split per filter: Emulator (`50` in 7 bits after the select), Gen1 (`40` in 7 bits right after the `50`, as the reader sends it: Zero answers only then), OTP 1 (the reader's flow with the RF pause, then its next poll) and OTP 2, which is new
- OTP 2 times the tag's nonce after `AUTH`: the app keeps its receiver deaf a little longer after each `AUTH`, half a slot a step, until the nonce comes out cut, then checks 20 times that it never comes before slot +1. A nonce before +1, even once, is caught: an OTP 2.0's jitters, and the reader marks a tag the first time. OTP 2's page shows the tag's slot and its SAK's
- Every filter but Vizit's OTP and Iron Logic's OTP 2 runs 3 times, on a fresh field each time: `caught 1/3` when the tag failed only some of the runs that counted, `?` with fewer than 2. OK on a filter opens what the tag answered; **Looks like** lists the known tags that pass and fail the same filters. **Left** tests again
- Test tag writes nothing but Vizit's page 3, which it puts back if the write changed it, or may have, and never completes an authentication: it sends `AUTH` only to time the nonce
- Vizit's version check also takes `34` from a UID that starts with `04`, as the reader does: Scan reader no longer says **Dump fails version check** for such a dump
- README: screenshots of Test tag; the start screen shows it
- README: the tag table marks passes, fails and unknowns with ✅, ❌ and ❓

## 1.3

- Iron Logic's OTP 2: the reader times the card's nonce after its first `AUTH` and rejects one in the earliest slot ISO 14443-A allows (+0), as OTP 2.0 sends it; it then marks the card in sector 2. For Classic dumps the app now runs its own emulation, which takes the reader's frame off the NFC chip's pins after each select and answers its `AUTH` at +0, and counts OTP 2 when the reader authenticates to sector 2
- OTP 2 shows `no` only after a whole pass in which every `AUTH` went through on the dump's keys, answered at +0. **Scan reader**'s built-in dump has no reader's keys, so there it stays `?`: use **Advanced scan** with your card's dump
- An Iron Logic scan no longer stops at the reader's second `AUTH`, mid-pass, which made the reader reject the emulated card: the reader selects the card again for each sector it reads. The scan now stops once the reader's pass ends: two presence checks in a row, or a restart after OTP 2 settled or can't be (#1)
- Iron Logic's filters are named "OTP 1" and "OTP 2" (chips `OTP1` and `OTP2`). A reader without OTP 1 was called "OTP2 mode", which was wrong: the reader sends its `REQA` and blind `SELECT` either way
- Tags: OTP 2.0 fails OTP 2, so it is listed only when the reader runs no OTP 2; MF-3 passes all four filters the app detects. The `*` now stands for the MF3 filter alone
- Scan screen: four chips for Iron Logic, each as wide as its label needs. Tags footer without "Checks: " (`EMU+Gen1+OTP1+OTP2`), so all four fit

## 1.2

- Iron Logic readers, from a MIFARE Classic dump: Emulator (`50` in 7 bits to the selected card), Gen1 (`40` in 7 bits) and OTP1 (`REQA` to the selected card, an RF pause, then a blind `SELECT`; the app spots the pause by timing). The reader's OTP2 mode, the same without the pause, checks something not known yet: its `REQA` shows under Other commands. OTP1, like Vizit's Gen1, needs API 88.33: older firmware shows `?`
- An Iron Logic poll counts as a full check at the reader's first `AUTH`, as every filter comes before it; the encrypted frames after the card's nonce are not read
- Start screen: **Scan reader** emulates a key that ships with the app, for Vizit or Iron Logic; **Advanced scan** emulates a dump of your own as before, and its tag type picks the reader (Ultralight for Vizit, Classic for Iron Logic)
- The scan stops by itself once the reader is done: a second full check, a second rejection of the dump, or a second of quiet after the first. The screen stays on DONE with a check mark until OK, Back or Left
- Back on a scan the reader sent nothing to goes back to the menu instead of the results
- **Left** scans again with the same dump, counts cleared: on the scan screen (DONE shows `◀ Again` above `OK Results`) and on Results (an `Again` tab; the title is now "Results"). A restart that fails says why, then shows the last scan's results
- Tags counts a check the reader may have run unseen (`?` on Results) and marks it `?` in its footer: on older firmware, Iron Logic no longer lists blanks that fail OTP1
- WAITING, TALKING and QUIET follow the reader's commands: a reader polling the sleeping tag no longer counts as talking
- Scan screen: one chip per filter of the reader (EMU, Gen1 and OTP1 for Iron Logic)
- Tags lists only the blanks for the reader; Other commands names Classic commands (READ, WRITE, RATS, ...) for Iron Logic
- Magic tags used to get past Iron Logic readers: Zero (Gen1), OTP (FUID), MF-8 (CUID), OTP 2.0, MF-3 (CUID), MF-3.2 (CUID static nonce), MF-4 and Gen4. Tags shows their short names and stars (`*`) the ones the reader's OTP2 or MF3 filter may stop: the app can't detect those yet
- OK on a tag opens its page: its full name, what its `*` means, then the filters it passes and fails. A failed one says `not run here`: Tags lists such a tag only when the reader skips that filter
- Filter guide: an Iron Logic folder next to Vizit, each with its own "Which tag?" page
- Readers named without their models: "Vizit" and "Iron Logic"

## 1.1

- Detect the Vizit Gen1 backdoor check: `40` in 7 bits sent to the halted tag. It needs firmware with API 88.33, which traces the frames a halted tag leaves unanswered; on older firmware Gen1 shows `?` instead of `no`, and the other checks work as before
- Read unanswered frames with the same rules: a version or OTP probe sent after the emulation went idle still counts. An unanswered `HALT` never counts a poll as finished: the tag had left already, maybe on a bad frame. `REQA` and `WUPA` to the sleeping tag are plain polling and are not listed
- Scan screen: three chips (Gen1, VER, OTP), filled once seen; the counts are on Results
- Tags footer without spaces (`Checks: Gen1+VER+OTP+?`), so all three checks and the `?` fit

## 1.0

- Initial release: emulate a key from a `.nfc` dump with the firmware's own emulation and show which anti-clone filters the reader runs on it, live while the Flipper sits on the reader
- Detect the Vizit version check (`GET_VERSION` vendor byte against UID[0]) and OTP write test (any write to page 3). The write alone counts: a tag that refuses it goes idle, so the read-back after it never reaches the emulation
- List every other command the reader sends the emulated tag outside the usual read, password and version flow, so an unknown filter shows up rather than passing unseen. The row shows at 0 too, and Tags marks its footer `+ ?` when it is not 0
- Add Tags: every blank that passes the filters the reader ran (UL21, ULtra, UL-5), the plainest first. Advice is held back unless a poll went from an accepted password to its end (a `HALT`, or a NAK that sends the tag to sleep), and when frames were lost while a filter was still unseen. Results shows `?` rather than `no` for anything not seen then
- Open a result to see what this reader did (how often, in how many polls) and, for the version check, whether the dump itself passes it, then the article
- Show the dump's file name and type while scanning; the waves pulse while waiting so a stalled screen is told apart from a quiet reader
- Keep memory flat while a reader talks: the NFC thread only copies each frame into a fixed queue, never waiting or allocating; a full queue drops the frame and the drop is shown; the free heap is checked before emulation starts
- Hold the NFC chip only while scanning, and say "NFC is busy" instead of crashing when something else holds it
- Add a Filter guide, one folder per reader family (Vizit), that explains each filter and which tag passes it, without scanning
