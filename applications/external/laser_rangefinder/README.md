# Laser Rangefinder

Connect a ZB-LM1A laser module over GPIO UART to measure distance with Flipper Zero. The app requires external hardware.

- Single takes one reading. Scan repeats at the interval chosen in Setup.
- Add a LIS3DH or QMI8658C over I2C for Level and Height. Hold level for the automatic baseline, then press OK at the target to estimate height relative to the baseline.
- With a QMI8658C, 3D Dist estimates the distance between two targets. Keep the device still during calibration, then press OK at each point.

Height and 3D Dist can switch on the laser automatically. Point it at a safe surface before opening either mode. Never aim at eyes. Press Down to stop.

See the [wiring guide](https://github.com/mtoolstec/fz-laser-rangefinder#wiring) before connecting power.
