# Changelog

## 1.0.1
- Fixed: two physical cards that are duplicate prints of the same creature (same name/event/creature ID, different UID) no longer silently overwrite each other's save, or fail to rename with no explanation - the second one now gets " (2)" appended to its filename.

## 1.0
- Initial release: scan, save, play back and manage NTAG216 tags, with on-device creaturecards.de card decoding (name, type, traits, signature check, sprite thumbnail).
- Flipper-native menu, Manage Cards and View Creature screens (full-screen list, native scrollbar, scrolling long names).
- No fixed card limit — the saved-card list, UID index and flag lists grow as needed.
- Distinct sound + LED feedback for new, already-known and hidden tags; a "new" counter alongside the save counter.
- Deleting a card fully forgets it (UID index and flags included), so a re-scanned deleted tag is treated as new again.
- Fast screen loading (flag/UID-index files are read in chunks instead of one byte at a time).
- View Creature cycles through 4 full-width info panels (Traits / Secret / Scan counter / raw Tag Info - hold OK or the footer menu) instead of cramming them into the traits area.
- A "Most Scanned" filter in Manage Cards: every card sorted by its NTAG216 scan counter, shown in brackets instead of the usual status icon, with a progress screen while re-reading the counts.
- Manage Cards: Up/Down wrap top<->bottom and hold to jump 10; Left/Right switch the filter.
- An About page reminding you to use your phone first - this app is only meant for when the phone can't read a card, not a "better" way to scan.
- Credits MysteryHack with a link (mysteryhack.com).
- "Flaky" (not "Unreadable") for a tag a phone doesn't reliably read - the Flipper itself always reads/emulates it fine either way.
- Shows the app's version on the About page.
