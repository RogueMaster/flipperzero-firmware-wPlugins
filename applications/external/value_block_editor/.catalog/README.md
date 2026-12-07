# Value Block Editor

Edit MIFARE Classic 1K value blocks and numeric fields, on a real card or in a .nfc dump.

## Card mode
- Reads the card with keys from a file you pick: a MIFARE Classic Tool .keys file, a text dictionary or a .nfc dump.
- Increment, decrement, set or reset value blocks with a configurable step.
- Changes are reviewed before writing. Writes check the card UID, use INC/DEC or a block write depending on the access bits, and read every block back.

## Dump mode
- Open a .nfc dump, edit it and save it as name_vbe.nfc. Write it later with the NFC app.

## Advanced mode
- Any numeric field: sector, block, offset, 1/2/3/4/8 bytes, LE/BE, signed or unsigned. Save fields as named layouts.

Never writes sector trailers or block 0. Only use on cards you own.
