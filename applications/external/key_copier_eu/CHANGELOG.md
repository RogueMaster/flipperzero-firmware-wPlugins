## 1.1

- Added 39 fixed edge layouts and 13 editable templates for mailbox, room door, safe and custom measurements.
- Added dimension setup, independent sides and scrolling for long profiles.
- Added .keycopy v2 for templates while retaining v1 for fixed profiles.
- Reworked the file list and validated saved measurements before replacing the current values. Save now protects existing files.

## 1.0

- Rebranded as **Key Copier EU** with dedicated app ID key_copier_eu so it installs alongside upstream Key Copier without conflicts.
- Added 12 European (DACH/EU) key profiles: ABUS C83 (5-Pin), ABUS Pfaffenhain (6-Pin), ABUS 65/40 (4-Pin), ABUS 85/40 (5-Pin), BKS 88 (5-Pin), BASI AS (5-Pin), Winkhaus AZ (5-Pin), Winkhaus Std (6-Pin), DOM RN (5-Pin), CES Std (5-Pin), EVVA S-Profil (5-Pin), and Burg-Waechter BUR1 (5-Pin).
- Kept all 3 experimental CISA profiles and all 23 upstream US/padlock/automotive profiles.
- Fixed right-edge text clipping and tip clamping on the 128x64 display for longer format names.
- Fixed depth buffer reallocation and resource cleanup when loading saved .keycopy files with different pin counts.
