# Changelog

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
