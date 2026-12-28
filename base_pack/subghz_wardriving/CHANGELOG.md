## 0.2

- One `Ignore List` option in place of the five "Ignore ..." options. It uses the list from the Sub-GHz app (`Sub-GHz` > `Ignore List`), which can hold any protocol. It is off by default, and the old options are not carried over.
- An ignored signal no longer comes back as `BinRAW` when Bin RAW is on, and the repeater no longer sends it.
- Fixed: sending from or receiving into a nearly full list could reboot the Flipper.
- Fixed: with "Delete old signals" on, a signal that did not fit was lost without a warning.
- Fixed: after a full list, the LED could stay dark in `Read` until a signal came in.
- Fixed: after a rename, holding Back on the "Saved" message and pressing OK again could save a wrong signal or reboot the Flipper.
- Sending from a signal's screen deletes only as many old signals as it needs, and none if sending is blocked on that frequency ("Delete old signals" on).
- If a send with a long OK or by the repeater fails, the Flipper now vibrates and lights up red. It used to do nothing.
- Needs firmware with API 88.44 or newer.
