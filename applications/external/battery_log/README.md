# Battery Log

Logs the Flipper Zero's battery over time to a CSV and graphs the recent trend
on screen. Useful for seeing real runtime, charge/discharge curves, and whether
a pack is starting to age.

## Build

Needs [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```
ufbt
```

Copy `dist/battlog.fap` to `/ext/apps/Tools`, or run `ufbt launch`.

## Use

Open **Apps → Tools → Battery Log**.

- **OK** — start / stop logging
- **Back** — exit

While logging it samples every 5 seconds and appends to
`/ext/apps_data/battlog/battery_log.csv`. The bottom of the screen shows a live
graph of charge % across the recent samples.

## CSV columns

```
timestamp,percent,millivolts,temperature_c,health_percent,charging
```

`timestamp` is unix seconds from the Flipper's clock and `charging` is 1/0.
Drop it into any spreadsheet to plot a discharge curve.
