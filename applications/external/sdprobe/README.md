# SD Probe

A fill-and-verify microSD tester for the Flipper Zero. It writes a known
pseudo-random pattern across the free space of the card and reads every block
back. Cards that lie about their capacity (the usual fake/counterfeit ones) or
that are starting to fail will mismatch, so you catch them before they eat your
data.

## Why

Cheap "high capacity" cards are everywhere — a card that reports 256 GB but
really holds a fraction of that. Writing past the real capacity silently wraps
or corrupts data you wrote earlier, and you don't notice until a file is gone.
This walks the whole card and actually checks it.

## Build

Needs [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```
ufbt
```

Copy `dist/sdprobe.fap` to `/ext/apps/Tools` on the SD card, or run `ufbt launch`
with the Flipper connected.

## Use

Open **Apps → Tools → SD Probe**.

- **OK** — start the test
- **Back** — stop a run / exit

It fills the card with 8 MiB verified chunks until it's nearly full, then
reports **PASS** (card is genuine and reads back clean) or **FAIL** with the
point where the data didn't match. The scratch files live in `/ext/.sdprobe`
and are removed when you exit.

## Notes

- A full pass on a large genuine card takes a while — it really does write the
  whole thing. That's the point of the test.
- It fills free space while running, so back up anything you care about first.
