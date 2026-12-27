Unreleased:
- Fixed cards whose balance was read but whose history came up empty: the history is now read up to 7 transactions at a time.
- A card still moving into place is scanned again instead of being reported as not a CEPAS card.
- Commands that time out or get a garbled reply are sent again.
- An incomplete history is shown on the main page (`28 of 30`), and read errors say what went wrong (card lost, not a CEPAS card, card refused, ...).
- Expired cards show "Expired" instead of "Exp".
- Unused history slots are no longer shown as transactions.
- Added the station code BFT (Bayfront).

v1.0:
- First release: reads Singapore EZ-Link and NETS FlashPay (CEPAS) cards. Read-only, never writes to the card.
- Main page: card name, balance, card number and expiry month.
- History of up to 30 transactions, with full MRT/LRT station names, bus service numbers, top-up locations, and date and time (Singapore time).
- Detail screen for each transaction: from/to stations, date and time, type code.
- Supports the different balance-command formats used by EZ-Link and NETS FlashPay cards.
- Saves the raw data from the last read to /ext/apps_data/cepas_reader/last_read.txt, for troubleshooting.
