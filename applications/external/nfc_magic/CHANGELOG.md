# Changelog

## 2.5

### Added

- **ISO15693 / NfcV support** - The app can now detect an ISO15693 tag, show its Info, and
  **clone / wipe / write the UID** of a magic ISO15693 card the same way it handles other magic
  types. **gen1 and gen2 cards only; gen3 is not supported.**
  - **Write clones a saved ISO15693 or SLIX file**: the UID, AFI, DSFID and every data block. A result
    screen lists anything that was not copied, or that still differs from the file.
  - **Write UID takes a UID typed in by hand.** On a gen2 card it also resets the block count and IC
    reference the card reports.
  - **Gen1 is tried only after you agree to it.** Write and Write UID try gen2 first, which leaves a
    tag that is not magic unchanged. The gen1 attempt is an ordinary write to blocks 56, 57, 62 and
    63, so on a tag that is not gen1 it can overwrite the data in them.
  - Magic status on ISO15693 can only be confirmed by writing, so the scan shows every ISO15693
    tag as a Magic candidate.
  - **A wipe can brick a gen3 card.** It cannot tell if a card is gen3, and zeroing an
    un-finalized gen3 card's configuration bricks it permanently, per the author of proxmark's
    ISO15693 V3 support (not tried in testing). The wipe's confirmation screen warns about it.
  - **A wipe can change a gen1 card's UID**, since blocks 56/57 are its UID registers. The app
    re-reads the UID afterwards and, where it can, displays the UID the card now answers to.
  - **Keep one tag in the field at a time.** Most writes are addressed to the card, but the gen2
    UID write and all reads are not.
  - See [ISO15693.md](ISO15693.md) for how each operation behaves and what it was tested on.

## 2.4

### Added

- **Write UID: change only a tag's UID and keep everything else.** A new menu item for Gen 1a,
  Gen 2, Gen 4, USCUID-UL and unconfirmed MIFARE Classic tags. The new UID is entered by hand,
  starting from the tag's own UID, or taken from a saved card's file. Its length is always the
  tag's current one, 4 or 7 bytes (an Ultralight UID is always 7), so a tag never switches UID
  size, and a saved card with the other length is refused. The app calculates the check bytes: the
  BCC at byte 4 of a MIFARE Classic block 0 for a 4-byte UID, and BCC0 and BCC1 on Ultralight
  pages 0 and 2. SAK, ATQA, the manufacturer bytes and the Ultralight lock bytes are read from the
  tag and written back unchanged. Every family reads, patches, writes and reads back in one
  session, and Success is shown only when the read-back matches what was written. Gen 4 re-reads
  its configuration first, refuses if it no longer takes a UID of that length, and turns shadow
  mode off, then checks that it is off, so a power-up can't bring the old UID back. Gen 2 and
  MIFARE Classic only need sector 0's keys, so the key search stops as soon as block 0 can be
  written, and a UID write never changes access bits; when block 0 can't be written, the failure
  screen says why. Gen 1a is offered only when the scan knew its UID length, and block 0 must
  still hold the scanned UID, so a tag of the other length swapped in after the scan is never
  given the wrong layout. The confirm screen warns when the new UID puts the cascade tag 0x88
  where readers look for it, which some readers misread.

### Fixed

- **Gen 2 Wipe no longer corrupts block 0 on a card with a 7-byte UID.** The wiped block 0 always
  put SAK and ATQA at bytes 5 to 7, after a 4-byte UID and its BCC. A 7-byte UID has no BCC in
  block 0, so its SAK and ATQA sit at bytes 7 to 9, and the wipe overwrote two of its UID bytes
  and left SAK and ATQA wrong. A guard meant to skip block 0 on 7-byte cards never took effect,
  because the line after it overwrote its result. The layout now follows the card's UID length,
  and a length that is neither 4 nor 7 leaves block 0 untouched.

- **Gen 2 Write and Wipe can now open a block that the access bits lock.** The reset check asked
  whether a key may rewrite the access bits of the data block itself, which no data block allows,
  so the reset never ran. Had it run, it would have written the transport access bits into the
  data block rather than its sector trailer, with a key left over from another block. It now
  rewrites the sector trailer with FF 07 80, keeping both keys and the GPB, only when both keys
  are known, and writes the locked block on the next pass, once the card is woken again.

