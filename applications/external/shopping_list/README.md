# Shopping List

A tickable shopping list for Flipper Zero. Open the list at the shop,
tick items off with OK as they go in the cart, and the ticks are still
there if you close and reopen the app.

## How it works

Your list lives in a plain text file on the SD card:

```
apps_data/shopping_list/list.txt
```

On first run the app creates that file with a few examples. Edit it on
your PC, one item per line, with an optional quantity after `|`:

```
Milk|2
Bread
Eggs|12
Pasta|500g
```

Lines starting with `#` are ignored. Up to 300 items, shown in file
order (your shopping order), never sorted.

Ticked items are saved automatically to
`apps_data/shopping_list/done.txt`, one item name per line, and
restored on the next start. If the same name appears twice in the
list, each saved tick applies to the next unticked item with that
name.

## Controls

- **Open list** — Up/Down move, Left/Right jump by 10, **OK** ticks
  or unticks the selected item, Back returns to the menu
- **Reset ticks** — untick everything, after a confirmation
- **How to edit list** — file path and format on screen
- **Back** on the menu exits the app

The footer always shows how far along you are, e.g. `3/12 done`.

## Build

Install [uFBT](https://pypi.org/project/ufbt/) and run:

```sh
pip install ufbt
ufbt
```

The compiled `shopping_list.fap` appears in `dist/`. Copy it to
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
