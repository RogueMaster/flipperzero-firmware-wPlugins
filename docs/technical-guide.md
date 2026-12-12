# WildBoar Lab technical guide

## BoarCalc

| Operation | Inputs | Formula | Example |
| --- | --- | --- | --- |
| Voltage | Current in A, resistance in Ω | V = I × R | 2 A × 6 Ω = 12 V |
| Current | Voltage in V, resistance in Ω | I = V / R | 12 V / 6 Ω = 2 A |
| Resistance | Voltage in V, current in A | R = V / I | 12 V / 2 A = 6 Ω |
| DC power | Voltage in V, current in A | P = V × I | 12 V × 2 A = 24 W |
| Free-space wavelength | Frequency in MHz | λ in m = 299.792458 / f in MHz | 433.920 MHz ≈ 0.691 m |
| Free-space frequency | Wavelength in m | f in MHz = 299.792458 / λ in m | 0.691 m ≈ 433.853 MHz |
| MHz to kHz | Frequency in MHz | f in kHz = 1000 × f in MHz | 433.920 MHz = 433 920 kHz |

The wavelength calculations use the speed of light in vacuum, 299,792,458 m/s. A cable has a lower propagation velocity. Multiply the free-space wavelength by the cable's velocity factor at the same frequency. In resistive DC circuits, substituting Ohm's law into P = VI also gives P = I²R and P = V²/R.

The calculator stores each entered value as an integer in thousandths of its displayed unit. A quotient requires a positive divisor. Zero remains a valid input for products and MHz-to-kHz conversion. Inputs stay in RAM during the session; only the selected formula ID is stored on the card.

## BoarRF

The built-in CC1101 uses a 270 or 650 kHz OOK receive bandwidth. The 25 kHz tuning step moves the center frequency. Bandwidth determines how much spectrum around that center enters the receiver. A wider filter can admit more noise and signals from nearby channels.

The app reads RSSI about every 80 ms. The default audio gate opens at −85 dBm and closes at −90 dBm. The opening threshold is adjustable from −110 to −35 dBm in 5 dB steps, with a fixed 5 dB closing margin. Always-open mode bypasses the gate. The interval between those levels keeps the speaker from switching rapidly around a single threshold. A retune clears the gate immediately. A weak or short burst may remain inaudible even when the RSSI display changes.

- **RSSI tone** converts the most recent level into a synthesized pitch. A louder RF signal does not mean louder speaker output. Pitch rises by 60 Hz for every 5 dB across the supported mapping.
- **OOK pulses** routes the CC1101's digital output to the speaker while the gate is open. Bursts may produce clicks or a buzz. A carrier can have strong RSSI yet produce no audible transitions. The output contains neither decoded payloads nor voice audio.
- **Off** releases the speaker and keeps the RSSI display active.

RSSI is reported in dBm, a logarithmic power scale referenced to 1 mW. P in mW = 10^(dBm/10). A 3 dB change is roughly a factor of two in power. A stronger RSSI can indicate interference as well as wanted reception.

The CC1101 covers the app's Sub-GHz tuning ranges and exposes digital data rather than broadcast audio. An RDA5807M breakout can demodulate broadcast FM and supply stereo audio through its own output. WildBoar Lab sends tuning and volume commands over I²C and polls tuner status every 250 ms. Seek checks each channel in 100 kHz steps and accepts a station only when the tuner reports the requested channel, ready status, and a station. The audio stays muted while seeking and resumes when the search ends or is canceled. See the [wiring and controls](../README.md#broadcast-fm-with-an-external-receiver).

- [TI CC1101 datasheet](https://www.ti.com/lit/ds/symlink/cc1101.pdf)
- [RDA5807M datasheet](https://robu-prod-media.s3.ap-south-1.amazonaws.com/uploads/2017/09/RDA5807M_datasheet_v1.1.pdf)
- [Skyworks Si47xx programming guide](https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/application-notes/AN332.pdf)
- [Skyworks Si4702/03 datasheet](https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/data-sheets/Si4702-03-C19.pdf)

## BoarScan, BoarLog and BoarMemory

BoarScan tunes each center frequency and waits at least 120 ms before measuring it. A full-band sweep uses 250 kHz steps. Scan records the first sample at or above the selected threshold and marks the channel active. It can report activity again after a sample at least 5 dB below the threshold. A broad or strong signal can appear at multiple scan points. Press OK on a hit to open its center frequency and bandwidth in Radio.

The journal stores device-local timestamps, frequency in Hz, RSSI in dBm, the record source and the selected bandwidth. Favorites store a center frequency and bandwidth per slot. The journal’s exact-frequency filter uses the stored value in Hz and keeps the CSV intact. Both live under `apps_data/wildboar_lab/` on microSD.

## BoarGPIO

BoarGPIO samples the selected ADC channel approximately every 200 ms and converts the 12-bit reading to millivolts through the firmware's ADC conversion routine. The display tracks session extrema and marks full-scale readings. Use a common ground and keep the input in the 0–2.048 V DC range. Stop sampling before moving to another pin.
