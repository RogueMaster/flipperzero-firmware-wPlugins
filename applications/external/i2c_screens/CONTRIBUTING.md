# Contributing

Open an issue or pull request with a concise description, the firmware version, controller, I2C address, geometry, wiring and reproduction steps. Remove any personal information from screenshots or logs.

Keep display drivers separate from the UI, use 7-bit addresses internally, preserve the 3.3 V logic guidance and do not write to unidentified devices automatically. Keep the app ID stable and increment the FAP version for catalog updates.

Run the host tests and uFBT build before opening a PR. Hardware behavior should be verified on the actual module. Document experimental profiles and any known limitations. Include actual qFlipper screenshots for visual changes when possible.

By contributing, you agree that your contributions are licensed under the repository's MIT license.
