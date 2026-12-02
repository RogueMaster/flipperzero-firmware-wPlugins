# WildBoar Lab

<img src="docs/boar-mark.svg" alt="WildBoar Lab boar mark" width="96" height="96">

Electronics and receive-only radio tools for Flipper Zero. See the [changelog](CHANGELOG.md) for the development history through 1.0.0.

## Tabs

WildBoar Lab opens on BoarCalc. The bottom bar shows the selected tab and its neighbors. Press Left or Right when the bar is selected, then press OK to use the tab. Press Back to select the bar again. In tabs without continuous tuning, hold Left or Right to switch directly. Radio and Scan keep the arrows for their own controls. Press Back from the bar to exit.

Radio remembers the last frequency, bandwidth, and sound mode on microSD. Scan remembers its source, threshold, and beep setting. Changes are saved when you leave either tab or quit normally. Radio and Scan start when you press OK. Returning to the bar stops reception or GPIO sampling.

| Tab | Module | Use |
| --- | --- | --- |
| Calc | BoarCalc | Ohm's law, DC power, frequency, wavelength, and MHz to kHz |
| Radio | BoarRF | Monitor Sub-GHz signals or tune broadcast FM with an external RDA5807M |
| Scan | BoarScan | Scan presets, favorites, or a hardware band |
| Log | BoarLog | Browse manual and automatic readings and reopen a channel |
| Saved | BoarMemory | Open or delete up to eight saved frequency and bandwidth pairs |
| Guide | BoarBook | Browse electronics formulas and Sub-GHz notes |
| GPIO | BoarGPIO | Read DC voltage on GPIO pins with an ADC channel |

## Controls

- **BoarCalc.** Up and Down select a formula or field. OK edits or confirms. When editing, Left and Right select a digit, Up and Down change it, and Back cancels the edit. Select **Calculate** to get the result. Each formula keeps its confirmed values during the app session. Hold OK outside digit editing to clear the current formula.
- **BoarRF.** Left and Right tune in 25 kHz steps. Up and Down select the next higher or lower preset relative to the tuned frequency, with wraparound. Hold Up to switch between 270 and 650 kHz OOK bandwidths. An RSSI tone is selected by default and stays silent below the radio gate. OK cycles RSSI tone, OOK pulses, and mute. Hold Down to log a reading. Hold OK to save the channel.
- **BoarScan.** Left and Right select the scan source. Up and Down adjust the RSSI threshold. Scan beeps on a new hit by default. Hold Down to toggle the beep. Press OK to open the last hit in Radio. Hold OK to toggle automatic logging. Returning from Radio resumes the same scan at its previous position and keeps its hits and logging setting. Leaving the Scan tab ends the session. A new scan starts at the beginning of the last-used source with automatic logging off, including after restarting the app.
- **BoarLog and BoarMemory.** Up and Down browse records or slots. OK opens the channel in BoarRF. Return with Back. From BoarMemory, hold OK to delete the selected favorite.
- **BoarBook.** Left and Right turn pages.
- **BoarGPIO.** Left and Right select a pin while stopped. The tab displays **Needs connection** until you press OK and confirm the wiring with a second OK. OK stops sampling and clears the confirmation. Changing pins or leaving the tab also clears confirmation. A floating ADC input cannot reliably indicate whether a wire is connected. Connect a common ground and keep the input within **0–2.048 V DC**. Supported ADC pins are 2, 3, 4, 7, 15, and 16.

## Broadcast FM with an external receiver

WildBoar Lab includes a driver for **RDA5807M (chip ID 0x5804)**. Use a 3.3 V breakout with a 32.768 kHz reference, an FM antenna connection and a usable audio output. Disconnect power before wiring. Check the board's pinout and verify that its I²C pull-ups are tied to 3.3 V.

| Flipper Zero header | RDA5807M breakout |
| --- | --- |
| Pin 9 (3.3 V) | 3.3 V supply, if specified by the breakout |
| GND | GND |
| Pin 15 (PC1, SDA) | SDA |
| Pin 16 (PC0, SCL) | SCL |

Connect the board's antenna as specified by its manufacturer. Listen from the breakout's headphone jack if it has one, or connect its L/R audio outputs to an appropriate audio input or amplifier. Keep the analog audio output off the Flipper GPIO. The built-in speaker remains reserved for the Sub-GHz monitor.

