# 70cm Funkalarm

Get a visual and vibration alert when activity rises above the measured noise on a 70 cm or analog PMR446 frequency. Monitor a single channel or hop through a list of up to 32 frequencies using the built-in Sub-GHz receiver. An alert flashes the green LED twice, vibrates once, and records the frequency, RSSI, and time of the last hit on screen.

## Getting started

1. Use **Frequencies** to configure your channels. Press **OK** to select a channel for single-channel monitoring, **Right** to edit it, or **Left** to delete it. The default is 433.500 MHz. **Add PMR446 channels** adds each of the 16 analog frequencies that is missing from the list.
2. Select **Measure quiet channels** while the configured channels are idle. This establishes a noise reference for each channel. Recalibrate when your location changes.
3. Use **Mode** to choose single-channel monitoring or hopping. Set **Threshold** with **Left** and **Right**. It defaults to 10 dB above the measured noise.
4. Choose **Start**. The scan shows current RSSI and the difference from the noise reference, marked **D**. The last hit shows the date and time from the Flipper's clock.

## Scan controls

- **Right** switches between automatic and always-on display backlight. An outlined sun with **A** means automatic. A filled sun means always on.
- **OK** clears the last hit. Hold **OK** while a hit is visible to remeasure the noise on that frequency. Do this after the channel goes quiet. The scan resumes after one second of measurement. **Back** cancels the measurement.
- **Back** stops an active scan and restores automatic backlight.

## Reception and storage

The built-in CC1101 measures power across a filter about 58 kHz wide. Strong nearby channels can trigger an alert. Hopping visits frequencies sequentially, so it can miss short transmissions between visits. The app performs receive-only activity detection and stores settings and per-channel noise references on the microSD card. No external radio or antenna is required.

## Building and license

Run **ufbt** from the root of this repository with the official Flipper Zero SDK. The app and its icon are licensed under GPL-3.0-only. The receive register settings build on the [FM238 preset in Flipper Devices' firmware](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/lib/subghz/devices/cc1101_configs.c).