- **Gen 2 Write and Wipe use a key the card accepts.** A sector trailer was always written with
  key A, even when only key B may write it, and a block was written with whichever key the access
  bits allowed, even one the key search never found. The key must now be both found and allowed:
  for a trailer, allowed to write both keys and the access bits.

- **Gen 1a block reads check the CRC.** A garbled frame passed as block data, both in Dump and in
  Write UID, which writes what it reads back to the tag.

- **Skipping the key search no longer lands on a wrong screen.** The key search's events and the
  write's events shared the same numbers, so an event the key search had queued before Skip could
  reach the Write screen as a failure, a partial write or a failed authentication.

## 2.3

### Added

- **Gen 4 cards whose configuration dump is 30 or 31 bytes are now detected.** The dump length is
  firmware specific: alongside the 32-byte variant the app knew, Ultimate Magic Cards exist that
  answer the backdoor config command with 30 or 31 bytes, and Proxmark3 has accepted 30 or 32
  since 2022. Anything other than 32 was rejected as **not a magic card**, which also made the
  card unwritable, because writing is only offered once detection succeeds. All three lengths are
  now accepted, the length the card returned is remembered, and the configuration is written back
  at that same length rather than always 32. A dump of any other length is still rejected, but it
  is now logged with its byte count so an unknown variant can be told apart from a card that
  simply is not a Gen 4. The Gen 4 info screen reports the length it read.

### Fixed

- **The configuration write no longer sends uninitialized memory to the card.** The write path
  filled 28 bytes of a 32-byte configuration buffer from its template and the remaining documented
  fields by hand, but the two undocumented trailing bytes were never assigned, and the poller
  allocates its state without zeroing it. Those two bytes were transmitted and stored as part of
  the card configuration on every Gen 4 write, differing between runs. The card's own trailing
  bytes are now read back and carried over unchanged, and zeroed if they cannot be read.

- **The Gen 4 poller no longer dispatches on an uninitialized state.** Its state field was never
  set to the idle state at allocation, so the first card callback indexed the state handler table
  with whatever the heap held. It worked while the allocator happened to return zeroed memory,
  which stops being true the second time a Gen 4 screen is opened in one session.

## 2.2

### Changed

- **Gen2 detection now tries the per-UID key cache for sector 0.** Confirming a CUID means
  authenticating to sector 0 before block 0 can be probed, and the probe only ever knew the
  default FF..FF key, so a clone with a personalised sector 0 and no recognised ATS came back as
  **Magic Not Confirmed**. The sector-0 key A and key B the NFC app recorded for that UID in
  `/ext/nfc/.cache/<UID>.keys` are now offered first, ahead of FF..FF, so such a card can be
  confirmed as Gen 2 / CUID and still gets its static-nonce classification. The cache is read once
  per card per scan, a card with no entry behaves exactly as before, and a cached key that doesn't
  fit costs one more RF session and nothing else: the probe itself is unchanged, still only the
  first phase of the write, so block 0 is never modified.

## 2.1

### Added

- **MIFARE Classic key cache phase** - the dictionary attack now tries the NFC app's per-UID key
  cache (`/ext/nfc/.cache/<UID>.keys`) before the user and system dictionaries, for both **Write**
  and **Wipe**. A magic clone carries the original card's UID, so keys the NFC app recovered when
  the original was saved are already on the SD card under the clone's own name. They are fed to
  the poller as a dictionary, so each one is still authenticated against the card in front of you;
  a stale entry costs a few failed auths and nothing more. When the cache alone finishes the card,
  the two dictionary phases are skipped instead of being run for nothing. A card with no cache
  entry runs exactly as before.

### Fixed

- **Wiping a Gen2 clone of a static-encrypted-nonce card (FM11RF08S)** dead-ended at
  **"No keys found"**. Those keys only ever reach the per-UID dictionary, so neither shared
  dictionary has them; the key cache phase now does.

## 2.0

Major release. Adds magic **Ultralight / NTAG (USCUID-UL)** support, and reworks the magic
**MIFARE Classic (Gen2)** wipe & clone with honest **Success / Partial / Fail** reporting.

### Added

