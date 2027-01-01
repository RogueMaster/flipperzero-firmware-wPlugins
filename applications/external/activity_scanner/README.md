# Activity Scanner

A Flipper Zero app that shows radio activity as live bars, from inactive to active. Pick a sensor, open a bar for a focused scan, capture raw or decoded signals, and open a captured signal to see its details and save it.

By [NoFussIT](https://nofussit.co.za). MIT licence. **Receive only: the app never transmits.**

## Sensors

**All sensors** puts Sub-GHz, Infrared, NFC and RFID on one screen. Sub-GHz and Infrared listen all the time; NFC and RFID take short turns (they can't run alongside the others), and Infrared pauses during those turns.

| Sensor | Bars show | Focused scan | Raw capture (OK) | Decoded ("real") signals |
|---|---|---|---|---|
| **Sub-GHz** (internal CC1101) | A grid of all 18 common frequencies (300–925 MHz) on one screen: each cell has a level bar and turns black when a real signal is there | RSSI history on one frequency, AM650 / AM270 / FM238 / FM476 (Left) | `.sub` RAW file in `subghz/Activity_Scanner`; keys decoded during the recording are saved beside it | Every protocol the firmware can decode, saved as a `.sub` key file |
| **Sub-GHz (ext CC1101)** | Same, using an external CC1101 module | Same | Same | Same |
| **Infrared** | All IR activity, plus one bar per protocol seen | Activity history | Raw mode: decoding off, every signal kept as timings | NEC, Samsung, RC5, SIRC… saved to `infrared/Activity_Scanner.ir` |
| **NFC 13.56 MHz** | Reader field nearby, card present | Field or card only | Not possible on the Flipper | UID, ATQA, SAK and card type; saved as an NFC-A `.nfc` file |
| **RFID 125 kHz** | Reader field nearby (with frequency), tag present | Field or tag only | `.ird` raw capture, ASK or PSK (Left) | EM4100, HID, Indala… saved as `.rfid` |
| **Bluetooth** (ESP32 board with Marauder) | Nearby BLE devices | RSSI history | — | Device name, address, RSSI |
| **WiFi** (ESP32 board with Marauder) | Access points per channel 1–14 | Strongest AP on the channel over time | — | SSID, BSSID, channel, RSSI; logged to `apps_data/activity_scanner/wifi.txt` |
| **nRF24** (external module) | 126 channels, 2400–2525 MHz | Received-power history, 2M / 1M / 250K (Left) | Promiscuous packet log | Enhanced ShockBurst packets with a valid CRC: address and payload |

## Controls

**Bars screen:** Up/Down (or Left/Right on channel spectrums) to pick; on the Sub-GHz grid the arrows move between cells, **OK** for the focused scan, **Right** for captured signals (on spectrums and the grid: hold **OK** for Actions, then Signals), **Back** to the sensor list.

**Focused scan:** **OK** starts or stops raw capture, **Left** changes modulation or data rate, **Up/Down** move to the next frequency or channel, **Right** lists captured signals, **Back** returns to the bars.

**Signals:** pick one for its details. **Save** writes it where the matching Flipper app can open it. **Left** hides or shows known signals.

**Actions** (hold **OK** on the bars or the focused scan): signal list, Watch mode, session summary, Auto-hop and Frequencies (Sub-GHz), Mark all known, Hide known, watch alert style and the session log on/off. Settings are kept between runs.

**Known signals:** **OK** on a signal's details names it (your gate remote, your TV, your own cards) and marks it as yours; **OK** again forgets it. Known signals show their name and a tick, can be hidden from the list, and never set off Watch mode. **Mark all known** adds everything seen so far, which is a quick way to learn what's normal around you. Kept in `apps_data/activity_scanner/known.txt`.

**Watch mode:** leave the Flipper on a table. Anything new vibrates, beeps or blinks (pick the style in Actions) and is listed with how long ago it happened. On the Sub-GHz grid a burst on any frequency counts; from a focused scan, signals on that frequency. Known signals are ignored. **Left/Right** moves the sensitivity slider from -80 dBm (anything, even far away) to -40 dBm (only strong, close signals), in 5 dB steps; it starts at -65 and is remembered. Activity and signals with a strength must reach it to alert; Infrared, NFC and RFID use the matching level on the same scale, and signals with no strength (IR codes, cards, tags) always alert. The screen can sleep while it watches.

**Session log and summary:** every sighting is appended to `apps_data/activity_scanner/session_YYYYMMDD.csv` (time, seconds into the session, sensor, type, name, key, RSSI, known), one file per day. **Session summary** shows sightings, bursts, signals, the busiest frequency or channel, the most seen signal and the last one.

**Sub-GHz extras:**
- **Auto-hop** (Actions): when the grid sees a burst, it jumps into that frequency and tries AM650, FM238, AM270 and FM476 until something decodes, then goes back to the grid. The header shows `HOP 433.92 FM238` while it listens.
- **Frequencies** (Actions): turn frequencies on or off, mark favourites (they go to the top of the grid with a corner mark), remove one (hold OK) or add your own with a digit editor. Saved in `apps_data/activity_scanner/frequencies.txt`.
- **Fingerprints:** a signal no decoder knows gets a timing fingerprint (its short and long pulse widths), so the same remote shows up as the same "Unknown 400/1200us" signal. You can track it, use the compass and mark it known. This stands in for the firmware's BinRAW decoder, which the app leaves out to save about 10 KB of RAM. In All sensors, Sub-GHz shows strength only (no decoding or auto-hop) for the same reason.

**Track** (Left on a signal's details): the sensor stays on that signal and the screen shows when it was last seen, how strong it was and a sightings graph. **OK** switches the sound: off, a beep per sighting, or **hot/cold** (ticks get faster and higher as the signal gets stronger, so you can walk toward it without watching the screen). Works for every sensor. Unknown (raw) IR and RFID signals have no identity, so tracking one watches for any unknown signal on that channel. Sub-GHz RAW recordings you made aren't tracked.

**Compass** (Right on Track, for every sensor): hold the Flipper in front of you and press **OK** to ping. Turn right, behind and left and ping each time. Your body blocks part of the signal, so the arrow points to the strongest side, relative to where you faced first. Walk that way and redo it to close in. Infrared, NFC and RFID don't report a strength, so each ping listens for 6 seconds and the side with the most sightings wins (IR needs a line of sight, so point the Flipper's IR window; NFC and RFID only reach a few centimetres).

## Hardware for the external sensors

- **ESP32 board** (WiFi devboard or any ESP32 with [Marauder](https://github.com/justcallmekoko/ESP32Marauder) firmware): pins 13 (TX) and 14 (RX), 5 V from pin 1 (the app switches 5 V on while it runs). Used for WiFi and Bluetooth.
- **nRF24L01+:** CE → pin 6 (B2), CSN → pin 4 (A4), SCK → pin 5, MOSI → pin 2, MISO → pin 3, VCC → pin 9 (3.3 V), GND → pin 8.
- **External CC1101:** the standard Flipper wiring, with the firmware's `cc1101_ext` driver.

If a board isn't connected, the app tells you what to connect instead of hanging.

## Bluetooth note

Bluetooth is listed as an external sensor: it needs an ESP32 board. The Flipper's own Bluetooth chip runs the **Light** radio stack, which can only advertise and accept connections (phone app, BLE keyboard/remote). It can't listen for other devices. The **full** stack adds a radio test mode that measures raw energy on the 40 BLE channels (no device names or addresses), but it isn't shipped with stock firmware, so the app doesn't use it.

## Build

```
ufbt                              # Momentum / Unleashed dev SDK
UFBT_HOME=~/.ufbt-ofw ufbt        # official firmware SDK
```

Ready builds are in `release/`.

## Screenshots

| | |
|---|---|
| ![menu](screenshots/1_menu.png) | ![all sensors](screenshots/2_all_sensors.png) |
| ![Sub-GHz grid](screenshots/3_subghz_grid.png) | ![focused scan](screenshots/4_detail.png) |
| ![signal list with a known signal](screenshots/5_signals.png) | ![fingerprint info](screenshots/6_signal_info.png) |
| ![watch mode with sensitivity slider](screenshots/7_watch.png) | ![actions](screenshots/8_actions.png) |
| ![session summary](screenshots/9_summary.png) | ![frequency list](screenshots/10_frequencies.png) |
| ![rfid](screenshots/11_rfid.png) | ![nfc](screenshots/12_nfc.png) |
| ![board help](screenshots/13_board_help.png) | ![about](screenshots/14_about.png) |
| ![splash](screenshots/0_splash.png) | |
