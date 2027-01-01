# Checklists

Reusable tickable checklists for Flipper Zero: suitcase, work bag,
shopping, tasks. Prepare a list once, tick items off every time you
use it, reset it with one long press and start again.

## How it works

Your lists live in a plain text file on the SD card:

```
apps_data/checklists/lists.txt
```

On first run the app creates that file with two sample lists
(Suitcase and Work bag). Edit it on your PC: a list starts with its
name in square brackets, then one item per line. Blank lines and
lines starting with `#` are ignored.

```
[Suitcase]
Passport
Phone charger
Toothbrush

[Work bag]
Laptop
Keys
Water bottle
```

Up to 16 lists and 400 items in total, kept in file order.

## Controls

- Choose a list with Up/Down, open it with OK. Each list shows how
  many items are done, like `3/10`.
- Inside a list: Up/Down move, Left/Right jump 10 items, OK ticks
  or unticks the selected item, Back returns to the lists.
- Hold Left inside a list to reset all its ticks (asks first).
- Ticks are saved on the SD card in `apps_data/checklists/done.txt`
  and restored on the next start, so you can close the app and pick
  up where you left off.

## License

Copyright (C) 2026 Savedal

GPL-3.0 — see [LICENSE](LICENSE).
