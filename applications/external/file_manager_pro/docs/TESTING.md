# File Manager Pro — Testing Report

Date of last run: 2026-12-23. Host: macOS (arm64), Apple Clang with
`-fsanitize=address,undefined`.

## 1. Summary

| Check | Result |
|---|---|
| Firmware compile with real Momentum `dev` SDK (`./fbt fap_file_manager_pro`) | **pass** (all `src/*.c` at `-Werror`) |
| `APPCHK` (API version + exported-symbol validation of the FAP) | **pass** |
| FAP produced | `dist/file_manager_pro.fap`, 143,248 bytes (version 1.1), SHA-256 `1daffb5d9b320fb06415f2691f989e8c45146407accb7e98d6970f5289ee5289` |
| Host test suite under ASan + UBSan | **6,286 checks, 0 failures** |
| Screen capture | 65 / 65 frames rendered to PBM and converted to PNG |
| On-device run | **not performed** (no Flipper hardware connected) |

Command: `file_manager_pro/tests/run_tests.sh` (compiles the harness, runs every suite against a
fresh throwaway fake SD card, then recaptures `docs/screenshots/`). `--no-shots` skips the
capture step. The script creates its root with `mktemp -d` and removes it on exit; no test touches
real user files, and the fake storage refuses any path that escapes the temporary root.

## 2. Results by group

| Group (`--only …`) | Test functions | Checks | Focus |
|---|---|---|---|
| `util` (+ `persistence`) | 8 | 311 | paths, names, sizes, time, offset parsing, settings / favorites / quick / recent / history persistence (incl. full worst-case lists), atomic write failure |
| `scan` | 14 | 428 | directory cache, sort/filter, scrolling frames, search, storage analyzer, duplicate scan & verification, text / hex / info / editor loaders, streaming text Find |
| `ops` | 30 | 571 | hash, create, rename, clipboard, single copy, every conflict choice, apply-to-all, recursive folder copy & merge, out-of-space, replace rollback, cancel mid-copy, move, trash, recycle restore/delete/empty, permanent delete, duplicate trash, editor save failure, batch trash/delete |
| `ui` | 20 | 2,457 | every screen and menu through injected key events on the fake 128×64 canvas: menu nav & targets, browse nav/selection/menus, copy-paste flow, conflict dialog, text input, quick access, search, storage, duplicates, recycle, favorites/recent/history, viewers/editor/hex, settings/about (4 pages), `ui.about_lines`, misc menus (6-row windows), Receive from Phone screens |
| `robust` | 8 | 658 | path traversal, protected areas, corrupt persisted state, caps & limits, storage write failures, interrupted job / power cut, missing SD root, very large folders |
| `share` | 22 | 1,091 | Receive from Phone over a fake BLE link: frame encoding/decoding, CRC and resync, single / multi-file / empty-file receive, name cleaning and unique names, every ACCEPT refusal, verification failure, out-of-sync DATA, write errors, cancel from either side, lost link, reply hold/retry flow control, parser resync, UI entry points and screens, text-line fit |
| `audit` | 30 | 770 | regression tests for every defect found by the multi-agent audits (see §5) |
| **Total** | **132** | **6,286** | |

The "test functions" column counts named `T_BEGIN("…")` sections (104 distinct `static` test
functions, since a few functions are called from more than one section and `util`/`persistence`
are two names for the same suite: util 8 sections / 4 functions, scan 14 / 7, ops 30 / 15,
ui 20 / 20, robust 8 / 8, share 22 / 22, audit 30 / 28); `share` and `audit` are compiled behind `#ifndef FMP_OS` only in the
host build and run against `tests/fake_share_link.c` instead of the real BLE profile. The `ui`
and `share` counts include the four Receive from Phone screens and their frame checks; the
`share` numbers are from the full run (`--only share` alone can differ slightly because some
checks depend on test ordering, e.g. the robustness group reports 658 in the full run and 659
when run alone).

"Checks" counts every `CHECK` / `CHECK_INT` / `CHECK_STR` assertion executed (failed checks are
printed with file, line, test name, actual and expected values).

## 3. What the suites cover

### util / persistence (311 checks)
- Path normalisation (`/ext/w/./sub/../inner.txt` → `/ext/w/inner.txt`, `..` never climbs past `/`),
  `fmp_path_valid` / `fmp_path_writable` / `fmp_dir_accepts_new_entries` for normal, root, internal
  and protected paths, `fmp_name_valid` for separators, control characters, trailing dots/blanks.
- `fmp_human_size` boundaries (`0 B`, `1023 B`, `1.0 KB`, `1.5 KB`, `10 KB` — two-digit values drop
  the decimal — through MB/GB/TB, integer-only), UTC conversion
  round trips (no `gmtime_r`), extension/type detection, `fmp_strlcpy`/`fmp_strlcat` truncation.
- Settings defaults and round trip, clamping of out-of-range persisted values; favorites
  add/duplicate/remove/limit/persistence with tab/newline sanitising; quick built-ins from
  detected folders, custom add/duplicate/limit/remove; recent de-duplication and ordering;
  history cap and ordering.
- Atomic small-file writer: a write-budget failure leaves the previous file intact and no
  `.write.tmp` behind.
- `fmp_parse_offset`: decimal only, refuses leading `+`/`-`, empty input, non-digits and overflow
  on the 32-bit `uint32_t` target.
- `fmp_path_join` refuses traversal names, empty names and over-long results, and trims trailing
  slashes on the directory.

### scan (428 checks)
- Sort orders on mixed folders/files, descending keeping folders first, type filter leaving
  folders visible, duplicate-name display, cache truncation flag.
- Scrolling: cursor/top for first page, last page, wrap-around in both directions, page frames.
- Search: all type filters, size and age filters, hidden files, non-recursive scope, result cap
  and `truncated`, cancel mid-scan, depth limit (folders deeper than 10 are not entered).
- Storage analyzer: totals, categories, largest files/folders sorted, extension table with
  overflow counter, empty card, cancellation, error state.
- Duplicate finder: size → hash → byte verification, unique files ignored, same-size different
  content not grouped, group/member limits, truncated flag, cancel and error states, and a
  file edited after the scan is caught by the byte-by-byte re-verification that runs before
  any copy is removed.
- Viewers: text paging, wrapping, tabs, line numbers, search-in-preview, preview cap; hex
  offsets, ASCII column, last partial row, page jump and clamp; info for files and folders;
  editor load limits (size, line count, writability, CRLF handling, trailing empty line).

