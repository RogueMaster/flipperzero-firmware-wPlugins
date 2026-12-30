# LENIX NFC Data Writer

Read, compare and back up 32 bytes on an NXP ICODE SLIX-L tag you own or are authorized to modify. The app works with eight four-byte blocks.

## How to use

- Scan Tag reads the tag. Save Backup creates a verified microSD backup in /ext/apps_data/lenix_nfc_writer/. Load Backup opens a 32-byte backup for comparison.
- Load NFC File opens a compatible Flipper NFC file. Compare Data shows which blocks differ from the last scan.
- Write Data requires a verified microSD backup, eight unlocked blocks, known write permissions and your explicit confirmation. Check the target UID and block list before confirming. The app writes changed data blocks only and reads all eight blocks back after each change.
- Verify Data performs a fresh read. If a write stops early, some blocks may have changed. Verify the result before taking any further action.

The app leaves the target UID, passwords, lock bits and configuration intact. It requires a writable microSD card for backups and writes. The app is free, ad-free and licensed under GPL-3.0-only.
