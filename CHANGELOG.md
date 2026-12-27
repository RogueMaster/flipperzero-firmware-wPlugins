v1.1:
- New main menu: Read, Saved, Settings and About. After a read or a saved card, Back returns to it.
- Cards can be saved, reopened, renamed and deleted: press Left on the card page for the card menu.
- Added Card Info (purse details, dates, UID), Raw Data (hex) and File Info to the card menu.
- The card page shows only the last four digits of the card number, unless Card number is set to Full in the new Settings. The full number is also in Card Info.
- Reading again or leaving asks first if the card has not been saved.
- The read screen shows the progress, the history list wraps around, and amounts are shown in S$.
- The LED blinks yellow while reading and stays green while a card that was just read is shown.
- Reads are no longer written to last_read.txt, and an old one can be deleted. The debug log shows reply lengths and status codes without raw card data.
- Fixed cards whose balance was read but whose history came up empty: the history is now read up to 7 transactions at a time.
- A card still moving into place is scanned again instead of being reported as not a CEPAS card.
- Commands that time out or get a garbled reply are sent again.
- An incomplete history is shown on the card page ("28 of 30"), and read errors say what went wrong (card lost, not a CEPAS card, card refused, ...).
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