### ops (571 checks)
- FNV-1a 64 test vectors; create file/folder, invalid names, existing targets.
- Rename success, conflict refusal, safe-overwrite path, protected source/target.
- Clipboard copy/cut/clear, cut of protected refused, copy of protected allowed.
- Copy file to new name, same name conflict options: **Keep Both** (default, `name (1).ext`),
  **Skip**, **Replace** (requires choice 3; backup removed on success), **Cancel**; Apply to All
  for each choice; multiple roots.
- Recursive folder copy, copying into an existing folder (merge), Replace on a folder merge,
  self-descendant refusal.
- Insufficient space: failure before publish, no partial destination, source intact.
- Replace failure: injected write limit after the backup rename → original destination restored,
  backup removed, job reports error.
- Cancel mid-copy of a large file → cancelled, no destination, no temp, source intact.
- Move file and folder (copy pass then delete pass), move conflict choices, move-into-self
  refused, merge into existing folder.
- Trash job (payload + meta, original removed), recycle restore, restore-all (conflicts kept
  under a new name), delete item, empty bin, permanent delete, restore into protected path /
  missing payload refused.
- Duplicate trash (recycle and permanent), refuse when all copies selected, refuse unverified.
- Editor save failure (injected) leaves original unchanged; successful save writes the joined
  lines and optional `.bak`.
- Batch trash and batch delete over several roots through the selection list.
- Full-queue edge cases: duplicate roots in one job, Move of a folder onto itself/its own parent
  refused, kind mismatch on overwrite refused in rename and restore, case-only rename, Restore
  All reporting failures, deep trees refused cleanly, recycle entries swept by Empty Bin,
  recycle cursor/newest-32 behaviour.

### ui (2,457 checks)
Every screen is reached through the real input path (`fmp_ui_input` with injected Short/Long/
Repeat events) and rendered through the real draw callback into the 128×64 fake canvas, which
flags any out-of-bounds pixel and checks one unified inset rule on **every** capture (no screen
has a footer bar):
- columns 0 and 1 never carry text — every 20-column row starts at x = 2, so the widest row
  ends at column 121 (21-character lines are not used anywhere);
- right-aligned text ends at column 124 for the 9-column title-bar right label and at column
  125 for info values, so columns 126 and 127 stay clear of text;
- the only pixels allowed in columns 0–1 or 126–127 are 9-row bars aligned to the 9-row grid
  (title bar rows 0–8; highlight bars rows 9–17, 18–26, …, 54–62) and the 2-px scrollbar in
  columns 126–127. A bar is recognised structurally: columns 0 and 1 are solid for ≥ 9 rows in
  a row (no glyph or stacked text line can do that), and the run has to be 9-aligned. The
  scrollbar is track rows 10–62 (`rows × 9 − 1` for six rows) and is only accepted when both
  columns are lit at the two ends of the track (rows 10 and 62), which no text row does;
- there is no footer anywhere. Every list and menu uses six rows (y = 10, 19, 28, 37, 46, 55;
  last highlight bar rows 54–62); the confirm dialog's buttons are at rows 50–59; the conflict
  dialog's two full-width option bars are rows 21–29 and 53–61 (the only full-width bars, and
  the only bars not on the 9-row grid); the Receive from Phone screen draws nothing below row
  53 and has no highlight bars or scrollbar; row 63 must be empty on **every** screen. There
  are no row-54 or footer checks any more — they were removed with the footer itself.
A failed frame check prints the screen number. Highlights:
- Main menu navigation, wrap-around, and every one of the 12 targets including Clipboard and
  About (pages 1 → 2 → 3 → 4 with Right/Down, back with Left/Up, clamped at both ends, OK/Back
  leave).
- Browse: enter/leave folders with cursor/top restoration, Right to enter folders, Left to parent
  and to main menu, selection mode (OK marks, Left exits), Select All / Deselect All / Invert /
  Select by extension (built-in and custom list), batch actions menu, item menus for files and
  folders (page menu on empty folder), sort and filter submenus, New Folder / New File prompts,
  Rename, Delete (trash/recycle off variants).
- Copy-paste flow with clipboard indicator, Paste here / Paste to root, Cut then paste (move).
- Conflict dialog driven by keys: Keep Both, Skip, Replace → confirmation, Apply to All toggle,
  Cancel; progress screen finish state.
- Text input flow: keyboard submit, cancel with Back while the keyboard is open, chained prompts
  (Quick path → label keeps the keyboard open).
- Quick access: built-in detection, open folder, add custom from browser, remove custom, item
  menu.
- Search form editing via fake keyboard, progress, results list, item menu (Open, Open Folder,
  Copy, Cut, Rename, Delete, Favorite, Info), page info, cancellation.
- Storage: start, progress, summary rows, largest-file menu, folder and extension lists.
- Duplicates: start, scanning, summary, group menu, group member toggling, item menu, delete
  confirmation for copies.
- Recycle bin: list, item menu (Restore / Delete / Info), page menu (Restore All / Empty Bin),
  delete confirmation, message + return to the bin.
- Favorites, Recent, History: open, remove, clear, details view; history records the operations
  performed through the UI.
- Text viewer (page, lines toggle, menu → editor), editor (edit line, add, delete, save confirm,
  discard confirm, backup toggle), hex viewer (paging, ASCII toggle, menu jump to page).
- `ui.edit_long_line`: a 600-character line is refused with "Cannot Edit Line" / "Line is too
  long." (no keyboard, line intact, editor not dirty) while a shorter line in the same file
  still edits and submits; a 511-character line opens the keyboard with all 511 characters and
  submits a replacement (regression test for audit D4).
- `ui.inset_worst_cases`: every screen is rendered, through the same frame checks, with
  worst-case content — 90-character file names with the cursor at the bottom, an action menu
  on a long name, Info for a file with `0xFFFFFFFF` size/mtime and a 60-character folder name,
  a confirm dialog with four lines including two of exactly 20 characters, all four Storage
  views with huge sizes, 39-character folder names, a 23-character extension and 65535 counts,
  the recycle bin with long names and 999 / 65535 hidden entries, 16 history records, the text
  viewer at 59999 pages / 52512 lines (pager shows only `52513`), at `1234/1668` (widest bare
  pager form) and at `Pg 1/15`, the hex view at
  the last page of a 4 GiB−1 file, the editor on an 8-line file with a 40-character name, a
  message with a 23-character title and five 20-character lines, and all four About pages.
- `ui.about_lines`: the About table (`fmp_about_lines[FMP_ABOUT_PAGES][FMP_ROWS + 1]`) has four
  non-empty pages, each NULL-terminated within six lines, every line ≤ 20 printable ASCII
  characters; page 1 names the app and `Version 1.1`, page 2 lists features, pages 3–4 are the
  "Receive from Phone:" guide with steps 1–5, `fmp_receive.html`, Chrome, `More...`,
  `Receive from` and `Connect`, and `5. Connect and send.` as the last drawn row.
