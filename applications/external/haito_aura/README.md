# [haito] aura

Flipper Zero app that shows the radio activity around you. A defensive RF hygiene scanner by [haito].

![aura v0.8 on a Flipper Zero with the AIO board V1.4, signal locator on 433.42 MHz](docs/aura-flipper.webp)

aura listens and displays. It shows where something is transmitting and how strong it is. It does not identify devices. The CC1101 and the NRF24 are used in receive mode only, and the Wi-Fi module asks the ESP32's Marauder firmware for an access point scan. aura never jams, replays or connects to anything.

**Status:** v0.9. Sub-GHz, 2.4 GHz, signal locator and Wi-Fi are tested on a Flipper Zero with Momentum firmware and an AIO V1.4 board. The interface is in English, German can be selected in the menu. Since v0.9 aura also builds for the official firmware. Bluetooth LE is planned.

## Modules

| Menu entry | What you see | Radio used | Status |
| --- | --- | --- | --- |
| Sub-GHz 433/868 | Activity on seven fixed frequencies, relative to a noise floor the app learns by itself. Header shows `quiet` or `active!`. | Internal CC1101 | Tested on a Flipper Zero |
| 2.4 GHz (NRF24) | Spectrum across 126 channels, 2400 to 2525 MHz, with markers for Wi-Fi channels 1, 6 and 11. | NRF24L01+ on the external SPI bus | Tested on a Flipper Zero with an AIO V1.4 board |
| Locator (Sub-GHz) | Signal locator for one frequency: large level bar with peak hold, value in dBm, vibration that pulses faster as the signal gets stronger, optional tone that rises in pitch. | Internal CC1101 | Tested on a Flipper Zero |
| Wi-Fi (ESP32) | List of access points with signal strength, strongest first, up to 24 networks. Six fit on screen; Up and Down scroll, the header shows the position (e.g. `3-8/8 networks`). | ESP32 with Marauder firmware over UART | Tested on a Flipper Zero with an AIO V1.4 board and with the official Wi-Fi devboard |
| Language | Switches the interface between English and German. The choice is saved on the SD card. | | |
| Info | Version and short notice | | |

### On a real device

<p>
<img src="docs/device/aura-apps.webp" width="49%" alt="App list on the Flipper Zero with [haito] aura and its icon selected">
<img src="docs/device/aura-menu.webp" width="49%" alt="aura main menu on a Flipper Zero with the AIO board V1.4">
<img src="docs/device/aura-subghz.webp" width="49%" alt="Sub-GHz scan, seven frequencies, status quiet">
<img src="docs/device/aura-peilen.webp" width="49%" alt="Signal locator on 433.42 MHz at -92 dBm">
<img src="docs/device/aura-wlan.webp" width="49%" alt="Wi-Fi list sorted by signal strength, network names blurred">
<img src="docs/device/aura-info.webp" width="49%" alt="aura info screen, v0.8, haito.ch">
</p>

App list, main menu, Sub-GHz scan, signal locator, Wi-Fi list and info screen. The photos show v0.8 with the German interface. The network names in the Wi-Fi photo are blurred.

### Details

- **Sub-GHz frequencies:** 433.42, 433.92, 434.42, 434.775, 868.35, 868.95 and 869.85 MHz. A frequency is flagged as active when it rises more than 8 dB above its learned noise floor.
- **2.4 GHz:** uses the NRF24's received power detector, one bit per channel. Each bar shows how often its channel was busy over the last few seconds, relative to the busiest channel; a fresh signal shows at once as a short bar. The detector only reports signals stronger than about -64 dBm, so the view shows transmitters close by, such as a phone or a router in the same room. Weaker signals and 5 GHz Wi-Fi do not appear. CE is on pin 6 (PB2). CSN is looked for on pin 4 (PA4) and pin 7 (PC3). On Momentum, aura starts with the pin set under GPIO > SPI NRF24; on the official firmware it starts with pin 4. If 5 V on GPIO is off, aura switches it on while scanning and off again afterwards. After switching it on, aura looks for the module for up to 600 ms, because the NRF24 needs time to start.
- **Locator:** Left and Right change the frequency, OK switches the tone on or off.
- **Wi-Fi:** sends `scanap` to the Marauder firmware at 115200 baud, on the UART set in Momentum or on pins 13 and 14 with the official firmware. The expansion module service is paused while aura uses the port. aura reads the `ESSID:` lines it returns and sends `stopscan` on exit. The signal strength is read from both output formats Marauder uses, including versions that send it as a raw byte. If no value can be read, aura shows `?`.

