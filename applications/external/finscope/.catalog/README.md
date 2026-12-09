# Finscope

Logic analyzer and oscilloscope for Flipper Zero. The Flipper records edges on 8 GPIO pins with precise timestamps and the voltage on pin 2, and sends them over USB to the Finscope web page, which draws and measures the signals.

## How to use

- Start the app and connect the Flipper to a computer over USB.
- Open https://finscope.talaluev.me in Chrome or Edge and press Capture.
- Press Back to exit. The USB port returns to its normal mode.

## Pins

- A0 (analog, 0 to 2.5 V): PA7, pin 2, shared with D7
- D0: PC0, pin 16
- D1: PC1, pin 15
- D2: PC3, pin 7
- D3: PB2, pin 6
- D4: PB3, pin 5
- D5: PA4, pin 4
- D6: PA6, pin 3
- D7: PA7, pin 2
- GND: pin 8, 11 or 18

Inputs are 3.3 V logic, the analog input on pin 2 reads 0 to 2.5 V. Do not connect higher voltages.
