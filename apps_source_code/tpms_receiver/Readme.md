# TPMS application for [Flipper Zero](https://flipperzero.one/)
[![FlipC.org](https://flipc.org/wosk/flipperzero-tpms/badge)](https://flipc.org/wosk/flipperzero-tpms)

## Features
- Read [TPMS](https://en.wikipedia.org/wiki/Tire-pressure_monitoring_system) sensors
- Relearn by 125kHz signal

#### Supported sensors
- **FSK (20 kBaud / 40 kBaud / 10 kBaud):** Renault, Renault 0435R, Citroen/PSA, Jeep/FCA, Ford, Toyota, VDO TG1C (Abarth 124), EGQ Q85, Porsche, Truck Solar, Hyundai VDO, Elantra 2012, Honda TRW, Kia, Jansite Solar & TY588, Sefis M3, Airpuxem, AVE, PMV-107J, Nissan, BMW Gen2/3/4/5, Audi Pressure Alert, Mercedes-Benz Sprinter, Steelmate, TRW FSK
- **OOK:** Schrader GG4, Schrader EG53MA4, Schrader SMD3MA4, Schrader MRXBC5A4 (BMW), Schrader Motorcycle, GM Aftermarket, Gear Hive, TyreGuard 400, SmarTire, TRW OOK, EezTire/Carchet/TST-507, Jansite TY468, iMars T240

#### Preloaded presets
- `TPMS_FSK` (20 kBaud 2-FSK, default), `TPMS_OOK` (10 kBaud OOK), `TPMS_GFSK` (20 kBaud GFSK), `FSK40k` (40 kBaud 2-FSK), `OOK40k` (40 kBaud OOK)

## How to use
In some circumstances TPMS sensors should transmit message periodically (car moving) or by event (emergency pressure reduction or temperature increase), so it can be caught.

While the car is stationary or sensor is not mounted into tire, Relearn mode can be enabled by emitting 125kHz signal. Keep sensor housing or valve near Flipper Zero`s back, like RFID card and push Right button to activate relearn signal for 1 second.

When sensor transmit message, you will see jumps of RSSI meter.
If sensor is supported and correct frequency and modulation was set, an item with Model and ID will be added for each sensor.

Pressing OK displays temperature and pressure.

![input](tpms.gif)

Feel free to contribute via PR or report issue

Code based on [weather station app](https://github.com/flipperdevices/flipperzero-firmware/tree/dev/applications/external/weather_station)
