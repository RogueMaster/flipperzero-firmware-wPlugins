# NFC Stock Manager (Flipper Zero)

Inventory app using NFC tags.

## Screenshots

| Main menu | Inventory | Item details |
| :---: | :---: | :---: |
| ![Main menu](assets/menu.png) | ![Inventory](assets/items.png) | ![Item details](assets/details.png) |

## What It Does

- Scans an NFC tag.
- If it exists in the database, opens the item.
- If it does not exist, creates a new item.
- Lets you edit stock, minimum stock, and location.
- Stores data in `.bin` and exports to `.csv`.

## Quick Usage (App)

- `Scan tag`: read/create item by UID.
- `Inventory`: list, edit, or delete items.
- `Settings > Select warehouse`:
  - `Switch existing`: switch to an existing `.bin` database.
  - `New database`: create a new database.
  - `Rename current`: rename the current database.
- `Settings > Export CSV`: export the active database.

## Compatibility

The `.fap` attached to each release is built for the official Flipper Zero firmware 1.5.1 (API 88.2). On other firmware versions or forks it may refuse to load; build it from source against your firmware instead.

## Quick Build

Requirements: `gcc`, `make`, and a local Flipper firmware checkout.

```bash
make test
make prepare
make fap
```

Set `FLIPPER_FIRMWARE_PATH` to your firmware tree in a gitignored `local.mk` (`FLIPPER_FIRMWARE_PATH = /path/to/flipperzero-firmware`).

## SD Card Data

- Folder: `/ext/apps_data/nfc_stock_manager`
- Active DB: `active_db.txt`
- Default DB: `default.bin`

## Useful Note

- Firmware builds with `-Werror`, so warnings also break `make fap`.

## Repo

- Author: Endika
- Repository: [github.com/endika/flipper-nfc-stock](https://github.com/endika/flipper-nfc-stock)