- Settings: change each of 9 values, toggles, cycling sort/order, vibration flag, persistence
  across an app restart.
- Message screens (OK returns to the right screen), About paging.
- Six-row windows everywhere (no footer): `ui.misc_menus` checks the 6-row window on the
  10-entry folder item menu (Down ×5 keeps index 5 at top 0; one more Down reaches index 6 and
  moves top to 1; Up ×6 returns to 0/0) and renders it in between, so the frame checks see six
  rows, the scrollbar cap on row 62 and row 63 clear. The page menu, batch menu,
  select-by-extension menu and text-viewer menu captures are all held to the same rule, and
  the browse/settings/recycle/favorites/recent window positions in `scan`, `ui` and `audit`
  were moved to the sixth row (e.g. browse top = cursor − 5; recycle top clamped to count − 6).
- Receive from Phone screens (also driven through keys in `share.ui_*`): waiting / receiving /
  saved / failed, none of them drawing a footer or anything on rows 54–63.
- Text Find: matches that wrap onto continuation rows, sit behind expanded tabs or past the old
  column limit, with line numbers on; jumping to the right page.
- Results pruning after delete/rename, batch Delete honouring the active selection, leaving
  Select Mode from Results returning to Results, clamped list scroll after removals.

### robust (658 checks)
- **path_traversal** — 17 malformed paths rejected by `fmp_path_valid`, `fmp_path_writable` and
  `fmp_dir_accepts_new_entries`; normalisation; 19 invalid names; create/rename with traversal
  names, traversal folders, `/int`, `/media`, missing folders refused with nothing created;
  jobs with unsafe roots/destinations/self-descendants refused before doing any work; clipboard
  refuses invalid paths; browse/open refuse invalid paths; quick/favorites refuse `/int` and
  traversal; a valid copy still works afterwards.
- **protected** — the complete protection list; delete/trash/move/copy jobs on `/ext`,
  `/int` and system folders refused with every file intact; single ops refused; creating in
  protected folders refused while `/ext` and `/ext/apps` accept new entries; Cut of `/ext/apps`
  refused, Copy of its contents kept on the clipboard; Select All skips protected entries.
- **corrupt_state** — garbage in settings, favorites, quick, recent and history, plus eight
  damaged recycle entries (no meta, binary meta, escaping path, odd folder name, overflowing
  numbers, missing payload, stray file, protected original): app starts, every value is clamped
  or skipped, only sane recycle entries are listed, missing payload and protected originals fail
  with the right messages and move nothing, a valid entry still restores, listed entries can be
  deleted one by one, junk folders stay inert, and every affected screen renders cleanly.
- **caps** — oversized favorites/recent/history/quick inputs truncate to their limits; duplicate
  shortcuts are no-ops; built-ins cannot be removed; selection cap 64 with toggle-off; path list
  cap; string truncation; editor refuses > 8 KB, > 256 lines, missing files and `/int`; a single
  400-character line loads and saves intact.
- **write_failures** — injected byte budgets simulate a full card at every step: mid-copy failure
  (source intact, no destination, no temp), replace failure after backup (original destination
  content restored, bystander file untouched, no leftover), retry after space is freed succeeds
  and removes the backup, move failing in the copy phase keeps the source, trash with zero
  writable bytes rolls back (file remains, bin unchanged), editor save failure leaves the
  original byte-identical and `dirty = 1`, then succeeds with `.bak`; a two-file batch into
  limited space publishes at most whole files, never a truncated one.
- **interrupted_job** — a large copy is stopped mid-way without cleanup: the temp is present on
  disk, invisible in listings (with hidden files on or off) and reclaimed on the next folder
  load; a live job's temp is not touched by browsing; a fresh copy converges to a
  150,000-byte file identical to the source; retrying after a second simulated power cut yields
  a byte-identical 40 KB file.
- **missing_root** — the whole `/ext` tree is moved away (fake SD removal) while the app is
  running; the app is restarted: every menu target and every key press is harmless, browse shows
  "Cannot open folder", search/storage/duplicates report explicit error states and recover,
  recycle/favorites/recent render empty, folder creation fails with a message, jobs fail
  immediately, viewers/editor report Not Found, and after the card is put back all original data
  is intact and browsing/copying work again.
- **large_directory** — 404 entries in one folder: full listing, scrolling with real key presses
  (single wrap at 404, top tracking both directions, last-row alignment), filter with folders
  kept, search capped at 32 with `truncated`, cancellation, storage analyzer over 443 files
  (exact counts, sorted largest list, bounded tables), duplicate finder finds the single true
  pair among 443 files, refuses to trash all copies, trashes one into the recycle bin.

### share (1,091 checks)
All of `fmp_share.c` (the real framing and receive state machine) runs over the fake BLE link in
`tests/fake_share_link.c`, which keeps the last transmitted frame and a transmit count and lets
each test script the phone side (build and deliver INFO / DATA / END / CANCEL frames, hold or
refuse replies, inject garbage, simulate a missing link). This replaced the old Send to Phone
suite when the screen became Receive from Phone:
- Frame format (`share.crc16`): `"FM"` sync, type, little-endian length, payload,
  CRC-16/CCITT-FALSE with the standard `"123456789"` → `0x29B1` check vector; decoder rejects
  bad sync, unknown type, wrong length, bad CRC and payloads on types that take none.
- Single file (`share.receive_single`): INFO → ACCEPT [0] → DATA chunks at absolute offsets
  (≤ 128 bytes each) → ACK with the bytes received so far → END with size and FNV-1a 64 hash →
  DONE [index, 0]; the saved file is read back and compared byte for byte, the screen reports
  `Saved!` and `1 file(s) saved.` and the link is stopped on leaving.
- Multi-chunk and batch (`share.receive_multi`): a 300-byte file arrives as 128 + 128 + 44;
  in a two-file batch the screen stays on `Receiving...` between the files (header `i/n`), a
  good DONE for a non-last file returns to waiting for the next INFO, and `Saved!` appears only
  after the last DONE with `2 file(s) saved.`. Empty file (`share.receive_empty`): INFO with
  size 0 → ACCEPT → END → DONE 0 and an empty file on the card.
- Names: `share.unique_names` (existing `hello.txt` and `hello (1).txt` → `hello (2).txt`,
  plain names get ` (1)`, a dot-file keeps its name when numbered), `share.name_cleaning`
  (`a/b:c*d?e` → `a_b_c_d_e`, `../evil.txt` → `.._evil.txt` inside the open folder, control
  characters replaced, leading spaces dropped, trailing spaces/dots trimmed, a 126-byte wire
  name cut to 120 and saved, and the names that clean to nothing — "", "...", "   ", " . " —
  refused with ACCEPT [1] and "Bad file name"); existing files are never overwritten.