- **Magic Ultralight / NTAG (USCUID-UL) support** — the app can now write, clone and wipe magic
  Ultralight-family tags, not just MIFARE Classic:
  - **Write / full clone** with the transport auto-selected from detection — **direct** (CUID/ATS,
    ISO14443-3 + `A2`) or **backdoor** (raw wakeup). ACK-only, continue-on-fail; the UID page is
    written last; live "Writing X/N" progress; **Partial Write** with a Details list of the pages
    that didn't take (and resume if the card is briefly removed mid-write).
  - **Wipe** to factory default.
  - **Auth with Password (PWD-AUTH)** to write protected/locked tags (single attempt, so it can't
    burn `AUTHLIM`).
  - **"Write anyway"** for tags that don't confirm as magic.
  - **Detection** of UL11 / UL21 (incl. Mikron "Ultra"), NTAG213/215/216, UL-C, UL-5, and
    backdoor-mode tags (both wakeup sequences), with a raw-config view for unrecognised presets;
    family-first scanner.
- **Gen2 / MFC wipe & clone now report Success / Partial / Fail** — a **Partial** screen plus a
  **Details** list of the exact blocks that couldn't be written/wiped (it was previously always
  "Success").
- **"No keys found"** screen when a wipe has no usable keys (instead of a doomed write-check).
- **Exit → menu** button on the Wipe / Write / Dump failure screens.

### Changed

- Gen2 / MFC wipe & clone outcomes are tracked **per block** (counts + the not-done block list).
- A wiped **block 0** preserves the card's real **SAK/ATQA** (a 1K mis-detected as 4K is no longer
  stamped 4K) and zeroes the UID.
- **Write-check warnings** reworked: one shared Gen2/Classic handler and consistent
  **Back / Next / Skip** buttons.
- Clearer rejection message for a cross-family wrong dump.

### Fixed

- **False "Success"** on a Gen2/MFC **wipe** with missing keys, and on a **clone** that could write
  nothing (unknown keys, or a read-only block 0).
- **Stale-key carry-over** between operations — the dictionary attack now re-reads the card fresh
  each time instead of replaying the previous tag's keys.
- **Per-sector → per-block** failure tracking — a read-only block 0 no longer reports the whole of
  sector 0 as failed.
- Dead **"Next"** button on a write-check warning whose first item wasn't the UID warning.
- Gen2 write-check **"Back"** did nothing (it targeted the wrong menu); the misleading **"Retry"**
  label → **"Back"** (the button always navigates back).
- **KeysDict** memory leak when backing out of a write-check.
- The wipe-failure screen could show **"No keys found"** for an unrelated failure (uninitialised
  scene state).

## 1.12

### Added

- **Gen2 CUID / ATS + static-nonce detection** — classify magic MIFARE Classic sub-types (direct
  CUID, ATS-fingerprinted, and CUID with a static nonce).
- **Gen1 4- and 7-byte UID** handling, including writing a 7-byte MIFARE Classic dump to a Gen1 tag.
- **Length-aware wipe & write guards** — validate block counts before writing.

### Changed

- Updated for new firmware API / SDK.

### Fixed

- Gen4 max block number for the NTAG protocol.

## 1.11

### Changed

- Description / metadata update.

### Fixed

- Gen4 poller fix.

## 1.10

- Upstream sync and maintenance.

## 1.9

### Changed

- Gen4 sync.

### Fixed

- Minor UI fix.

## 1.8

### Added

- **Gen4 (UMC / GTU) magic-card support.**

## 1.7

### Changed

- Reverted not-release-ready Gen2 changes (Gen4 still pending).

### Fixed

- UI and newline fixes.

## 1.6

### Changed

- Incremental updates; Gen2 preparation added, then reverted as not release-ready.

## 1.5

### Changed

- Reworked Back-button event handling; GUI cleanup.

### Fixed

- Incorrect total-block usage (#102); ufbt build compatibility.

## 1.4

- Maintenance / upstream sync.

## 1.3

### Fixed

- New-API compatibility fixes.

## 1.1

- Early release updates; new-API compatibility pass.

## 1.0

### Added

- Initial release in the plugin pack: write & wipe magic cards (**Gen1a**, **Gen2**) with
  block-0 / UID editing.
