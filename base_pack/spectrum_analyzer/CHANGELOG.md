# Changelog

## 1.7

- Fix crash (`SubGhz: Incorrect frequency during set.`) when scrolling across lower band edges (281 / 378 / 749 MHz): CC1101 PLL quantization truncates those exact frequencies slightly below the band floor, so validate the synthesized frequency before tuning

## 1.6

- Accuracy, resolution, speed and robustness rework by @LittleHelper00 (#296):
  - Accuracy: trace was shifted by one channel and drawn at 196 kHz/px on a 200 kHz/px scale; channels are now exactly span/100 apart and the center column is the center frequency
  - Resolution: RX filter (RBW) follows the zoom (812 kHz ULTRAWIDE, 271 kHz WIDE, 58 kHz NARROW/ULTRANARROW/PRECISE)
  - Accuracy: NARROW modulation used a 0 Hz IF (carrier on the DC-blocking filter); now 152 kHz
  - Accuracy: VCO auto-selection in calibration (TEST0 = 0x0B), TEST2/TEST1 for RBW < 325 kHz, complete register set
  - Accuracy: RSSI read with CC1101 SPI read-sync erratum workaround and positive-peak detector
  - Channels outside the tunable bands are left blank
  - Peak frequency/level refined with sub-channel interpolation; 1 kHz label resolution in narrow modes
  - Speed: dwell time from TI DN505 instead of fixed 3 ms, registers reloaded only when needed, faster sweeps
  - Robustness: per-sweep parameter snapshot, stale sweeps discarded, non-blocking overlay, bar height clamped
- Hardware fixes: RTOS-friendly dwell/chunk sleeps so buttons and system timers never starve, SmartRF Studio `FSCTRL1`/`FREND1` values for 812 kHz and 271 kHz RBW, and CC1101 reset + internal RF path re-park to isolate before sleep on exit

## 1.5

- Add peak hold: the last detected peak stays on screen ("Peak:" while the signal is live, "Last:" once it is gone) until a new peak replaces it, so short bursts can be read after the fact; the label stores the frequency measured at sweep time, so retuning or zooming cannot mislabel it
- Save the current view (frequency, spectrum width, modulation and vertical scale) on exit and restore it on the next launch, including applying the restored modulation to the radio
- Hide the peak label while the mode/modulation overlay is visible (the two used to overlap in the top-right corner)

## 1.4

- Version bump for catalog compatibility (no functional changes)

## 1.3

- Version bump for catalog compatibility (no functional changes)

## 1.2

- Version bump for catalog compatibility (no functional changes)

## 1.1

- Initial catalog release: CC1101-based spectrum analyzer with five zoom widths, adjustable vertical scale, two modulation presets and external radio module support (original app by @jolcese)