Select **Radio** on the bottom bar and hold **OK** to open **External FM**. Press **OK** to detect the module. **Left / Right** tune 87.5–108.0 MHz in 100 kHz steps, **Up / Down** change volume, and **Back** stops the tuner and returns to Radio. This version uses 50 µs de-emphasis. The receiver status is a signal indicator; tuning is manual.

| Receiver | Use | WildBoar Lab support |
| --- | --- | --- |
| RDA5807M | Broadcast FM with stereo audio output | Driver included. Bench validation on a physical breakout is pending. |
| Si4703 | Broadcast FM and RDS | Candidate. Requires a separate driver and board-specific reset wiring. |
| Si4732-A10 / Si4735-D60 | Broadcast FM and AM/SW/LW with a suitable antenna | Candidate. Requires a separate driver and receiver-specific wiring. |

See the [technical guide](docs/technical-guide.md) for the receiver sources and the signal path. Remove the module before using PC0 or PC1 as ADC inputs.

## Radio and storage

The built-in CC1101 is used for reception in the 300–348, 387–464, and 779–928 MHz bands. Band scans step by 250 kHz with at least 120 ms on each point, so brief signals can fall between samples. The RSSI tone represents measured signal strength. OOK mode plays demodulated digital pulses. The audio gate opens at −85 dBm and closes at −90 dBm. Retuning closes it immediately. RSSI remains visible while sound is gated. A strong signal can come from interference or an unmodulated carrier. The built-in CC1101 receives digital Sub-GHz signals. Analog voice and broadcast FM require different receiver hardware.

See the [technical guide](docs/technical-guide.md) for worked calculator examples, RX timing, audio modes, and ADC conversion.

The journal checks each record before it can reopen a channel. Damaged records can be passed with Up and Down. Logs and favorites are stored on microSD in `apps_data/wildboar_lab/`. The CSV records device-local time, frequency in Hz, RSSI in dBm, source (`M` manual or `A` automatic), and bandwidth (`N` 270 kHz or `W` 650 kHz).

## Updating

Replace the existing FAP in the same SD card's `apps/Tools` directory. The app ID and `apps_data/wildboar_lab/` directory stay the same across versions. Saved frequencies and bandwidths, CSV journal entries, and the last selected calculator formula from earlier versions are read in place. Copy that data directory separately if you move to a different microSD card.

The storage formats are versioned independently of the app. Formula IDs are stable. Favorites use a four-byte little-endian word with the bandwidth in bit 31, and the v1 journal uses fixed-width CSV records. Radio and Scan settings are stored separately in `radio_settings.v1`. A future incompatible format should use a new filename and keep the old file until migration succeeds.

## Build and install

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt), then use the SDK that matches the firmware on the device.

```sh
ufbt update --channel release
ufbt
ufbt launch
```

The build writes `dist/wildboar_lab.fap`. On the device, `ufbt launch` installs it at `/ext/apps/Tools/wildboar_lab.fap`. GitHub Actions builds separate packages for the official release and development SDKs and for Momentum mntm-012.

## Test

The host suite checks that background redraws are limited while RSSI is still sampled on schedule. The scripted session covers all seven tabs and validates drawing coordinates on a simulated 128×64 screen. Run it with the following command.

```sh
sh tests/run.sh
```

Before publishing, check the following on a Flipper Zero with the official firmware:

1. Launch the app and confirm the bottom bar shows the active tab and its neighbors. Switch through all seven tabs in both directions. Check wraparound, hold shortcuts, and Back before exiting. Hold a tuning arrow and press Back to verify that the app still leaves Radio. Hold Left and Right in Radio and verify that the frequency keeps changing within that tab.
2. Calculate 2 A × 6 ohm and confirm 12 V. Open the zero-resistance error and check that the corresponding input field is selected.
3. Select Radio or Scan and confirm that reception starts only after pressing OK. Switch away while active. Reopen them, then exit and verify that the firmware's Sub-GHz app can use the radio.
4. Wait for a scan hit, confirm the beep, then press OK to open its frequency in Radio. Check RSSI tone, OOK mode, mute, manual logging, and SD persistence after a restart.
5. Check that GPIO prompts for a connection before reading. Confirm the wiring and compare the ADC with a known DC input. Check that switching tabs disarms it.
6. Connect an RDA5807M, open External FM, tune a known station and check the module output, volume, and shutdown on Back. Test again with the module disconnected.

## License

[MIT](LICENSE)
