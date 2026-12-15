# WildBoar Lab

Electronics and receive-only radio tools for Flipper Zero. On-device controls and documentation are in English.

[Download](https://github.com/WildBoar-Lab/WildBoar-Lab/releases/latest) · [Install from WildBoar Hub](https://wildboar-lab.github.io/WildBoar-Hub/apps/wildboar-lab#downloads) · [Changelog](CHANGELOG.md) · [Formulas and technical notes](docs/technical-guide.md)

## Install or update

Pick the FAP for your firmware. Version 1.0.2 has builds for Official Firmware 1.5.1 (API 88.2) and Momentum mntm-012 (API 87.1). Use **Install via USB** on WildBoar Hub or copy the FAP to `apps/Tools/wildboar_lab.fap` with qFlipper. Your log, favorites and settings are in `apps_data/wildboar_lab/`. Keep that directory when updating or moving to a different card.

## Controls

Left and Right select a tab on the bottom bar. OK enters it. Back returns to the bar, and Back from the bar exits.

| Tab | What to do |
| --- | --- |
| Calc | Select a formula or input with Up/Down. OK edits or confirms. While editing, Left/Right select a digit. Select **Calculate** for the result. |
| Radio | OK starts Sub-GHz reception. Left/Right tune in 25 kHz steps, Up/Down jump between presets. Hold Up for squelch and bandwidth, hold Down to log, or hold OK to save. Short OK cycles RSSI tone, OOK pulses and mute. |
| Scan | Left/Right select presets, favorites, or a band. Up/Down set the threshold. OK opens the last hit in Radio. Back resumes that scan. Hold OK toggles automatic logging and hold Down toggles the beep. |
| Log / Saved | Up/Down browse. OK reopens a channel in Radio. In Log, hold OK to filter by the selected entry’s exact frequency or clear that filter. In Saved, hold OK to delete the selected favorite. |
| Guide | Left/Right turn pages. |
| GPIO | Choose an ADC pin (2, 3, 4, 7, 15 or 16). Connect the signal and common ground. Keep the input within **0–2.048 V DC**. Press OK and confirm with OK. Stopping, changing pins, or leaving the tab clears confirmation. |

The built-in CC1101 shows Sub-GHz signal strength and can play an RSSI tone or digital OOK pulses. Hold Up in Radio for **Gate** settings. Left/Right change the threshold, OK toggles between squelch and always open, and Up switches bandwidth. Back returns to tuning. The default gate opens at −85 dBm and closes at −90 dBm. The Scan threshold is separate. Broadcast FM uses separate hardware.

## Broadcast FM with an external receiver

The FAP includes an RDA5807M driver. It expects chip ID `0x5804`, a 32.768 kHz reference and 3.3 V I²C. The driver has been tested with a simulated tuner. Reception and audio still need a bench test on a physical breakout.

### Build an adapter

Use an assembled **RDA5807M RRD-102 V2.0** tuner board with its reference clock, an FM antenna, and a powered speaker or amplifier with a stereo line input. Fit the tuner board to a breakout or perfboard and connect four wires to the Flipper header:

| Flipper Zero | Tuner board |
| --- | --- |
| Pin 9, 3.3 V | VCC, on a board rated for 3.3 V |
| GND | GND |
| Pin 15, PC1 | SDA / SDIO |
| Pin 16, PC0 | SCL / SCLK |

Wire with power disconnected. Check the board's pinout and pull-ups first. If pull-ups are missing, add one **4.7 kΩ** resistor from SDA to 3.3 V and one from SCL to 3.3 V. Leave Flipper's 5 V pin and the tuner board's L/R outputs off the GPIO. Use the module's headphone jack if fitted. For a board with only L/R pads, wire the audio and audio ground to a powered amplifier's line input using the coupling circuit in the module documentation. Use continuity mode to check for shorts between VCC and GND before plugging in. See the [Flipper pinout](https://docs.flipper.net/zero/gpio-and-modules) and [RDA5807M datasheet and application circuit](https://robu-prod-media.s3.ap-south-1.amazonaws.com/uploads/2017/09/RDA5807M_datasheet_v1.1.pdf).

### Buy a module

- **With headphone jack.** [Electrokit RDA5807M FM Receiver I²C](https://www.electrokit.com/en/rda5807m-fm-mottagare-i2c) is listed with a headphone output and a 3.3–5 V supply range. For Flipper use 3.3 V and verify that the board's SDA/SCL pull-ups are also at 3.3 V. [Seeed Grove I²C FM Receiver v1.1](https://wiki.seeedstudio.com/Grove-I2C_FM_Receiver_v1.1/) documents another RDA5807M board with a 3.5 mm jack and a Grove connector. Use a Grove-to-female jumper cable and match the pin labels.
- **For soldering.** [QKits CH-RRD102](https://store.qkits.com/fm-radio-module.html) and [RCL ABRM331](https://rcl.lt/en/products/abrm331-fm-stereo-radio-module-rda5807m-rrd102-v2-0) list assembled 2.7–3.6 V RRD-102 V2.0 tuner boards. Add the wiring, antenna and audio connection described above.

These are off-the-shelf tuner boards that require an adapter or jumper wires. Their specifications match the driver's design requirements. Confirm the actual IC and pinout before ordering. Physical compatibility with WildBoar Lab has yet to be verified.

[Si4703](https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/data-sheets/Si4702-03-C19.pdf) is an FM/RDS option for a future driver. [Si4732 and Si4735](https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/application-notes/AN332.pdf) can also cover AM and shortwave with the appropriate board and antennas. The current FAP drives RDA5807M only.

### Tune a station

Highlight **Radio** on the tab bar, hold **OK**, then press **OK** to detect the module. Left/Right tune 87.5–108.0 MHz in 100 kHz steps. Hold Left/Right to seek in that direction. Press OK during a seek to cancel it. Up/Down adjust volume. Press OK to open Presets, select one of four slots with Left/Right, press OK to tune it, or hold OK to save the current station. Down leaves Presets. Back stops the tuner. The last frequency and volume are restored on reconnect. Listen from the external audio output. This build uses 50 µs de-emphasis. Disconnect the FM board before using ADC pins 15 or 16.

## Build and test

Use [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) with the SDK for your firmware.

```sh
ufbt
sh tests/run.sh
```

The build writes `dist/wildboar_lab.fap`. Run `ufbt launch` to install it on a connected Flipper. To check a release on hardware, test Scan → Radio, USB upgrade with saved data present, GPIO with a known DC voltage, and FM with a known station.

[MIT License](LICENSE)
