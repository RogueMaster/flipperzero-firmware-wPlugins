# Eki Log

Travel history for Japanese transit IC cards on the Flipper Zero: **Suica** and the other cards of the nationwide IC network (PASMO, ICOCA, Kitaca, TOICA, manaca, SUGOCA, nimoca...).

A card only keeps its last 20 operations. Eki Log saves every entry it reads on the SD card, so each time you read your card the history grows instead of being lost.

## Screenshots

<table>
<tr><td><img src="screenshots/08_menu.png" width="384" alt="Main menu"></td><td><img src="screenshots/07_cards.png" width="384" alt="Card list"></td></tr>
<tr><td align="center">Main menu</td><td align="center">Your cards</td></tr>
<tr><td><img src="screenshots/01_history.png" width="384" alt="History"></td><td><img src="screenshots/02_history_ja.png" width="384" alt="History in Japanese"></td></tr>
<tr><td align="center">History</td><td align="center">History in Japanese, with station numbers</td></tr>
<tr><td><img src="screenshots/03_badges.png" width="384" alt="Station numbers"></td><td><img src="screenshots/04_calendar.png" width="384" alt="Calendar"></td></tr>
<tr><td align="center">Station numbers</td><td align="center">Calendar</td></tr>
<tr><td><img src="screenshots/05_stats.png" width="384" alt="Stats"></td><td><img src="screenshots/06_routes.png" width="384" alt="Top routes"></td></tr>
<tr><td align="center">Stats</td><td align="center">Top routes</td></tr>
<tr><td><img src="screenshots/10_collection.png" width="384" alt="Collection"></td><td><img src="screenshots/11_achievements.png" width="384" alt="Achievements"></td></tr>
<tr><td align="center">Collection</td><td align="center">Achievements</td></tr>
</table>

Screenshots use an invented demo card (testdata/make_demo.py).

## Features

- **Read a card** (hold it on the back of the Flipper) or **import** a file saved by the NFC app or by Metroflip.
- **About 7,800 station codes** all over Japan (JR, subways and private lines).
- **History**: every ride with line and station names in English and Japanese, station numbers (JY17, G01...), gate times, shops, buses and top-ups.
- **Calendar**: a month view with the days you travelled. OK opens that day.
- **Stats**: spending, average and highest fare, top stations, top routes, ride times, spend per day and per month.
- **Collection**: stations visited out of 6,436 and 12 achievements.
- **CSV export** of the whole history to the SD card.
- **Several cards**, each with its own name.
- **Settings**: start screen, low balance alert (500, 1,000 or 2,000 yen), sound and vibration, menus in English or Japanese.

## Controls

- **History**: Left/Right move between entries, Up/Down change page, OK shows the stats, hold OK saves a CSV, hold Down filters (all, trains, shops/bus, top-ups).
- **Calendar**: arrows move the day, OK opens it, Back returns to the menu.
- **Stats and Collection**: Up/Down change page.

## Files on the SD card

- Card histories: apps_data/eki_log/cards
- CSV exports: apps_data/eki_log/export
- Settings: apps_data/eki_log/settings.bin

Only the public, read-only part of the card is read (history and gate log). Eki Log does not write to the card.

## Credits and license

Made by **xBuneZ**.

Eki Log is free software under the **GNU GPL v3** (see LICENSE). It is a modified work:

- The Suica parsing and drawing code and its icons are derived from [Metroflip](https://github.com/luu176/Metroflip) (GPL-3.0).
- The gate log format follows [Metrodroid](https://github.com/metrodroid/metrodroid) (GPL-3.0); the station database comes from Metroflip, Metrodroid and [suica-viewer](https://github.com/soltia48/suica-viewer) (MIT, station code list; see docs/THIRD_PARTY.md).
- Station numbers and English station and line names come from [Wikidata](https://www.wikidata.org) (CC0).
- Japanese text uses the [Shinonome](http://openlab.jp/efont/shinonome/) 12 px bitmap font (public domain).

Railway names and logos belong to their companies and are used only to identify the lines.
