# BLE Page Turner

Turns the Flipper Zero into a standard **Bluetooth HID keyboard (HOGP)** remote to turn pages on e-readers with the D-pad. No proprietary protocol: it pairs with any host that accepts Bluetooth keyboards.

## Verified hosts
- Xteink X4 Pro with CrossPoint Reader
- Android

Expected to work, untested: Xteink stock firmware, Kobo, PocketBook, Tolino, Android e-readers, Windows, macOS. Not supported: Kindle (custom protocol), Linux/BlueZ (pairing fails).

## Usage
- Open the app and pair from the host's Bluetooth menu: the Flipper shows up as **Flipper PageTurn**
- **Right / Left**: page forward / back (Page Down / Page Up); **OK**: next page
- **Up / Down**: off by default, remappable to arrows, volume or media keys
- **Back**: menu (Remote, Buttons, Forget host)
- A page turn pressed while disconnected is delivered on reconnect
- The Flipper stays awake while the app is open, so the host can always find it

## Known issues
- iOS may refuse pairing
- If keys stop working after an update: Back, Buttons, Reset defaults

Source and details: https://github.com/guidovicino/flipper-ble-page-turner
