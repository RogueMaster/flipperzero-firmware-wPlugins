# EverBlu Water Meter Reader

Reads **your own** Itron EverBlu Cyble Enhanced water meter (RADIAN protocol, 433.82 MHz) with the built-in CC1101. No extra hardware needed.

## Features

- Current volume, remaining battery life and radio hours
- 12-month usage history from the meter
- Manage several meters, frequency scan for meters slightly off 433.82 MHz
- Save readings as CSV to apps_data/everblu_reader/history
- English and German UI

## Setting up a meter

Use the year and serial number from the meter label. For the label 15-0202517-123 the year is 15 and the serial is 202517 (drop the leading zero, ignore the rest).

## Tips

- Many meters only answer Monday to Friday, roughly 8:00 to 16:00.
- Keep 1 to 5 m distance, right next to the meter the receiver can overload.
- No answer with correct data: try the frequency scan (up to 11 requests, about 40 s).
- Every request costs the meter a little battery, so only read your own meter and not too often.

## Credits

Protocol, register values and captures based on [everblu-meters-esp8266-improved](https://github.com/genestealer/everblu-meters-esp8266-improved) (MIT).
