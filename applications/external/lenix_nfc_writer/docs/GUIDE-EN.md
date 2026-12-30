# LENIX NFC Data Writer 1.0.0
LENIX Network Solutions e.U. · Internal final build · Flipper Zero with official firmware 1.5.1

## Before scanning

Use one NXP ICODE SLIX-L with eight four-byte blocks. Backups and writes require a writable microSD card. The graphics are embedded. Backups store plain payload bytes. Keep them private. Scan again after changing tags.

**Cancel and errors.** Back cancels scanning. Stop on a locked block, unclear protection, a changed target UID or an unreadable card. Choose Cancel before confirming if unsure. Once writing starts, keep the tag still and wait for the result.

## Install and start

Check the installed firmware under Settings. Stop if incompatible. In PowerShell, compare the extracted FAP hash with the first value in the matching .sha256 file.

```powershell
Get-FileHash .\lenix_nfc_writer_1.0.0.fap -Algorithm SHA256
```

Copy only the FAP to /ext/apps/NFC/ with qFlipper. Open Apps → NFC and start the app. The splash screen closes after 1.5 seconds or immediately when you press a key. About shows 1.0.0. Press Back to return to the menu.

## Read, back up and compare

1. Hold one of your own NXP ICODE SLIX-L tags (8 × 4 bytes) in place. Scan Tag reads its UID and 32 data bytes. Press Next to page through blocks. L means locked, - means the lock bit is clear and ? means unknown. If reading fails, reposition the tag and scan again.
2. Save Backup stores the data and reads it back for verification. Discard the file on SD errors. Load Backup accepts a 32-byte .bin file without UID or lock information. New backups go to /ext/apps_data/lenix_nfc_writer/. Load Backup starts there, otherwise in the existing legacy folder /ext/nfc/lenix/ or at the card root. Press Back up to /ext and browse via nfc to reach older backups. Existing files stay in place. Load NFC File still opens /ext/nfc/.
3. Load NFC File opens your own .nfc files in /ext/nfc/ (Flipper NFC v4, SLIX, eight four-byte blocks, up to 8192 bytes). Compare Data uses the cached scan. Verify Data scans again. Choose File or SD for the loaded reference or Last tag for the previous scan.
4. Same 8 / Diff 0 means all data bytes match. Check UID and lock information separately. Press Next for details. Scan again after cancellation or a failed read.

## Write Data

1. Use one ICODE SLIX-L you own or have explicit permission to modify. Confirm that all eight blocks are freely writable. Use synthetic data for testing. Stop if protection is unclear.
2. Choose Load NFC File for the desired 32 data bytes. A .bin backup is for comparison only. Scan Tag reads the target. Use Compare Data to review differences. The file UID may differ from the target UID.
3. Write Data scans the target again. If data differs, it creates and verifies a new SD backup. “No write needed” means the data already matches. Check the backup name, target UID and block numbers. Dashes mark skipped blocks. Choose Cancel if unsure.
4. Confirm this operation with Write and keep the tag still. The app writes only changed data blocks. After each block it checks all 32 bytes, UID, lock status and configuration fields. It leaves the UID, passwords, locks and configuration intact.
5. After “Write verified”, use Verify Data against File for a fresh read. Expect Same 8 / Diff 0 and check the target UID and configuration. If the result is unclear, stop. Earlier blocks may already have changed. Use Verify Data only. Never retry automatically.

The app transfers existing payload bytes. For a URL, the input file must already contain a suitable NDEF message. The app does not validate the URL or assess acceptance by third-party systems.

## License and trademarks

Copyright © 2026 LENIX Network Solutions e.U., to the extent that the corresponding rights are held. The application and embedded graphics are licensed under GPL-3.0-only. The manufacturer offers the app free of charge, without ads, license fees or paid feature unlocks. Commercial use and distribution, including charging for copies, are permitted under GPLv3. Trademark rights remain separate. LICENSE · THIRD_PARTY_NOTICES.md