- `share.accept_refusals`: more bytes announced than the card can hold → ACCEPT [2] ("Not
  enough space"); a missing folder, the app's private folder and `/int` → ACCEPT [3] ("Cannot
  create file"); each refusal ends on `Receive Failed` with the reason, sends nothing else and
  leaves nothing on the card; `/ext` itself does accept a file.
- `share.verify_fail`: END hash mismatch, END `status` non-zero, an END that reports a shorter
  size than was received, and an END that arrives before all announced bytes → DONE [index, 1],
  the partial file is removed, the screen says "File did not verify"; a new session started
  right after an error succeeds.
- `share.out_of_sync`: DATA at the wrong offset, a zero-length or over-128-byte chunk, a chunk
  past the announced size, DATA after END and a second END → Flipper CANCEL, "Transfer out of
  sync", the partial file is removed.
- `share.write_error`: a storage write budget fails the first chunk or a later chunk → Flipper
  CANCEL, "Cannot write file", partial file removed.
- `share.phone_cancel`: CANCEL from the phone mid-file, while still waiting for INFO and while
  an ACCEPT is on its way out (the queued reply is dropped) → partial file removed, screen says
  "Cancelled from phone", nothing is sent back; a late CANCEL after the file was saved changes
  nothing and the next session starts clean. `share.flipper_cancel`: Back cancels (Flipper
  sends CANCEL, partial file removed, "Cancelled"), stays on screen to show the result, and a
  second Back/OK/Right leaves and stops the link; `fmp_share_free()` releases the buffers.
- `share.link_lost`: a lost link mid-transfer or while waiting → "Bluetooth link lost", partial
  file removed. `share.tx_flow_control`: while the transport holds a reply (`tx_busy`) or
  refuses it (`!s->tx` / flush fails), the same frame stays queued and is offered again next
  tick without losing it or advancing the phase.
- `share.parser_resync`: garbage before a real INFO frame is skipped; a DATA frame with a
  broken CRC is dropped and the retransmission works; byte-at-a-time delivery through
  `fmp_share_rx()` works; an INFO whose length field is `0xFFFF` does not run off the buffer
  and draws no reply; a second INFO during a file and an INFO shorter than 10 bytes are
  ignored; bytes arriving before the buffers exist are ignored. `share.begin_edges`: null or
  empty folder and an over-long folder path are refused with nothing allocated; an idle tick
  and cancel are no-ops; without a transport the ACCEPT is retried, not dropped, and installing
  a transport resumes exactly where it stopped; a restart right after Done clears
  `saved_count` and `error` and keeps the allocated buffers.
- UI: `share.ui_menu` (file item menu 9 entries, folder item menu 10, page menu has Receive
  from Phone at the documented position, the batch menus do not offer it, and the hold-OK path
  in an empty folder opens the page menu directly); `share.ui_single`, `share.ui_multi`,
  `share.ui_back` and `share.ui_failures` drive the whole flow by keys and ticks — entry from
  the page menu reached from an item's "More...", from an open folder and from an empty folder
  (OK opens the page menu directly), waiting /
  receiving / saved / cancelled / failed renders, Back cancel then leave, OK/Right leave, a
  read-only folder refused with "Cannot save here." / "Open another folder.", a missing
  transport reported as "Bluetooth not ready." / "Nothing was saved." with `FmpShareError`
  after the refused start, a file that fails verification (DONE [0, 1] goes out) and a link
  lost while receiving (partial file deleted).
- Layout (`share.text_lines_fit` and the frame checks in `capture()`): the nine fixed lines of
  the screen (`fmp_send_text_lines[]`: five waiting hints, "Keep phone nearby", the two done
  lines and "Nothing was saved.") are ≤ 20 characters and printable, and every error string
  the state machine can show fits the same 20 columns; the rendered waiting, progress, done and
  error frames keep columns 0, 1, 126 and 127 blank for rows 9–63 and rows 54–63 completely
  empty (no footer; 20-character copy at x = 2 ends at column 121; the progress bar spans
  x = 2..123 inside the same inset). The edge check covers grid and frame text alike.

### audit (770 checks)
Regression tests added for the multi-agent audits (round 1: 30 agents launched, 6 completed;
round 2: 50 agents launched, 2 completed; round 2 part B: six grouped agents started for 50
topics, 2 reported — see §5):

- **Replace / rollback (agents 24, 09):** replacing with itself refused; a partial Replace that
  fails after the backup restores the *previous* destination content; file↔folder Replace refused
  in the engine, in the dialog (`pending_replace_ok`) and with Apply to All; a failed or cancelled
  job removes recycle entries it created but never committed; Empty Bin sweeps orphaned
  subdirectories; teardown (`fmp_job_free`) rolls back; Move of a folder into its own parent is
  handled; favorite paths stay when only some Move roots completed.
- **Depth / cancel (agents 09, 24):** trees deeper than `FMP_JOB_DEPTH = 24` are refused with
  "Folder nesting is too deep" and nothing written; Cancel during the Move/Trash delete pass
  finishes deleting that root's source and then stops; duplicate roots in one job.
- **Paths (agent 01):** ` (N)` suffix on a long name fits `FMP_SEGMENT_MAX`; `fmp_path_join`
  plain-component rules; loaders reject non-`/ext` paths.
- **Persistence buffers (agent 27):** a maximum favorites list (10 long labels and `/ext`
  paths), quick list (6 custom shortcuts) and recent list (8 long paths) each saves completely
  and loads back with every record and long paths intact; a foreign file that fills a buffer
  with no trailing newline never produces a torn entry.
- **Recycle / single ops (agent 10):** single rename and restore kind mismatch; case-only rename
  (`file.txt` → `File.txt`) on the host's case-insensitive volume; recycle cursor and window
  survive reloads; newest 32 entries kept with `hidden` count and `+N older`; Restore All counts
  failures in the message; restore-replace with a vanished original reports the real result and
  names the restored item.
- **UI flow (agent 17):** batch Delete uses the active selection; leaving Select Mode from
  Results returns to Results; Results are pruned after jobs; list top clamped after
  Favorites/Recent/Quick removals.
- **Text Find / line numbers (agent 27):** Find matches that wrap onto continuation rows, sit
  behind expanded tabs or sit past column 239, with line numbers on; line numbers past 9,999
  use the 32-bit counter and the wider gutter for 5- and 6-digit numbers. The basic Find
  cases (case-insensitive, repeat search, no match, empty query) remain in `scan`.
- **Round 2, constants (agent 50):** `audit.long_extension_buckets` — `.jpeg2000`, `.jpeg2001`
  and `.JPEG2000` land in distinct buckets with their own counts and byte totals; a
  23-character extension gets its own bucket, a 24-character extension sharing those 23
  characters files under the 23-character key, and one that differs at character 23 does not.
  (On the old 7-character key `jpeg2000` and `jpeg2001` both became `jpeg200` and merged.)
- **Round 2 part B, scanners / data (agent D):** `audit.storage_top8_by_size` — the "Folders by
  Size" list keeps the eight largest folders regardless of the order entries are read, a later
  larger folder replaces the smallest kept one, and equal sizes keep the earlier folder;
  `audit.hex_pages_u32_max` — a file of `0xFFFFFFFF` bytes has 268,435,456 pages, the last page
  reads the final bytes, and the byte just before the 32-bit wrap boundary still maps to its
  own page; `audit.text_gutter_wrap` — rows with 4-, 5- and 6-digit line numbers wrap at
  16 / 15 / 14 columns so no character is lost, and the preview size is exact. (The 512-byte
  edit limit and the pager behaviour are covered in `ui.edit_long_line` and
  `ui.inset_worst_cases` (the pager then shared the footer; it moved to the title bar's
  9-column right label when the footer was removed later).)
- **Round 2 part B, rendering (agent F):** the layout fixes are enforced by the frame checks in
  `ui` on every capture, plus the worst-case renders of `ui.inset_worst_cases` listed above
  (at the time: confirm buttons ending at row 53 with row 54 blank, About re-flowed to
  20-character lines, Info name/value split, centred/duplicate/storage lines fitted, all text
  at x = 2, footers with `Hold:Menu` and the pager forms `Pg 3/15` / `52429/52429` / bare page
  number — the footers and the row-54 rule were removed later, see the last rows of the
  table in §5; text paging is now six rows per page, so the largest preview is 21,846 pages).

## 4. Screenshots

`run_tests.sh` runs `screenshots_capture()` (in `tests/test_ui.c`), which drives the same UI
through real key events and dumps `fake_render()`'s 128×64 framebuffer as PBM after each step.
`tests/pbm_to_png.py` (stdlib only: `zlib` + `struct`) scales each frame 3× to
`docs/screenshots/NN_name.png` with the Flipper orange backlight. 65 frames are produced:
main menu, browse root / select / batch / item menus / page menu / select-by-extension / filter,
quick access + item menu, search form / progress / results / result menu, storage start /
scanning / summary / largest + menu / folders / extensions, duplicates start / scanning /
summary / group menu / group / item menu / delete confirm, recycle bin / item menu / page menu /
delete confirm, text viewer / lines / menu, editor / menu / save confirm / discard confirm, hex /
no-ASCII / menu, file info, folder info, favorites + menu, recent + menu, history + details,
settings, about pages 1–4 (`53_about_page1`, `54_about_page2`, `64_about_page3`
"Receive from Phone" steps 1–2, `65_about_page4` steps 3–5), progress, conflict, replace
confirm, message, clipboard menu, Receive from Phone: waiting for the phone / progress / saved /
failed (`60_receive_waiting` … `63_receive_error`).

They are renderings of the host fake canvas, not photographs of a device screen; layout, text
and icons are produced by the same draw code that runs on the Flipper.

`tools/gen_gallery.py` turns this folder into the gallery page `docs/index.html` (all 65 frames in
12 groups with captions, plus the two phone-page renders) and, with `--poster`, the curated
compilation `docs/overview.png` (21 frames in 7 groups, 2528×4446 px). No host test covers that
HTML/PNG output; it was checked in headless Chrome (images, links, anchors, overflow) as noted in
the table below. Re-run the generator after any capture that changes a frame's look.

## 5. Defects found by the tests and fixed

| Area | Defect | Fix |
|---|---|---|
| Text input | Chained prompts (Quick Access path → label) closed the keyboard after the first submit because the callback always switched back to the main view | Switch only when no follow-up prompt is active |
| Favorites / Recent | Returning from an item jumped the cursor to the top; deleting the last favorite could leave the index out of range | Loaders keep cursor/top and clamp them |
| Favorites | Adding an existing favorite reported "added" | Duplicate check first → "Not Added" |
| Recent | Opening text/hex viewers did not record the file | `fmp_open_path` records every successful open |
| Browse | `.fmp-part*` files from an interrupted copy stayed visible (with hidden files on) and wasted space | Hidden and removed on folder load when no job is active; live job temps untouched |
| Messages | Backup notice exceeded the line width (21 characters then, 20 now) | Shortened |
| Paths | Paths containing a backslash were accepted as literal names | `fmp_path_valid` refuses `\` and control bytes |
| Clipboard | Copy accepted invalid/un-normalised paths | All paths validated in `fmp_clip_set` |
| Quick / Favorites | Shortcuts and favorites could point into `/int` | Restricted to `/ext` (`fmp_path_on_ext`) |
| History | A corrupt `type` value above 9 was accepted and rendered with the wrong icon | Unknown kinds are skipped on load |
| UI | The 9×9 icon on the highlighted row poked one pixel below the 9-px highlight bar (looked clipped on the selected row) | Icons anchored at `y - 1`, inside the bar |
| UI | Storage "Used" row truncated the total (`133 GB / 4..`) | Compact `133GB/460GB` format fits the 12-char column |
| UI | Duplicate group footer hints overlapped | Shortened to `OK:Toggle` / `Hold:Menu` |
| Firmware build | `fmp_buf_append`'s `buf` parameter unused under `-Werror=unused-parameter` | Explicit `(void)buf` |
| Audit / cancel (agent 24) | A failed Replace could leave the destination in a half-replaced state; recycle entries created by a job that failed or was cancelled stayed in the bin; Empty Bin left orphaned subfolders behind | Item-level rollback snapshots root names before Replace/Move/Trash; uncommitted recycle entries are dropped on failure/cancel and on job free; Empty Bin sweeps subdirectories |
| Audit / job engine (agent 09) | Replace could put a file over a folder or an item over itself; recursive size measurement used the 8 KB stack; Cancel during the delete pass of a Move/Trash root could leave the source half-deleted; restarting a job left the old one active; favorites were rewritten even when a Move root had not moved | `pending_dst_dir` / `pending_replace_ok` + "Cannot Replace" at dialog and engine; iterative `fmp_measure_tree` with `FMP_JOB_DEPTH = 24`; source deletion finishes before a deferred cancel; old job is cancelled cleanly on restart; favorites updated only when the root really moved |
| Audit / paths (agent 01) | Single path components could exceed the 200-character segment limit; `fmp_path_join` accepted traversal names and trailing slashes; loaders could admit non-`/ext` paths; conflict titles were misleading | `FMP_SEGMENT_MAX` enforced in `fmp_name_valid`, `fmp_path_normalize`, `fmp_path_join` (plain component, trailing `/` trimmed) and `fmp_unique_dir_entry` (stem shortened); `fmp_path_on_ext` in loaders; "Folder Exists" / "File Exists" / "Replace Not Allowed" / "Cannot Replace" |
| Audit / recycle & single ops (agent 10) | Rename-overwrite and restore-replace could swap a file for a folder; Restore All hid failures; a restore-replace with a vanished original claimed success; the recycle cursor jumped on reload; the list depended on readdir order; case-only rename failed on case-insensitive volumes | Kind check in `fmp_op_rename`, `fmp_restore_low` and the recycle item menu; `fmp_op_restore_all(..., &failed)` with packed message lines; vanished-original branch reports the real restore result; `fmp_recycle_load` keeps cursor/top and selects the newest 32 by `(when, entry)` with `hidden`; `.fmp-rename-tmp` in-place two-step for case-only renames |
| Audit / UI flow (agent 17) | Batch Delete could act on a stale pending list; exiting Select Mode from Results landed on the wrong screen; Results kept vanished entries after jobs; list scroll stayed out of range after removing favorites/recent/quick items | Batch Delete uses `app->select_active ? selected : pending_paths`; `FmpActSelectExit` returns to Results; `fmp_results_prune()` + `fmp_clamp8()` after jobs and removals |
| Audit / persistence & parsing (agent 27) | Fixed 1–1.5 KB buffers truncated full favorites/quick/recent lists; a cut-off last line could be accepted as a path; text Find could miss matches on wrapped rows, behind tabs or past column 239; line numbers overflowed 16 bits and collided with the text; `fmp_parse_offset` accepted signs and overflow | Heap buffers sized `records × record_max + 1` with `fmp_read_small_store()` dropping a torn last line; `fmp_text_find` rewritten as a streaming matcher with the viewer's exact wrapping (16/21 columns, tab expansion, `\r` skipped, 39-char query); `uint32_t` line counters, `row_line[]`, gutter shifts for 5/6-digit numbers; signs rejected, `errno`/`ERANGE` checked, 32-bit range guarded |
| Screenshot review / phone screen | Two fixed lines were longer than the line width ("The phone received and" 22, "Nothing was changed on SD." 26) and were drawn cut off as "The phone received an" / "Nothing was changed o"; the footer glyphs at y = 57 touched the bottom edge of the 64-px screen | Copy shortened and all fixed phone-screen lines moved into `fmp_send_text_lines[]`; `fmp_d_footer` raised to y = 55 (two blank rows below); `share.text_lines_fit` checks lengths and rendered edges. The copy was rewritten when the screen became Receive from Phone (see the last rows of this table) |
| Screenshot review / footer (user report) | The footer's left label was drawn from x = 0 and so touched the left edge of the screen; a long left label could also run into the right-hand hint | `fmp_d_footer` starts the left label at x = 2 and fits it to the columns left of the right hint; `capture()` in `tests/test_ui.c` asserts on every frame that columns 0, 1 and 127 are clear in rows 55–61 and rows 62–63 are empty. (This was the first step; the unified inset rule below tightened it to 20-column rows at x = 2 ending at column 125 on the right.) |
| Audit round 2 / constants (agent 50) | Storage Analyzer buckets were keyed by only the first 7 characters of the extension, so distinct long extensions (`.jpeg2000` / `.jpeg2001`) were merged into one count and byte total; `fmp_dir_has_exact()` read directory names into a 201-byte buffer while FAT long names can reach 255 characters | `FmpExtStat.ext` is `FMP_EXT_KEY_MAX` (24) bytes so the whole extension (up to 23 characters) is the key (display still fits 8); `fmp_dir_has_exact()` uses `FMP_PATH_MAX`; regression test `audit.long_extension_buckets` (the buffer change is defensive — the host shim skips over-long names rather than truncating them) |
| Audit round 2 / documentation (agent 31) | 17 statements in `docs/TECHNICAL.md` did not match the code (copy from protected paths, temp/backup file names, clipboard clearing, history `ok`, search scope and matching, duplicate-finder phases, confirm-dialog default, message line count, job failure strings, `recent.txt` paths, directory-cache duplicates, path depth, host-harness details, BLE advertised name, share tick reception) | Each claim was re-checked against the source and the document corrected; the module line-count table was refreshed |
| Audit round 2 part B / confirm + footer (agent F1, high) | Confirm dialog buttons were 12 rows tall from y = 46, covering rows 46–57 and drawing on top of the footer text at y = 55 | `FMP_CONFIRM_BTN_Y = 44`, `FMP_CONFIRM_BTN_H = 10` (rows 44–53); row 54 is blank and the footer stays at y = 55; the frame check flags any pixel in the row-54 band and any footer text outside columns 2..125 |
| Audit round 2 part B / centred text (agent F2, high) | `fmp_d_text_center` pinned any string wider than the screen to x = 0, touching the left edge | `fmp_d_fit_center` fits the string to 20 characters first and clamps x to ≥ 2 |
| Audit round 2 part B / Info values (agent F3, med) | Info "Modified" value started at a fixed x = 46 and could touch or overlap the key | `fmp_d_name_value`: name at x = 2 (≤ 8 characters), value right-aligned to column 125 and fitted to the 11 remaining columns |
| Audit round 2 part B / About + plain lines (agents F4, F5, low/med) | About lines were clipped mid-word ("No network, no teleme", "Browse, copy, move, r", "small text files, his"); "of same-size candidates" and "Scanning, please wait..." were cut at the right edge, and 10-digit counters in the search/duplicate/storage screens could run past it | About pages re-flowed to 20-character lines on rows 11..47; copy shortened to "of same-size files" and "Scanning, please wait"; counters and Send progress lines drawn through `fmp_d_fit` |
| Audit round 2 part B / 1-px inset (agent F6, low) | Header title, text viewer without line numbers, hex offsets/"Pos", history label and editor line numbers were drawn at x = 1, one pixel left of body text | All moved to `FMP_TEXT_X = 2`; the header title is fitted to the columns left of its right label; viewer/hex/editor row widths stay tied to their gutters |
| Audit round 2 part B / hex pages (agent D1, low/med) | `(size + 15U) / 16U` wrapped in 32 bits, so a file of `0xFFFFFFF1..0xFFFFFFFF` bytes reported 0 pages in hex view | `fmp_hex_page_count()` computes the count in 64-bit arithmetic (268,435,456 pages at the 4 GiB−1 clamp); the footer falls back to the bare page number when the pair is too wide; test `audit.hex_pages_u32_max` |
| Audit round 2 part B / top folders (agent D2, med/low) | "Folders by Size" listed the first 8 folders in readdir order and ignored later, larger ones | `fmp_storage_add_top` keeps the 8 largest by size (a later folder replaces the smallest kept; ties keep the earlier folder); test `audit.storage_top8_by_size` |
| Audit round 2 part B / line-number gutter (agent D3, low) | Rows with 5- or 6-digit line numbers kept 16 text columns while the gutter grew, so the last 1–2 characters were not drawn (page builder and Find) | `fmp_text_wrap_cols()` (20 / 16 / 15 / 14 columns) shared by the page builder and `fmp_text_find`; text moves right with the gutter; test `audit.text_gutter_wrap` |
| Audit round 2 part B / editor line length (agent D4, low, data loss) | Editing a line of 512 bytes or more opened the 512-byte text input with the line silently truncated, so saving lost data | `FmpActEditLine` refuses `len >= FMP_INPUT_MAX` with "Cannot Edit Line" / "Line is too long."; the line is untouched, the editor stays clean and other lines remain editable; test `ui.edit_long_line` |
| Audit round 2 part B / footers + unified inset (user report, follow-up) | Footers with the 8-character room left by `Hold OK:Menu` cut dynamic labels to "14 shor.." / "16 reco.."; a few rows still used 21 characters at column 126; confirm/dialog spacing was not uniform | Scrolling lists and pagers carry the 9-character `Hold:Menu` (11 columns of left room), quick shows "%u saved", recycle shows "9999+ older" above 9999, text/hex pagers share `fmp_d_pager_text()` ("Pg 3/15" / "52429/52429" / bare page); every text row is 20 columns at x = 2, right-aligned text ends at column 125, row 54 is blank, footers sit on rows 55–61; all 63 PBMs rescanned with 0 issues and `ui.inset_worst_cases` added |
| User request / Receive from Phone (2026-12-23) | Send to Phone (Flipper → phone) was the wrong direction: it needed the phone to receive and save files, while the requested flow is phone → Flipper without cable, GPIO module or the Flipper mobile app | Send to Phone removed and replaced by Receive from Phone over the same private BLE profile (`fmp_share_ble.c`, adv name `FMPro`, service `8fe5b3d5…`, TX `…61fe0000` notify / RX `…62fe0000` write, own bonding keys, stock profile restored on leaving). `fmp_share.c` rewritten as a receive state machine (INFO/DATA/END/CANCEL in, ACCEPT/ACK/DONE/CANCEL out, stop-and-wait, 128-byte chunks, CRC-16 and FNV-1a 64 checks, safe unique names, protected folders refused before the link starts, only verified files kept); `fmp_receive.html` is now the phone sender page (Web Bluetooth); `fake_share_link.c` scripts the phone side; `tests/test_share.c` rewritten (22 sections / 1,091 checks in this run) and screenshots 60–63 regenerated as `60_receive_waiting` … `63_receive_error`. BLE pairing, the MTU needed for a 143-byte DATA frame and the page in a real browser remain untested on hardware |
| Version bump 1.1 (2026-12-23) | The manifest still said 1.0 while the receive feature was a new, incompatible feature set | `fap_version="1.1"` in `application.fam` and `FMP_APP_VERSION "1.1"` (the About page draws `Version 1.1`); the FAP description now says "receive files from a phone"; FAP rebuilt and copied to `dist/` (144,984 bytes at that point, SHA-256 `8d70f04273fc93b0ea970ae9631bd776738298894467dba98d3fe2d56df42ad3` at that point); no behaviour changed apart from the version string |
| User request / footer removal on action menus and the Receive screen (2026-12-23) | The bottom bar crowded out content: "Back:Cancel" on the Receive screens and "n/m  Back" on the page and other action menus; the request was to remove those footers to make space | Action menus draw no footer and use six rows (`FMP_MENU_ROWS = 6`, y = 10, 19, 28, 37, 46, 55, last highlight bar ending on row 62, scrollbar track rows 10–62, row 63 empty); `fmp_move8_rows()` keeps the window on the cursor from the seventh entry (checked in `ui.misc_menus`); the Receive from Phone screen draws no footer in any state (rows 55–63 empty); `capture()` accepts row 62 only on the action menu and still requires row 63 empty on every screen; all other screens keep their footers (superseded by the next row) |
| User request / footer removed on all screens + About receive guide (2026-12-23) | The bottom bar ("OK: open  Back: exit") was still drawn on the other screens; the request was to remove it for all pages. The About screen had two pages and did not say how to receive a file from a phone | `fmp_d_footer()`, `FMP_FOOTER_Y`, `FMP_FOOTER_LEFT_COLS` deleted; every list and menu uses six rows (`FMP_ROWS = 6`, `FMP_MENU_ROWS = FMP_ROWS`, y = 10..55, last highlight bar rows 54–62, row 63 empty, scrollbar track rows 10–62); what the footer said moved into the title bar's 9-column right label (`FMP_HEADER_RIGHT_COLS = 9`: `%u saved`, `Cancelled`, `%u files`, `%u items` / `+N older` / `99+ older`, `Pg c/t` → `c/t` → `c`, `L{cur}/{count}*`, `idx/9`, `page/4`, `N%`); browse item count, history count, `N found`, `Find`, `HEX` and `Edit: ` dropped; confirm buttons moved to rows 50–59; text preview pages now hold 6 rows (`pages = ceil(rows/6)`, hit page = row/6, max 21,846 pages); About is 4 pages (`FMP_ABOUT_PAGES = 4`, `fmp_about_lines[4][7]`), page 3 = copy `fmp_receive.html` to the phone and open it in Chrome/Edge, page 4 = hold OK → More... → Receive from Phone → Connect and send; Left/Up/Right/Down step and clamp (`fmp_in_about`); `capture()` rewritten (no footer concept, row 63 empty, 9-aligned bars, scrollbar via end caps), `ui.about_lines` added, window/top/paging expectations updated across `scan`, `ui` and `audit`, screenshots 53/54 recaptured and 64/65 added (65 total) |
| User request / phone sender page redesign + new launcher icon (2026-12-23) | The phone page was plain stacked panels with no icon, cramped on a portrait phone; the 10×10 launcher icon was an abstract spiral | Page rebuilt around the Flipper's LCD palette (warm black, `#ff8200`, off-white): inline-SVG folder mark + favicon from the same 10×10 grid as `icon.png`; status dot and Connect/Disconnect on one row (stacked < 360 px); four numbered steps in a card that hides once connected (`main.linked`); dashed *Choose files* zone showing count, total size and first three names; 48 px buttons; transfer card driven by `setProgress(pct, state, label)` → `#transfer[data-state]` `idle`/`busy`/`done`/`stop`/`fail` with a large percentage and a segmented bar (orange → green verified, red failed, grey stopped); sent files as name + size + status; Activity folded into `<details>`; portrait layout with `100dvh`, safe-area padding, tighter spacing ≤ 480 px, `scrollIntoView` on send start, reduced-motion support. Protocol functions, `safeName()`, constants and button labels are byte-identical to the previous version. `FAP_ICON` in `tools/gen_assets.py` is now a folder with a tab and two file lines → `icon.png` 112 B, FAP rebuilt at the same 143,248 B with SHA-256 `1daffb5d9b320fb06415f2691f989e8c45146407accb7e98d6970f5289ee5289` (old icon builds the old SHA `d431aa10…`); `src/fmp_icons.h` unchanged. No host test covers the HTML styling; checked in headless Chrome 159 at 320/360/390/500 px with harness states driven through the page's own functions (no script errors); host suite unchanged at 6,286 checks |
| User request / screenshot compilation for GitHub Pages (2026-12-23) | The 65 test renders existed only as loose PNGs and the README showed four of them; there was nothing to put on a GitHub page | Added `tools/gen_gallery.py` → `docs/index.html` (32,747 bytes: header, chips, buttons, TOC, overview poster, 12 groups of all 65 screens with captions, phone-page section; relative image paths; repository links `../dist/file_manager_pro.fap` and `../tools/phone/fmp_receive.html` rewritten to `github.com/<user>/<repo>/blob/main/…` only on `*.github.io` hosts) and `docs/overview.png` (2528×4446, 21 curated screens in 7 groups, rendered by two-pass headless Chrome 159; the first poster build was a single tall page — the height had to be measured with `--dump-dom` before `--screenshot` could capture the whole thing, since no image library is installed). The generator asserts `CAPTIONS` and `GROUPS` cover frames 01–65 exactly once. Headless Chrome check: 68 images all load, no horizontal overflow at 390/768/1280 px, 13 anchors resolve, every relative link exists. No `src/` change: FAP unchanged (143,248 bytes, SHA-256 `1daffb5d…`), host suite unchanged at 6,286 checks. Untested: serving `docs/index.html` from a real GitHub Pages host (the `*.github.io` link rewrite) |

Audit coverage, stated plainly: in round 1, six of 30 requested agents produced a report (the
other 24 were refused by the agent-pool limit); in round 2, **two of 50** requested agents
produced a report (agent 31: `docs/TECHNICAL.md` accuracy; agent 50: constants and buffer
sizes) and the other 48 came back "All runs are busy" with no report. Round 2, part B started
**six grouped agents for 50 topics** and **two reported** — F (rendering inside the frame) and
D (scanners, persisted data, memory safety) — with 6 and 4 confirmed defects, all fixed; the
other four (A, B, C, E) were refused with "All runs are busy" and produced no report, so the
topics assigned to them were **not** independently reviewed in part B. Both reports that did
arrive were checked against the source and the rendered frames before their fixes were applied.

What is enforced by the tests rather than by hand: the unified inset rule (columns 0–1 clear,
20-column rows at x = 2, right-aligned text ending at column 124/125, only 9-aligned bars (title
bar rows 0–8, highlight bars from row 9 and on the 9-row grid) and the 2-px scrollbar (end caps
at rows 10 and 62, accepted on rows 10–62) allowed in the outer columns, the conflict dialog's
full-width option bars on rows 21–29 and 53–61, the confirm buttons on rows 50–59, no footer on
any screen, and row 63 empty everywhere) is asserted in `capture()` on every frame of every UI
test, and all 65 PBM files were also re-scanned independently after the last run (0 issues; the
only rows outside the 9-row grid are the two conflict option bars at 21–29 and 53–61, as
intended). The README/TESTING numbers come from a fresh full run (6,286 checks, 0 failures) and
a fresh firmware build (`dist/file_manager_pro.fap`, 143,248 bytes, version 1.1, SHA-256
`1daffb5d9b320fb06415f2691f989e8c45146407accb7e98d6970f5289ee5289`).

## 6. Not covered / not verified

- **Real hardware**: nothing in this report was executed on a Flipper Zero. Compilation, linking
  and `APPCHK` used the real Momentum SDK and API tables, but runtime timing, 8 KB stack depth,
  vibration patterns, real SD-card latency/errors, a physically removed card during a write, and
  the look of the actual LCD were not observed.
- **Real Momentum file browser coexistence**: the FAP has a unique app id and installs under
  `apps/`, and does not touch stock browser files, but it was not launched on a device next to
  the stock browser.
- **Fake storage fidelity**: the fake mirrors the SDK semantics the app relies on (`rename`
  overwrites, `rename_safe` fails with `FSE_EXIST`, stat/dir/timestamp/fs-info) and injects byte
  budgets, but it is not FatFS: cluster-level corruption, long-name quirks and real `statvfs`
  values are out of scope (screenshots show host disk sizes for that reason).
- **Receive from Phone on hardware**: `fmp_share.c` and the UI are tested over
  `fake_share_link.c`; the real BLE serial profile (`fmp_share_ble.c`) compiles against the
  Momentum SDK and passes `APPCHK`, but GAP/GATT advertising, bonding/pairing with a phone, the
  pairing PIN dialog, ATT MTU negotiation (a 143-byte DATA frame in one GATT write needs an ATT
  MTU of at least 146 bytes, well above the BLE minimum of 23), notification chunking, transfer
  speed, the 15 s reply timeout in practice, and the stock BLE profile being restored so the
  Flipper mobile app reconnects were never exercised on a device.
- **Phone sender page**: `tools/phone/fmp_receive.html` was rendered and script-checked only in
  headless Chrome 159 on the desktop (phone-width iframes at 320, 360 and 390 px, and 500 px),
  with its idle, connected, sending, done, failed, long-name and log-open states driven through
  its own functions — no script errors and no horizontal overflow at those widths. It was never
  opened on a real phone browser against a Flipper: Web Bluetooth availability (Chrome/Edge
  only, secure context or local file), the pairing prompt, the GATT write fallbacks
  (write-without-response → write-with-response → whichever the characteristic offers),
  multi-file selection, the smooth scroll on send start, and the favicon on a `file://` page
  are unverified.
- **Fuzzing**: malformed persisted files are tested with hand-written corruption cases, not a
  fuzzer; the "FM" parser is tested with hand-written corrupt frames and a resync case only.
- **Performance**: timing numbers were not measured on the device; the host runs under
  sanitizers, so timings there are not representative.
