# WildBoar Lab

<img src="docs/boar-mark.svg" alt="WildBoar Lab boar mark" width="96" height="96">

Electronics and receive-only Sub-GHz tools for Flipper Zero.

## Tabs

WildBoar Lab opens on BoarCalc. The bottom bar shows the selected tab and its neighbors. Press Left or Right when the bar is selected, then press OK to use the tab. From a tab's main screen, hold Left or Right to switch directly, or press Back to select the bar again. Press Back from the bar to exit.

Radio and Scan start when you press OK. Returning to the bar stops reception or GPIO sampling.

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

- **BoarCalc.** Up and Down select a formula or field. OK edits or confirms. When editing, Left and Right select a digit, Up and Down change it, and Back cancels the edit. Select **Calculate** to get the result.
- **BoarRF.** Left and Right tune in 25 kHz steps. Up and Down cycle presets. Hold Up to switch between 270 and 650 kHz OOK bandwidths. Hold Down to toggle OOK pulse audio. OK logs a reading. Hold OK to save the channel.
- **BoarScan.** Left and Right select the scan source. Up and Down adjust the RSSI threshold. OK toggles automatic logging. Hold OK to open the last hit in BoarRF. Returning from BoarRF restarts the scan with automatic logging off.
- **BoarLog and BoarMemory.** Up and Down browse records or slots. OK opens the channel in BoarRF. Return with Back. From BoarMemory, hold OK to delete the selected favorite.
- **BoarBook.** Left and Right turn pages.
- **BoarGPIO.** Left and Right select a pin while stopped. OK starts or stops sampling. Connect a common ground and keep the input within **0–2.048 V DC**. Supported ADC pins are 2, 3, 4, 7, 15, and 16.

## Radio and storage

The built-in CC1101 is used for reception in the 300–348, 387–464, and 779–928 MHz bands. Band scans step by 250 kHz with at least 120 ms on each point, so brief signals can fall between samples. The speaker monitor plays OOK pulses. Analog voice and broadcast FM are outside the current scope.

Logs and favorites are stored on microSD in `apps_data/wildboar_lab/`. The CSV records device-local time, frequency in Hz, RSSI in dBm, source (`M` manual or `A` automatic), and bandwidth (`N` 270 kHz or `W` 650 kHz).

## Build and install

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt), then use the SDK that matches the firmware on the device.

```sh
ufbt update --channel release
ufbt
ufbt launch
```

The build writes `dist/wildboar_lab.fap`. On the device, `ufbt launch` installs it at `/ext/apps/Tools/wildboar_lab.fap`. GitHub Actions builds separate packages for the official release and development SDKs and for Momentum mntm-012.

## Test

Run the host checks with:

```sh
sh tests/run.sh
```

Before publishing, check the following on a Flipper Zero with the official firmware:

1. Launch the app and confirm the bottom bar shows the active tab and its neighbors. Switch through all seven tabs in both directions. Check wraparound, the hold shortcuts, and Back before exiting.
2. Calculate 2 A × 6 ohm and confirm 12 V. Open the zero-resistance error and check that the corresponding input field is selected.
3. Select Radio or Scan and confirm that reception starts only after pressing OK. Switch away while active. Reopen them, then exit and verify that the firmware's Sub-GHz app can use the radio.
4. Resume from a scan hit, log entry, and favorite. Verify navigation, OOK pulse audio, and SD persistence after a restart.
5. Compare BoarGPIO against a known DC input within its ADC range. Verify that switching tabs stops sampling.
6. Capture the tab bar and representative module screens using qFlipper.

## License

[MIT](LICENSE)
