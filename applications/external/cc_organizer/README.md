# CC Organizer

An unofficial, open-source Flipper Zero app to scan, manage and play back NTAG216 NFC tags — with built-in, on-device decoding for [creaturecards.de](https://creaturecards.de) "creature cards" (name, type, traits, signature check, sprite thumbnail).

Works with any NTAG216 tag. The creaturecards.de decoding is purely informational: it never changes whether or how a tag is scanned or saved.

Not affiliated with, endorsed by, or supported by creaturecards.de — an independent, unofficial project made by a fan.

![Main menu](screenshots/menu.png)

## Background

The idea for this app came up during 40C3. Scanning creature cards with a smartphone there sometimes failed to read — cards mounted on a wall or held up in a crowd occasionally didn't register — and the Flipper Zero could still read those same cards when the phone couldn't. That gap is what this app fills.

**This app is not, and is never meant to be, a replacement for the game or the official creaturecards.de app.** Always use your smartphone as your primary tool — its app has far more features, and scanning cards in person, hunting for them, building up a collection, and meeting other collectors along the way is a big part of what makes it fun. Reach for this app only when your smartphone genuinely can't read a card.

Big thanks to the creaturecards.de developers for the idea, the implementation, and for continuing to build on the game.

## Features

- **Collect Cards** — scan NTAG216 tags continuously; saves each one (Flipper `.nfc` + Proxmark3 `.bin`), decodes creature card data if present, with distinct sound/LED feedback for new vs. already-known vs. hidden tags.
- **Play Cards** — emulate your saved tags one after another for a configurable duration, hide or mark tags flaky, or delete them.
- **Manage Cards** — browse, filter (all / visible / hidden / flaky / most scanned), rename, verify signatures, and open any card's full details.
- **View Creature** — name, type, traits, a black/white sprite thumbnail, an on-device ECDSA (NIST P-192) signature check against creaturecards.de's published format, plus (hold OK, cycling) the card's flavor-text "secret", its NTAG216 scan counter if enabled (the same "NFC Counter" field tools like NFC Tools show — a snapshot from the last time this app scanned/saved the card, not live), and raw tag info (UID, chip type, memory size).
- All decoding happens entirely on-device — no network connection involved or required.
- Read-only: this app only ever reads tags, never writes to them. The original cards are, luckily, write-protected (a password set on the tag itself), and this app never tries to find, decode or bypass that password.

## Usage

- **Collect Cards**: just hold tags up to the Flipper one after another. Each one gets saved, and sound/LED feedback tells you whether it was new, already known, or hidden.
- **Manage Cards**: Up/Down to move through the list (wraps top↔bottom), hold either to jump 10 at a time. Left/Right cycle the filter (All / Visible / Hidden / Flaky / Most Scanned, also wrapping), OK on a card to open it. Each row shows a small status icon on the right (except Most Scanned, see below):
  - open eye — normal, visible card
  - closed eye — **hidden**. A manual flag you set yourself (Hide/Unhide in View Creature's footer menu, or Right during Play Cards) for a card you want to keep but leave out of the Play Cards rotation for now — a duplicate, say, or one you just don't want to show at the moment. The card and its data stay untouched; unhide it any time.
  - circle-slash — **marked flaky**. For a saved card whose *emulation* isn't reliably picked up by whatever reads it back (typically a phone) — not the Flipper itself, which already read the original tag fine to save it (Mark/Clear flaky in the footer menu, or Left during Play Cards). Also skipped during Play Cards, without deleting the card.
  - **Most Scanned**: no status icon — instead, every card sorted by its NTAG216 scan counter, highest first, shown in brackets (or "(n/a)" if that tag doesn't have the counter enabled, or if it was never decoded as a creature card and still shows its raw UID instead of a name). Switching to this filter re-reads every card's file to get its current count, so it shows a brief progress screen on a large collection instead of just a short freeze.
- **View Creature** (opened from Manage Cards): shows the card's traits by default; hold OK (or the matching item in the footer menu) to cycle through secret flavor text, scan counter, raw tag info (UID/chip type/memory), then back to traits. The footer menu (Left/Right to pick, OK to activate) also has Verify, Hide/Unhide, Mark/Clear flaky, Rename, Delete and Play.
- **Play Cards**: emulates your visible, readable cards one after another for the duration set in Settings.

## Installation

Build with [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```bash
ufbt launch
```

Or build the `.fap` and copy it to `/ext/apps/NFC/` on the Flipper's SD card yourself.

## Storage

- Saved tags: `/ext/nfc/CC_Organizer/`
- App data (UID index, hidden/unreadable/verified flags, settings): the Flipper's standard per-app data folder.

## Credits

- NFC format & public key: [creaturecards.de/docs/nfc](https://creaturecards.de/docs/nfc) (credits: [MysteryHack](https://mysteryhack.com/))
- Crypto: public NIST P-192 / FIPS 180-4 algorithms, self-implemented

## License

MIT — see [LICENSE](LICENSE).

Developed by [netvader](https://github.com/netvader) with [Claude Code](https://claude.com/claude-code). No warranty — use at your own risk.
