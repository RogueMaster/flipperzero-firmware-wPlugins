## v0.3

- Fixed: the scan stopped 10 kHz away from the frequency where it found a signal
- OK scans on past the signal it stopped on. It skips at most 1 MHz, then can stop again. It used to move by 10 kHz and stop again
- New screen, drawn with [Ink](https://github.com/DarkFlippers/flipper-ink): a big frequency, a bar with the signal and the limit, and labels on the keys. "Sens" is now "Limit"
- Left and Right start the scan again when it is stopped
- Hold Up or Down to change the limit faster. It stays between -110 and -30 dBm

## v0.1

- Initial release by [RocketGod](@RocketGod-git.)
