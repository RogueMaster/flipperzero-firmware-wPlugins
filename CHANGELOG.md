# WildBoar Lab changelog

The pre-1.0 entries include local development builds. The Flipper application manifest stores the major and minor version.

## 1.0.2

- Seek FM stations in either direction on RDA5807M, save four presets, and restore the last tuned frequency and volume from microSD.
- Adjust Sub-GHz squelch from Radio or switch to always-open audio. Save the gate settings independently from scanner settings.
- Filter BoarLog by the selected reading’s exact frequency and open a matching reading directly in Radio.

## 1.0.1

- Add External FM tuning and volume control for an RDA5807M breakout. Audio uses the module output.
- Require a connection confirmation before sampling GPIO and clear it on stop, pin change, or exit.

- Gate RSSI tones and OOK audio with a 5 dB hysteresis window, and silence the previous channel immediately when retuning.
- Show whether Radio audio is gated or open. Add BoarBook pages on RF sound, dBm, and ADC inputs.
- Document the calculation units, signal path, scan timing, and storage formats with worked examples.

## 0.1.0

- Added a launch screen, pixel boar, and a menu for BoarCalc.
- Added seven operations for Ohm's law, DC power, free-space frequency and wavelength, and MHz-to-kHz conversion.
- Saved the last selected formula on microSD. Added builds for Momentum and official firmware.

## 0.1.1

- Put both calculator fields and Calculate on one screen.
- Highlighted the active digit, hid leading zeroes, and added undo for the current field. Results could be reopened for editing.

## 0.2.0

- Added BoarRF with receive-only tuning and RSSI monitoring on the built-in CC1101.
- Added BoarScan with six preset channels and an adjustable RSSI threshold.
- Added BoarLog for manual and automatic CSV records, BoarMemory for eight favorites, and BoarBook with six reference pages.
- Returned calculator errors to the relevant input field and added formula tests to CI.

## 0.3.0

- Added BoarGPIO for DC voltage readings on supported ADC pins, with session minimum and maximum.
- Added optional audio for OOK pulses and scanning of saved channels with their selected bandwidths.

## 0.4.0

- Added scans across the three built-in CC1101 bands on a 250 kHz grid, with progress on screen.
- Added host checks for the scanner, journal, favorites, and ADC. CI packaging gained SHA-256 checksums.

## 0.5.0

- Opened scan hits, log entries, and favorites directly in Radio.
- Returned to the original scan mode, log entry, or favorite when leaving Radio.
- Prepared the English description and release notes for Flipper Apps Catalog.

## 0.6.0

- Opened directly to Calc with seven tabs. Removed the splash screen.
- Rewrote the README in English, added the MIT license, and updated the boar logo and Flipper icon.
- Added tab navigation tests and scheduled sampling by deadline.

## 0.7.0

- Moved navigation to the bottom tab bar and added held-arrow shortcuts.
- Started Radio and Scan only after pressing OK. Returning to the tab bar stopped radio reception or GPIO sampling.
- Published both firmware builds on GitHub and prepared the catalog submission with original qFlipper screenshots.

## 0.8.0

- Kept held arrows in Radio for tuning and in Scan for its own controls.
- Enabled an RSSI tone in Radio and a short beep on new scan hits by default. Added audio mode switching.
- Made a short OK in Scan open the last hit on the Radio tab.

## 0.9.0

- Resumed scans at the previous position after opening a hit in Radio, preserving findings and the logging setting.
- Kept the selected GPIO pin and last reading across tab changes.
- Stopped redrawing unchanged RSSI and GPIO readings. Moved radio and SD operations outside the drawing lock.

## 0.10.0

- Kept damaged journal entries browsable while validating channels before opening them in Radio.
- Deferred loading favorites until the first tab that uses them.
- Added a scripted host test that visits all seven tabs and checks drawing coordinates on the 128×64 canvas.

## 1.0.0

- Kept the scanner's detection state when toggling automatic logging, so an active signal does not get counted or beep again solely because logging was enabled.
- Added journal position and total count. Repeated scrolling at the oldest entry no longer reopens the SD file.
- Kept the selected journal record and total count consistent when a new reading is logged from its Radio view.
- Preserved legacy calculator selections, favorites, and journal data across FAP updates. Protected unreadable favorite slots from being overwritten.
- Reserved input queue capacity for button presses when held arrows generate repeats.
- Released radio and speaker ownership on input queue failure. A failed partial favorite save can be retried in the same slot.
- Select the next radio preset relative to the tuned frequency, including after manual tuning or opening a saved channel.
- Reuse a fixed decimal place table for calculator drawing and editing.
- Keep calculator values per formula for the app session. Hold OK outside digit editing to clear a formula.
- Keep the previous scan source across tab changes. A new scan still starts with automatic logging off.
- Save the last Radio frequency, bandwidth, and sound mode on microSD. Save the Scan source, threshold, and beep preference. Automatic logging stays off after restarting.
- Added a sweep progress bar, a tuning indicator, and aligned GPIO minimum and maximum readings.
- Limited background screen updates to one per 180 ms at most, while keeping input, sampling and audio on their existing schedules.
