# ACRES Guardian

ACRES Guardian is an ACRES NYC app: a free defensive scanner for Flipper Zero. One clean menu checks your surroundings for radio gear that can track you, read your cards or interfere with your devices.

**Welcome all. World peace.**

Designed and developed solely by H.E. Alex Judah (Alex Ben Judah). With thanks to HaShem, the Higher Power. Contact: master@acresnyc.net

## Menu

1. **Quick Sweep (start here):** one press checks Sub-GHz, NFC readers, 125 kHz readers and infrared in about 18 seconds, then shows what it checked. Cameras use Wi-Fi or Bluetooth, so the phone sweep or the Wi-Fi board covers them.
2. **Bug Sweep: all bands:** steps through 300-348, 387-464 and 779-928 MHz in 0.5 MHz steps, lists signals that stay on nearly all the time (like a hidden audio bug), and locks onto the strongest with a hotter-colder bar and clicks. AM and FM broadcast are outside the Flipper's radio.
3. **Sub-GHz Monitor:** live signal bars on 12 bands. Americas: 300, 303.875, 310, 315, 318, 390, 418, 433.92, 434.42, 868.35, 915, 925 MHz. Europe/UK: 315, 390, 433.075, 433.42, 433.92, 434.42, 434.775, 446, 868, 868.35, 868.95, 869.85 MHz. Uses an external CC1101 module when one is plugged in. Alerts on a strong signal and on a possible jammer (many bands loud at once for several seconds).
4. **NFC Reader Detect:** alerts when a 13.56 MHz reader field is near the Flipper's back.
5. **125kHz Reader Detect:** alerts when a 125 kHz (RFID) reader field is near, and shows its frequency.
6. **Check My NFC Card:** hold your own card to the Flipper to see which card types answer. Read only, nothing is saved or copied.
7. **IR Watch:** shows infrared remote control signals (protocol, address, command).
8. **Wi-Fi, BT & Camera:** needs an ESP32 board running Marauder on the GPIO header, or an ESP32-CAM with the sketch in `camera_board/`.
   - Check board, Wi-Fi networks, Deauth attack alarm, Pwnagotchi detector, Drone Remote ID, Phones looking for Wi-Fi, Wi-Fi beacons (new APs)
   - AirTag trackers, Smart glasses (Meta), Card skimmers (BT), Flock cameras, Other Flippers, All Bluetooth
   - Camera board motion: an AI-Thinker ESP32-CAM running `camera_board/guardian_camera.ino`. Wiring: 5V to pin 1, GND to pin 8, camera U0T to pin 14 (RX), camera U0R to pin 13 (TX). Motion alerts, vibrates and logs; snapshots stay on the camera's SD card. Not yet tried on real hardware.
9. **GPIO & 5V Power:** live level of the 8 GPIO pins (read only, pull-down) and a 5V power switch. Pins and power go back to how they were when you leave.
10. **Findings Log / Clear Findings Log:** every alert is saved with date and time to `/ext/apps_data/acres_guardian/findings.log`. Log lines stay in English so the phone companion can read them.
11. **Settings & Language:** Language (English, Espanol, Francais, Portugues), Region (Americas, or Europe/UK with 433.075-434.775, PMR446 and 868 MHz channels and EU band names) and Alerts (buzz+light, light only, silent). Saved to `/ext/apps_data/acres_guardian/settings.txt`.
12. **Help & Limits** and **About**.

## Hardware notes

- The Flipper's own Bluetooth radio can't scan in official firmware, so the Bluetooth tools need an ESP32 board with Bluetooth (for example a classic ESP32 or ESP32-S3 board) running a current Marauder build.
- The official Wi-Fi Devboard is an ESP32-S2. It covers the Wi-Fi tools only, and the Bluetooth tools show "Bluetooth not supported".
- The IR receiver sees remote control signals. It does not see the infrared lights on security cameras.
- A detection is a hint, not proof.

## Defensive use only

Radio sweeps passively listen for signals. The NFC card check polls the card and reports its type without writing to it. Use it on your own surroundings and your own gear, and follow your local laws.

## Build

With [uFBT](https://github.com/flipperdevices/flipperzero-ufbt):

```
python3 -m pip install --upgrade ufbt
ufbt update --channel=release
ufbt
```

The app is in `dist/acres_guardian.fap`. Copy it to `SD Card/apps/Tools/` with qFlipper or the Flipper mobile app, or run `ufbt launch` with the Flipper plugged in.

## Author settings

`ag_config.h` holds two author settings, both on in this build:

- `AG_CONTACT_EMAIL` adds the author's contact email to the About screen.
- `AG_FACE_SPLASH` shows the author's photo on the splash screen. In the [upstream source checkout](https://github.com/thelandboss/acres_guardian), make the picture with `python3 tools/make_face_splash.py photo.jpg`, which writes `images/face_56x64.png` (1-bit, 56x64) and a preview in `images-preview/`.

## License

MIT. See `LICENSE`. Free, made to help people protect themselves.
