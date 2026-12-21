# ACRES Guardian

An ACRES NYC app: a free, listen-only defense scanner for Flipper Zero. One clean menu checks your surroundings for radio gear that can track you, read your cards or interfere with your devices.

**Welcome all. World peace.**

## What it does

- **Quick Sweep (start here):** one press checks Sub-GHz, NFC readers, 125 kHz readers and infrared in about 18 seconds, and shows what it checked.
- **Bug Sweep: all bands:** steps through every band the radio can hear (300-348, 387-464 and 779-928 MHz) and lists signals that stay on, like a hidden audio bug. Cell towers, radio towers and meters are labeled and don't raise an alert, and you can mark a signal as yours. Press OK to lock on and follow the hotter-colder bar.
- **Sentry Mode:** leave the Flipper in a room. It learns what's normally on, then logs and buzzes for any new always-on signal while you're out.
- **Spectrum:** a live picture of every band the radio hears, with peak marks.
- **Car Check:** with every phone off, listens on the bands phones and cellular GPS trackers send on, to help find a hidden tracker in a car.
- **Sub-GHz Monitor:** live signal strength on 12 common bands for your region (Americas or Europe/UK), with a possible jamming alert.
- **NFC Reader Detect and 125kHz Reader Detect:** alerts you when a card reader field is close, which helps you spot hidden readers.
- **Check My NFC Card:** checks your own cards one at a time, says when each one is done and how easy its card type is to copy. Read only.
- **Sleeve Test:** reads your own card bare, then inside your sleeve or wallet, and tells you whether it really blocks. Read only.
- **IR Watch:** shows infrared remote control signals around you.
- **Wi-Fi and BT Board:** with an ESP32 board running Marauder, finds Wi-Fi networks, new access points, phones looking for Wi-Fi, deauth attacks, Pwnagotchis, drone Remote ID, AirTag style trackers, Meta smart glasses, Bluetooth card skimmers, Flock cameras and other Flippers.
- **Camera board motion:** with an ESP32-CAM running the free Guardian camera sketch (included), alerts, vibrates and logs when the camera sees motion, and saves snapshots to the camera's own SD card. For watching your own space only.
- **GPIO and 5V Power:** shows pin levels and switches 5V power for add-on boards.
- **Findings Log:** every alert is time stamped and saved to the SD card.
- **Settings & Language:** English, Spanish, French or Portuguese; Region (Americas or Europe/UK) picks the Sub-GHz channels and band names for where you are; Alerts can buzz and light, light only, or stay silent for a quiet sweep.

## Companion app

The free ACRES NYC Guardian companion (Android, and Chrome or Edge on a computer) mirrors the Flipper's screen, sends files and AI-written scripts you review first, and adds a device map, find my devices, protect mode, hidden camera and card skimmer checks, all listen only.

## Good to know

- The Bluetooth tools need an ESP32 board with Bluetooth running Marauder. The official Wi-Fi Devboard (ESP32-S2) covers the Wi-Fi tools only.
- Official Flipper firmware does not let apps scan Bluetooth with the Flipper's own radio.
- A detection is a hint, not proof. Check before you act on it.

## Defensive use only

ACRES Guardian never transmits, jams, spoofs, clones, emulates or attacks. Use it on your own surroundings and your own gear, and follow your local laws.

## Credits

Designed and developed solely by H.E. Alex Judah (Alex Ben Judah). With thanks to HaShem, the Higher Power. Free and open source under the MIT license, made to help people protect themselves. Contact: master@acresnyc.net
