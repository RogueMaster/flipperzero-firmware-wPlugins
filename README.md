# WildBoar Lab

<img src="docs/boar-mark.svg" alt="WildBoar Lab boar mark" width="96" height="96">

Electronics and receive-only Sub-GHz tools for Flipper Zero. See the [changelog](CHANGELOG.md) for the development history through 1.0.0.

## Tabs

WildBoar Lab opens on BoarCalc. The bottom bar shows the selected tab and its neighbors. Press Left or Right when the bar is selected, then press OK to use the tab. Press Back to select the bar again. In tabs without continuous tuning, hold Left or Right to switch directly. Radio and Scan keep the arrows for their own controls. Press Back from the bar to exit.

Radio remembers the last frequency, bandwidth, and sound mode on microSD. Scan remembers its source, threshold, and beep setting. Changes are saved when you leave either tab or quit normally. Radio and Scan start when you press OK. Returning to the bar stops reception or GPIO sampling.

| Tab | Module | Use |
| --- | --- | --- |
| Calc | BoarCalc | Ohm's law, DC power, frequency, wavelength, and MHz to kHz |
| Radio | BoarRF | Tune the built-in CC1101, read RSSI, log a reading, or save a channel |
| Scan | BoarScan | Scan presets, favorites, or a hardware band |
| Log | BoarLog | Browse manual and automatic readings and reopen a channel |
| Saved | BoarMemory | Open or delete up to eight saved frequency and bandwidth pairs |
| Guide | BoarBook | Browse electronics formulas and Sub-GHz notes |
| GPIO | BoarGPIO | Read DC voltage on GPIO pins with an ADC channel |

## Controls

- **BoarCalc.** Up and Down select a formula or field. OK edits or confirms. When editing, Left and Right select a digit, Up and Down change it, and Back cancels the edit. Select **Calculate** to get the result. Each formula keeps its confirmed values during the app session. Hold OK outside digit editing to clear the current formula.
- **BoarRF.** Left and Right tune in 25 kHz steps. Up and Down select the next higher or lower preset relative to the tuned frequency, with wraparound. Hold Up to switch between 270 and 650 kHz OOK bandwidths. An RSSI tone is on by default. OK cycles RSSI tone, OOK pulses, and mute. Hold Down to log a reading. Hold OK to save the channel.
- **BoarScan.** Left and Right select the scan source. Up and Down adjust the RSSI threshold. Scan beeps on a new hit by default. Hold Down to toggle the beep. Press OK to open the last hit in Radio. Hold OK to toggle automatic logging. Returning from Radio resumes the same scan at its previous position and keeps its hits and logging setting. Leaving the Scan tab ends the session. A new scan starts at the beginning of the last-used source with automatic logging off, including after restarting the app.
- **BoarLog and BoarMemory.** Up and Down browse records or slots. OK opens the channel in BoarRF. Return with Back. From BoarMemory, hold OK to delete the selected favorite.
- **BoarBook.** Left and Right turn pages.
- **BoarGPIO.** Left and Right select a pin while stopped. OK starts or stops sampling. Switching tabs stops sampling and keeps the selected pin and last reading for the current app session. Connect a common ground and keep the input within **0–2.048 V DC**. Supported ADC pins are 2, 3, 4, 7, 15, and 16.

## Radio and storage

The built-in CC1101 is used for reception in the 300–348, 387–464, and 779–928 MHz bands. Band scans step by 250 kHz with at least 120 ms on each point, so brief signals can fall between samples. The RSSI tone represents measured signal strength. OOK mode plays demodulated digital pulses. Analog voice and broadcast FM are outside the current scope.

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
5. Compare BoarGPIO against a known DC input within its ADC range. Verify that switching tabs stops sampling.
6. Capture the tab bar and representative module screens using qFlipper.

## License

[MIT](LICENSE)
