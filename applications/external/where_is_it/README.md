# Where Is It?

A home inventory lookup for Flipper Zero. Never lose track of your
things again: search an item and the Flipper tells you where you put it.

Boxes, cables, keys, tools, documents, discs in a case — anything you
store somewhere and later cannot find.

## How it works

Your list lives in a plain text file on the SD card:

```
apps_data/where_is_it/items.txt
```

On first run the app creates that file with a few examples. Edit it on
your PC, one item per line:

```
Passport|Desk, top drawer
Spare keys|Kitchen, blue box
Cloudpunk (DVD)|DVD-004, slot 12
```

Lines starting with `#` are ignored. `;` and `,` also work as
separators, so a simple two-column CSV can be dropped in as-is.
Up to 1000 items, sorted alphabetically by the app.

## Controls

- **Browse all** — scroll the whole list (Left/Right jumps by 10)
- **Search by letter** — pick a letter, see only matching items
- **OK** — show the item and its location
- **Back** — go back / exit

## Build

Install [uFBT](https://pypi.org/project/ufbt/) and run:

```sh
pip install ufbt
ufbt
```

The compiled `where_is_it.fap` appears in `dist/`. Copy it to
`apps/Tools/` on the Flipper SD card, or deploy directly with
`ufbt launch` while the Flipper is connected via USB.

## Apps Catalog

This repository is prepared for a future proposal to the official
Flipper Apps Catalog (`manifest.yml` included). Screenshots for the
catalog listing will be taken from the real device with qFlipper
before any submission.

## License

Copyright (C) 2026 Savedal

GPL-3.0 — see [LICENSE](LICENSE).
