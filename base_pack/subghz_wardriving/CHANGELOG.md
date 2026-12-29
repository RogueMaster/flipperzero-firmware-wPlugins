## 0.3

New screens, made with [Ink](https://github.com/DarkFlippers/flipper-ink). The scanning screen keeps its look and its meter.

- The app says what GPS is doing and what is wrong with it: on the start menu, in the list, in `Geo` and on a new `GPS` screen (Right in the start menu, or `Config` > `GPS`). Its settings moved there from `Radio Settings` and work at once; the source `RPC` is now called `Phone`. If the data of a module cannot be read, `Next baud` tries the next speed.
- The list shows the serial number of each remote, or its code if it has none, and how far you are from where you heard it.
- `Geo` shows how far it is to where you heard a signal, with an arrow. North is up: the arrow does not turn with the Flipper.
- Holding Right in the list fills a bar, and the signal is deleted when it is full. Let go earlier to keep it.
- The keys changed when you leave `Read` with unsaved signals: Left cancels, OK saves all, and holding Right leaves without saving. If everything is saved already, the app does not ask.
- Up and Down go through the signals while one is open.
- The list shows when a signal was ignored or could not be autosaved, and why the repeater did not send.
- The app says when it cannot save its settings, why it cannot open a file and why it did not send. Files with a receive-only frequency open now.
- If the external radio module comes loose, the app says so and goes on with the internal radio.
- `Config`, `Radio Settings` and the settings of `GPS` are only loaded while they are open, which saves memory. If the list is nearly full, `Read` does not receive meanwhile.

Fixed in the list and in saving:

- Saving a signal closed `Read` and lost the rest of the list.
- While a signal was open, a new one could take its place, so `Send`, `Save` and `Geo` used the wrong signal.
- `Remove Duplicates` could take two different remotes of one protocol, or two different `BinRAW` signals, for the same one and delete a signal. A repeat without a position also erased the known one.
- Autosave did not notice when a signal could not be written, for example on a full SD card. A failed save could also leave half a file.
- If the new counter could not be saved after `Emulate`, the saved file was deleted.
- A rolling code that you send from the list counts as unsaved again, because its file has the old counter.
- With `Protocol Names` on, signals of protocols with a `/` in their name were saved in another folder, under half a name.
- After you left `Rename` with Back, `Delete` did nothing and `Emulate` did not save the new counter.
- Holding Back in `Read` left it without asking about unsaved signals.

Fixed in sending and receiving:

- Holding OK in the list sent only a few repeats, and with hopping possibly on the wrong frequency.
- The app went on sending after you left the screen with OK still held.
- Signals heard while `Config` was open were stored with the wrong frequency and modulation after you changed them there.
- With the repeater on, many signals in a short time could hang the app, and with hopping it could repeat on the wrong frequency.
- After you switched `Bin RAW` off, it kept 10 KB of memory until you left `Read`. Now you get it back when you return to `Read`, unless the list still has `BinRAW` signals.
- The repeater could not be turned on in `Config` once there were signals in the list. `Normal` was as short as `Short` should be, and `Short` as long as `Long`.

Fixed in GPS:

- A wrong baud rate stopped GPS until the app was restarted, and could crash it.
- u-blox 7 modules never gave a position with the source `Ubox`.
- With the clock of the Flipper a few seconds off, good positions were dropped, so signals could be stored without one.
- `Geo` said "0.00m" without a position, and named wrong directions far from the equator.
- The LED turned green as soon as there were satellites, without a position. Green now means that signals get one.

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
