# Changelog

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
