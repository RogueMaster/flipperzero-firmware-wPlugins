## v2.0

- Added multi-protocol TPMS decoder engine covering 40+ sensor models from `rtl_433` and `TPMS-Editor-TxF` (FSK and OOK): Renault, Renault 0435R, Citroen/PSA, Jeep/FCA, Ford, Toyota, VDO TG1C, EGQ Q85, Porsche, Truck Solar, Hyundai VDO, Elantra 2012, Honda TRW, Kia, Jansite Solar/TY588/TY468, Sefis M3, Airpuxem, AVE, PMV-107J, Nissan, BMW Gen2/Gen3/Gen4/Gen5, Audi Pressure Alert, Mercedes-Benz Sprinter, Steelmate, TRW FSK/OOK, Schrader GG4/EG53MA4/SMD3MA4/MRXBC5A4/Motorcycle, GM Aftermarket, Gear Hive, TyreGuard 400, SmarTire, EezTire/TST-507, iMars T240
- Preloaded missing CC1101 modulation presets (`TPMS_FSK`, `TPMS_OOK`, `TPMS_GFSK`, `FSK40k`, `OOK40k`, and `FM12K` fallback) with automatic OOK/FSK decoder switching
- Fixed Schrader GG4 pressure scaling (2.5 kPa/bit), 28-bit ID extraction, and CRC-8 verification
- Fixed external CC1101 radio support via `subghz_devices_*` APIs
- Added `--` placeholders for sensors without temperature or pressure and smart history merging for alternating frames (SmarTire)

## v1.0

**Initial implementation:**
- First version
