# Flipatmo

An unofficial receiver for the radio modules of Netatmo weather stations and heating systems (869.0 MHz). It never transmits and needs no extra hardware.

- Outdoor module: temperature, humidity, battery.
- Additional indoor modules: the same and, after a calibration, estimated CO2.
- Wind gauge: wind speed, direction, battery.
- Rain gauge (experimental): a count, not yet mm of rain, and battery.
- Radiator valves (experimental): temperature of the room, target, opening, battery voltage.
- Thermostats (experimental): target temperature, battery voltage.
- Shows and saves all devices, only one home, or a single device.
- Locate module: helps to find a module by its signal.
- Screensaver with the values in large digits.
- Saves readings to the SD card as CSV and shows trends and a history report.

Controls:

- Up/Down: select a device. Right/Left: next or previous screen.
- Left on the first screen: Config, with °C or °F, frequency (US is experimental), devices to show, CO2 calibration and alert, history report, and deleting old data.
- OK: details. Right on the details: trends, where OK changes the time.
- Hold OK: clear the list, or, on the details, open the menu of the device: show only this one or its home, name, remove or block it.

The base station's own readings are sent over Wi-Fi and cannot be received. Not affiliated with Netatmo.
