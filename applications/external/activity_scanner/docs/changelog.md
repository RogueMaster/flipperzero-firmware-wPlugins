## v1.2

- All sensors: Sub-GHz, Infrared, NFC and RFID on one screen. NFC and RFID take turns; Infrared pauses during them.
- Watch mode: alerts (vibrate + beep, vibrate, or light only) on anything new, with the last events and how long ago. Known signals never alert.
- Known signals: name a signal and mark it as yours, Mark all known, hide known signals from the list.
- Hot/cold sound on Track: faster, higher ticks as the signal gets stronger.
- Session log (one CSV per day) and a session summary.
- Sub-GHz auto-hop: jumps into a busy frequency and tries each modulation until something decodes.
- Your own Sub-GHz frequency list: on/off, favourites at the top of the grid, add and remove frequencies.
- Fingerprints for undecoded Sub-GHz remotes, so the same one is recognised, tracked and can be marked known.
- Hold OK on the bars or focused scan for the new Actions menu (signal list is in there too).
- Rolling-code remotes (KeeLoq and similar) are recognised by serial and button, so one remote is one signal instead of a new one per press.
- Uses much less RAM: rows and the RAW buffer are only reserved when needed, the BinRAW decoder (about 10 KB on its own) is left out, KeeLoq maker names load only when there's room, and the oldest signals are dropped if memory gets low. Fixes "out of memory" crashes.
- Watch sensitivity slider (Left/Right on the Watch screen): alert from -80 dBm (far) to -40 dBm (close only), default -65, remembered. Activity alerts at most once per 30 s per frequency.

## v1.1

- NoFussIT look, matching SD Card Health: animated splash, black title bars with sensor icons, icon menu, About screen with the NoFussIT logo and a Help page.
- The signal list updates live while you watch it, keeps the cursor on the same signal, and marks raw captures and saved signals with their own icons.
- Long titles shrink or are trimmed so they never run into the status text.
- Sub-GHz overview is now a grid of all 18 frequencies on one screen. Each cell has a level bar and turns black when a real signal is there; brackets mark the chosen frequency, and OK drills into it.
- Bluetooth is now listed as an ESP32 board sensor, since the Flipper's own Bluetooth can't scan.
- Compass works on every sensor: Infrared, NFC and RFID score each direction by sightings in a 6 s ping.
- Track any captured signal (Sub-GHz key, IR code, NFC card, RFID tag, WiFi AP, Bluetooth device, nRF24 address, and unknown/raw IR or RFID signals by channel): the sensor stays on it and a hunt screen shows when it was last seen, its strength and a sightings graph, with an LED blink and optional beep on every sighting.
- Compass for signals with a strength: ping in 4 directions (ahead, right, behind, left) with the Flipper in front of you, and an arrow points to the strongest side.
- Sub-GHz RAW recording keeps decoding: a remote or sensor decoded while recording is saved as a key file next to the RAW file, counted on the REC badge (`REC 5s +1`), shown as a toast, and listed in the RAW recording's info.

## v1.0

- First release: live activity bars for Sub-GHz (internal and external CC1101), Infrared, NFC, RFID 125 kHz, Bluetooth, WiFi (ESP32 Marauder board) and nRF24.
- Focused scan with history graph, raw capture, decoded signal list, signal details and Save to the matching Flipper app folder.
