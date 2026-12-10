# Changelog

## 1.0

- Initial release: emulate a key from a `.nfc` dump with the firmware's own emulation and show which anti-clone filters the reader runs on it, live while the Flipper sits on the reader
- Detect the Vizit version check (`GET_VERSION` vendor byte against UID[0]) and OTP write test (zeros written to page 3). The write alone counts: a tag that refuses it goes idle, so the read-back after it never reaches the emulation
- List every other command outside the usual read, password and version flow, so an unknown filter shows up rather than passing unseen
- Add Tags: every blank that passes the filters the reader ran (UL21, ULtra, UL-5), the plainest first. Advice is held back when the reader never got through the key - no reader, a rejected password, a dump that fails the version check itself, no read, or lost frames - since "no filter found" means nothing then
- Show whether the dump itself passes the version check, on the result's Version check page
- Keep memory flat while a reader talks: the NFC thread only copies each frame into a fixed queue, never waiting or allocating; a full queue drops the frame and the drop is shown; the free heap is checked before emulation starts
- Hold the NFC chip only while scanning, and say "NFC is busy" instead of crashing when something else holds it
- Add a Filter guide that explains each filter and which tag passes it, without scanning
