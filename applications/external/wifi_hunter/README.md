# WiFi Hunter

Find a WiFi network, device or rogue hotspot by walking toward its signal. Pick a target and walk: the screen shows FAR, NEAR, CLOSE or HERE, a short signal graph and your best reading, and the LED and clicks speed up as you get closer. It also watches for WiFi attacks (deauth floods, evil twins of your network, WiFi Pineapples, fake hotspots, beacon spam, WPA3 floods and Pwnagotchis), logs them to the SD card, and can lead you to the radio behind them.

## What you need

- Flipper Zero on the latest official firmware
- Flipper WiFi Dev Board running ESP32 Marauder

## How to use

1. Plug the WiFi Dev Board into the Flipper's top pins.
2. Open Apps → GPIO → WiFi Hunter and wait for the board check.
3. Choose **Find something**, pick a network or device, press OK and start walking.
4. Or choose **Watch for attacks** and leave it running.

## What it does

- **Find something**: scans for 15 seconds, then lists networks, devices (with maker and kind, e.g. camera, printer, phone/laptop), cameras and rogue hotspots. OK starts tracking, → shows details. Each new scan adds to the lists: what was heard again gets its new signal, and what wasn't stays for 10 minutes, shown with how long ago it was seen (e.g. 3m). Scan again a few times to catch quiet devices.
- **Track**: FAR / NEAR / CLOSE / HERE, signal in dBm, a meter, a short graph and your best reading (OK resets it). The LED blinks and the speaker clicks faster as you get closer; a short buzz when you reach HERE.
- **Watch for attacks**: tick what to listen for: deauth floods, evil twins of your WiFi, WiFi Pineapples, fake hotspots (one radio, many names), beacon spam, WPA3 floods and Pwnagotchis. One kind gets the board full time; several take turns (2, 5 or 15 s, Settings), with deauth every other turn. An alarm buzzes, shows what was heard and is saved to apps_data/wifi_hunter/attacks.log on the SD card. Most alarms can turn into a hunt for the radio behind them.
- **Your WiFi** (Settings): pick your network once so evil twins can be told apart from your own access points. If you have a second access point, press → (Mine) on its alarm.

While watching, the app turns on Marauder's channel hopping and puts the setting back as it found it when you leave.

## Limits

- It measures signal strength, not direction. Turn slowly in place: the reading drops when your body is between you and the target.
- A device must transmit to be heard. Busy devices track smoothly; idle ones update slowly.
- Deauth frames carry a faked sender, so the attacker can't be named; the hunt follows the signal of the frames instead.
- WPA3 floods and Pwnagotchis are reported but can't be hunted: Marauder gives no signal reading for them.
- 2.4 GHz WiFi only. No Bluetooth: the WiFi Dev Board has none, and the Flipper's own Bluetooth can't scan.

Listen only. Use it on networks and devices you own or have permission to check.

How to build, test and extend the app is described in docs/DEVELOPMENT.md in the source repository.