## Hardware

- Flipper Zero running [Momentum firmware](https://github.com/Next-Flip/Momentum-Firmware) or the [official firmware](https://github.com/flipperdevices/flipperzero-firmware). Tested on Momentum `mntm-011` (target 7, API 86.0). The code also builds against Momentum `mntm-012` (API 87.1) and the official release `1.5.1` (API 88.2). Use the build that matches the firmware on your Flipper, otherwise the app will not start.
- For the 2.4 GHz and Wi-Fi modules: an expansion board with an NRF24L01+ and an ESP32 running Marauder. Development uses an AIO V1.4 board. Its slide switch selects the module: set it to NRF24 (red LED) for 2.4 GHz and to ESP32 (green LED) for Wi-Fi. aura reminds you of this when it cannot find the module.
- The Wi-Fi module also works with the official Flipper Zero Wi-Fi devboard (ESP32-S2). It needs Marauder instead of the factory firmware; in Momentum, use GPIO > ESP > ESP Flasher > Quick Flash > Flipper WiFi Devboard > Marauder. Tested with Marauder v1.7.1. With the official firmware, the ESP Flasher app from the Flipper Apps Catalog can flash a Marauder build from the SD card.

The two Sub-GHz modules need no extra hardware.

## Build

Prebuilt `.fap` files for Momentum `mntm-011`, `mntm-012` and the official firmware `1.5.1` are on the [Releases page](https://github.com/alainszerdahelyi/haito-aura/releases/latest). Copy the one that matches your firmware to `SD Card/apps/Tools/`.

The app is a regular external app (`.fap`) and builds with [ufbt](https://github.com/flipperdevices/flipperzero-ufbt).

```sh
pip install ufbt

# official firmware, latest release
ufbt update

# or Momentum, here release mntm-011
curl -LO https://github.com/Next-Flip/Momentum-Firmware/releases/download/mntm-011/flipper-z-f7-sdk-mntm-011.zip
ufbt update --local=flipper-z-f7-sdk-mntm-011.zip --hw-target=f7

# in the project folder
ufbt
```

The result is `dist/haito_aura.fap`.

The firmware refuses apps built for an incompatible API version. If your Flipper runs a different release, use the SDK of that release. The source checks at build time whether the Momentum headers are present and uses the matching code path.

## Install

Copy `haito_aura.fap` to `apps/Tools/` on the Flipper's SD card, with qFlipper, the Flipper mobile app or a card reader. Then start it under **Apps → Tools → [haito] aura**.

### Helper scripts

Two small Python scripts copy and check the app over USB. They need `pyserial` and install it on first run. Close qFlipper first, otherwise the USB port is busy.

- `auto_flash.py` watches `haito_aura.fap` in the project folder and writes it to `/ext/apps/Tools/` each time the file changes. Copy the fresh build there first: `cp dist/haito_aura.fap .`
- `check.py` shows whether the app is on the SD card and lists `apps/Tools`.

## Files

| File | Purpose |
| --- | --- |
| `application.fam` | App manifest: id `haito_aura`, name, version, icon |
| `haito_aura.c` | The whole app |
| `haito_aura.png` | App icon, 10 × 10 px |
| `auto_flash.py`, `check.py` | Helper scripts, see above |
| `docs/changelog.md` | Changes per version |
| `docs/catalog.md` | Short description for the Flipper Apps Catalog |

## Roadmap

- Bluetooth LE module
- Log measurements to the SD card

## Responsible use

Use aura on your own premises and devices, or with the owner's permission. Radio and computer law differs from country to country. You are responsible for following the rules that apply where you use it.

## License

[MIT](LICENSE)

## About

Built by [Alain Szerdahelyi](https://alainsz.com) for [[haito]](https://haito.ch), Basel.

Flipper Zero is a trademark of Flipper Devices Inc. This project is not affiliated with Flipper Devices, the Momentum firmware or the Marauder project.
