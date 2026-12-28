# File Manager Pro — Technical Documentation

Target: Flipper Zero, Momentum firmware `dev` (`d3f89df`, API 87.1), FAP API (`furi`/`gui`/`storage`
exported symbols only). Single external application, `file_manager_pro.fap`, 143,248 bytes, version 1.1 (loaded sections: `.text` 68,052 + `.rodata` 13,312 + `.ARM.exidx` 8 + `.bss` 8 = 81,380 bytes; SHA-256 `1daffb5d9b320fb06415f2691f989e8c45146407accb7e98d6970f5289ee5289`).

## 1. Architecture at a glance

```
                 ┌──────────────────────────── file_manager.c ───────────────────────────┐
                 │  file_manager_app()  →  View (one custom canvas) + 33 ms timer        │
                 │  view draw cb → fmp_ui_draw()      view input cb → fmp_ui_input()     │
                 │  timer cb → fmp_ui_tick()          TextInput cb → fmp_text_input_cb() │
                 └───────────────┬───────────────────────────────┬───────────────────────┘
                                 │                               │
                     ┌───────────▼──────────┐         ┌──────────▼───────────┐
                     │      fmp_ui.c        │         │   fmp_ui_flow.c      │
                     │ 27 screen drawers,   │         │ input state machines,│
                     │ 5x7 font, 9x9 icons, │         │ menus, actions,      │
                     │ header/labels/scroll │         │ navigation, tick     │
                     └───────────┬──────────┘         └──────────┬───────────┘
                                 │                               │
              ┌──────────────────┴───────────────┬───────────────┴───────────────┐
              │                                  │                               │
     ┌────────▼─────────┐              ┌─────────▼─────────┐          ┌──────────▼────────┐
     │   fmp_scan.c     │              │    fmp_ops.c      │          │   fmp_util.c      │
     │ dir cache,       │              │ single ops,       │          │ paths, names,     │
     │ search, storage, │              │ recycle bin,      │          │ sizes, time,      │
     │ duplicates, text │              │ job engine,       │          │ settings, favs,   │
     │ /hex/info/editor │              │ conflicts, dup    │          │ quick, recent,    │
     │ loaders          │              │ actions, editor   │          │ history, atomic   │
     │                  │              │ save              │          │ small-file write  │
     └──────────────────┘              └───────────────────┘          └───────────────────┘
```

- **One View, one draw callback.** All 27 screens are drawn with `canvas_*` primitives onto the
  128×64 1-bit canvas: inverted 9-px header bar (rows 0–8) with an optional right label
  (page counters, pager, item counts, percent), then **six rows of 9 px on every list and
  menu** (`FMP_ROWS = 6`, `FMP_MENU_ROWS = FMP_ROWS`, text at y = 10, 19, 28, 37, 46, 55;
  highlight bar drawn one pixel above the text, so the last bar ends on row 62 and row 63
  stays empty). No screen has a footer bar; right-edge scroll indicator
  (`fmp_d_scroll`, track rows 10–62), 5×7 pixel font (`fmp_font.h`), 9×9 XBM type
  icons (`fmp_icons.h`, anchored at `y - 1` so the 9 px icon sits inside the 9 px highlight bar).
- **Input** is translated into an `InputEvent` (key + Short / Long / Repeat) and dispatched by
  screen through `fmp_ui_input()`. `FMP_EV_TAP(event)` accepts Short and Repeat so lists scroll
  when a key is held.
- **Time-sliced work.** Copy/move/trash/delete jobs, search, storage scan and duplicate scan are
  state machines. The 33 ms timer tick advances one small slice each call, so a redraw and a
  Back press are never blocked for long. The tick also pumps progress redraws and job state
  changes back into the UI.
- **Text input** uses the native `TextInput` module. The app's view is swapped to the text-input
  view while a prompt is open; `fmp_text_input_cb` stores the string, returns to the main view
  only if no chained prompt is pending (Quick path → label is a two-step chain), and then calls
  `fmp_ui_input_done()`.
- **No dynamic UI work in draw code.** Draw routines only read state. All scanning, loading and
  mutation happens in input handlers, ticks or loaders called before a screen is entered.

## 2. Module responsibilities

| File | Lines | Responsibility |
|---|---|---|
| `src/fmp.h` | 1173 | Constants, enums, all state structs, all prototypes. Single source of truth. |
| `src/file_manager.c` | 188 | App entry, View/timer/TextInput wiring, event dispatch, host-test alloc hooks. |
| `src/fmp_util.c` | 1258 | Path normalisation/validation/protection, name validation, `fmp_human_size`, UTC conversion without `gmtime_r`, settings/favorites/quick/recent/history load & save, clipboard text helpers, number/offset parsing. |
| `src/fmp_scan.c` | 1620 | Directory cache (sort/filter/display names), recycle-bin load (newest 32, cursor kept), search state machine, storage analyzer (top-8 folders kept by size), duplicate finder (FNV-1a 64 of every non-empty file → groups by size+hash → byte-by-byte verify), text/hex/info/editor loaders, streaming text Find. |
| `src/fmp_ops.c` | 1927 | Create/rename (kind-safe), recycle primitives, restore/delete/empty, single-item duplicate actions, **job engine** (rollback, conflicts, depth 24), conflict replies, editor save, selection helpers. |
| `src/fmp_share.c` | 534 | Receive from Phone: CRC-16/CCITT-FALSE, "FM" frame encoder/decoder, 256-byte RX ring, receive state machine (name cleaning, unique destination, ACCEPT/ACK/DONE/CANCEL replies, verification; transport-agnostic, runs on the host tests). |
| `src/fmp_share_ble.c` | 212 | Receive from Phone: private BLE serial profile (firmware build only): GAP/GATT service, notifications, RX callback, own bonding keys, stock profile restored on stop. |
| `src/fmp_ui.c` | 1447 | Draw helpers (shared 2-px text inset, fitted title bar with a 9-column right label, pager text, gutter, top-8 list, 6-row scroll indicator on rows 10–62), the 27 `fmp_draw_*` screen routines (incl. `fmp_draw_send`, `fmp_draw_action_menu`, `fmp_draw_about` with the `fmp_about_lines` table), action-id → label table. |
| `src/fmp_ui_flow.c` | 2856 | Per-screen input handlers, menus, action dispatch, navigation stack, tick, job↔UI sync, Receive from Phone entry and input, results pruning. |
| `src/fmp_font.h`, `src/fmp_icons.h` | 111 + 46 | Generated by `tools/gen_assets.py` (stdlib Python). Do not edit by hand. |

All source files together: 11,372 lines (the 9 `.c`/`.h` files above plus the two generated headers).

`scream`/`gui` widgets other than the canvas and `TextInput` are not used; there is no dependency
on the stock file browser or its internal headers.

## 3. State model

`FmpApp` (allocated once at start) is 7,520 bytes on the ARM build (7.7 KB on the 64-bit host) and holds the small, always-needed sub-state by
value: menu, browse cursors, search, recycle, info, text, hex, history, settings, job, share,
confirm, message, action menu, clipboard and text-input state. Everything that is only needed
while a screen or operation runs lives in separate heap blocks:

- Quick Access, Favorites and Recent item lists (`quick`, `favs`, `recent`, each a pointer filled
  by `fmp_*_ensure()` on first load) — their loaders no longer run at app start, only when the
  screen is opened.
- Storage analyzer tables (largest files, top folders, extension buckets) are allocated by
  `fmp_storage_largest_ensure()` when a scan starts.
- Editor buffer and its line-offset/length tables (while a file is open in the editor).
- Job folder-walk frames (grown 4 → 8 → 16 → 24 as the walk descends) and the root-destination
  table (sized to the number of roots offered), plus the job's clipboard/root/skip path lists.
- Receive from Phone buffers — about 1 KB in total, allocated by `fmp_share_buffers_ensure()` when
  the Receive screen opens and freed by `fmp_share_free()` when it is left: the 32-byte reply
  frame, the 256-byte receive ring, the 143-byte frame buffer and the 633-byte `FmpShareRx`
  folder/path/name block. Browsing never allocates them.
- Directory cache, search results, duplicate tables, scan frames, recycle items (allocated on
  entry to the screen/operation and freed on exit or across job restarts through `fmp_*_free`).

Every dynamic allocation goes through `fmp_zalloc()` (`src/fmp_util.c`). On the firmware it first
checks `memmgr_get_free_heap()` and `memmgr_heap_get_max_free_block()` against the request plus
headroom (3 KB / 256 B) and returns NULL when the heap is too low, and it zeroes the block itself
(the firmware `calloc()` does not); a failed allocation therefore becomes an "Out of memory"
message or an error state instead of the allocator aborting the whole app. `realloc` is not used
anywhere: growth allocates a fresh block, copies the used part and frees the old one.

Screens are `FmpScreen*` enum values. `fmp_ui_screen_enter()` resets per-screen cursor/top state
and triggers the loader a screen needs (e.g. entering Search starts idle, entering Recycle
reloads the bin, entering Text loads the preview). `fmp_go_back()` implements the per-screen
Back semantics, including returning from item menus to the screen that opened them.

### Main menu order (fixed, 12 items)

0 Browse Files · 1 Quick Access · 2 Search Files · 3 Storage Analyzer · 4 Duplicate Finder ·
5 Recycle Bin · 6 Favorites · 7 Recent Files · 8 Clipboard · 9 Operation History · 10 Settings ·
11 About.

## 4. Paths, names and protection

- `fmp_path_normalize()` splits on `/`, drops `.`, applies `..` by popping (refusing to climb
  above `/`), and rejoins. Depth is limited to 64 segments, each ≤ 200 characters.
- `fmp_path_valid()` accepts only strings that are already normalised, start with `/ext` or
  `/int` as a complete component, contain no control characters and no backslash, and fit in
  `FMP_PATH_MAX` (256). Callers that receive raw user or metadata text must go through it.
- `fmp_path_within_storage()` — `/ext`, `/int` or descendants.
- `fmp_path_on_ext()` — `/ext` or descendants (favorites and quick shortcuts).
- `fmp_path_writable()` — valid, not `/ext` or `/int` themselves, not anywhere under `/int`,
  `/ext/.file_manager_pro`, `/ext/.fseventsd`, `/ext/.Trashes`, `/ext/System Volume Information`,
  and not `/ext/apps` itself. Everything else under `/ext` is writable, including files inside
  `/ext/apps`.
- `fmp_dir_accepts_new_entries()` — writable folder, plus `/ext` and `/ext/apps` (new entries may
  be created there even though those two folders cannot themselves be renamed or deleted).
- `fmp_name_valid()` — non-empty, ≤ `FMP_SEGMENT_MAX` (200) characters, not `.`/`..`, no leading
  blank, no trailing blank or dot, no control characters, none of `/ \ : * ? " < > |`.
  `fmp_unique_dir_entry()` shortens the stem when a ` (N)` suffix would push a name past the
  segment limit, so a "Keep Both" copy of a long name still restores and renames cleanly.
- `fmp_path_join(out, size, dir, name)` joins one plain component: it refuses an empty `name`,
  `.`, `..` or any name containing `/`, trims trailing `/` from `dir`, and fails when the result
  does not fit. `fmp_path_is_descendant()` (normalised prefix on component boundary) prevents
  copying or moving a folder into itself.

Protection is enforced in depth: the UI omits Delete/Cut for protected items, `fmp_clip_set`
refuses Cut of non-writable paths, `fmp_job_start` refuses non-writable roots (Copy too) or a
destination that is not writable / does not exist / is a file, single ops re-check, and restore
from the recycle bin re-checks the original location. Copy, like Cut, refuses protected
sources and protected children: a clip whose items are all protected pastes nothing ("Nothing
could be processed").

## 5. Directory cache

`FmpDirCache` stores items (name offset/length, type, size, mtime, flags) in an array plus a
packed name blob. `fmp_dir_cache_load()` reads the directory once, skips `.`/`..`, hidden files
(when the Hidden files setting is off) and non-matching files when an extension filter is active
(folders always pass), and:

- hides and deletes `*.fmp-part*` files when **no job is active** (leftovers from an interrupted
  copy; a running job's temp file is never listed and never touched),
- sorts folders first, then by the active key (name / size / type / modified) and order;
  descending reverses only within each group,
- marks `truncated` and stops at 1,024 entries or 16 KB of names (`FMP_CACHE_ITEMS_MAX` / `FMP_CACHE_NAMES_MAX`; the growth step is a zeroed copy into a new block, never `realloc`).

Each folder remembers cursor/top per nesting level (12 levels) so returning from an item or a
subfolder restores the scroll position; changing sort/filter keeps the cursor index in range.

## 6. Persistence formats

All files live in `/ext/.file_manager_pro/` and are written via a temporary `/.write.tmp` +
rename. Missing files mean defaults. `settings.cfg` and `history.txt` use fixed stack buffers
(512 / 768 bytes). The three list files (favorites, recent, quick) are sized for their worst
case: a heap buffer of `max_records × longest_record + 1` is allocated for the load or save and
freed right after, and the save loop writes every record without a byte budget of its own (the
old fixed 1–1.5 KB buffers cut long paths off the end of a full list). Loading stops at the
record count, and if a foreign or oversized file fills the buffer completely the last, possibly
cut-off line is dropped (`fmp_read_small_store`) so a torn path is never accepted as an entry.

| File | Format (one record per line, `\n`) | On load |
|---|---|---|
| `settings.cfg` | `key=value` lines: `hidden`, `sort_key`, `sort_desc`, `recycle`, `confirm_del`, `history`, `recent`, `backup`, `vibro` | boolean attributes forced to 0/1; `sort_key` clamped to < 4; unknown lines ignored |
| `favorites.txt` | `label<TAB>/ext/path` | trimmed; requires tab; path must be `fmp_path_on_ext`; label defaults to basename; max 10 (worst-case line 279 bytes) |
| `quick.txt` | `label<TAB>path<TAB>filter<TAB>filter_label` (custom shortcuts only) | requires tab and a valid `/ext` path; max 6 customs (worst-case line 338 bytes) |
| `recent.txt` | `when<TAB>path` | valid `/ext` or `/int` path (`fmp_path_valid`); max 8; newest first; ties keep order (worst-case line 267 bytes) |
| `history.txt` | `when<TAB>type<TAB>count<TAB>ok` | needs 4 fields, `type ≤ 9`; max 16, newest first |
| `recycle/<id>/meta` | `original<TAB-free path>\nwhen\nsize\nis_dir\n` | see below |

`fmp_recycle_load()` enumerates `/ext/.file_manager_pro/recycle` subfolders only, requires a
`meta` file whose first line is a valid path and whose remaining fields parse, and sorts newest
first with entry-id tiebreak. The list holds the newest `FMP_BIN_MAX` (32) valid entries,
selected by `(when, entry)` while scanning **every** entry, so the result never depends on
readdir order; older ones are counted in `hidden`, stay on the card and are reclaimed by Empty
Bin (the title bar shows `+N older` up to `+99 older`, or `99+ older` when more are hidden). Entries without valid metadata (or a plain file in the
recycle directory) are not listed and cannot be restored; `fmp_restore_low()` additionally checks entry
name validity (no `/`, not `.`/`..`), `fmp_path_writable(original)`, payload existence and parent
existence before moving the payload back with `storage_common_rename_safe`. A refused restore
never moves anything. The app never deletes recycle entries it did not create.

## 7. Recycle bin

Trash moves an item to `/ext/.file_manager_pro/recycle/<id>/payload` and writes `meta`
(original path, timestamp, size, is_dir) to the same folder. `<id>` is `%08X-%04X`: the current
Unix time plus a small per-session counter, so two entries made in the same second never collide.
When the recycle bin is enabled (default), Delete from the UI is Trash; "Delete permanently"
and "Empty Bin" are explicit actions and always confirm first.

- **List order and cursor.** Newest first. `fmp_recycle_load()` keeps the cursor and scroll
  position across reloads (clamped to the list, window follows the cursor), so returning from a
  message or menu, or deleting one entry, continues where the user was; an empty bin resets both
  to 0.
- **Replace is kind-safe.** A recycled file only replaces a resident file and a recycled folder
  only replaces a resident folder; the item menu offers `ReplaceExisting` only when the kinds
  match, the action handler re-checks, and `fmp_restore_low()` refuses a mismatch in the core
  ("A file and a folder cannot replace each other") — Keep Both always works instead.
- **Restore All reports everything.** `fmp_op_restore_all(app, &kept, &failed)` counts entries
  restored as renamed copies (`kept`) and entries that could not be restored at all (`failed`);
  the result message lists both numbers in addition to the restored count.
- **No progress without proof.** If "ReplaceExisting" was chosen and the obstruction vanished in
  the meantime, the handler performs a plain restore and shows its real result ("Restored" or
  "Restore Failed" with the reason) instead of assuming success.

## 8. Job engine (copy / move / trash / delete)

`FmpJob` is a single reusable state machine (`fmp_ops.c`) driven by `fmp_job_tick()`. It holds up
to `FMP_JOB_ROOTS_MAX = 64` roots (files or folders), a destination folder, counters, the
current path buffers, and up to two open `File*` handles. A job is a depth-first walk without
recursion, using explicit stack frames bounded by `FMP_JOB_DEPTH = 24`. Size measurement
(`fmp_measure_tree`) is iterative too and uses the same depth limit: a folder nested deeper is
refused up front with "Folder nesting is too deep" instead of overflowing a stack.

**Phases**

1. **Plan** — validate every root and the destination up front; refuse unsafe paths, protected
   roots, non-existent or non-folder destinations, and self-descendant copies. Compute totals
   for the progress bar.
2. **Copy pass** — for each root: files are copied in `FMP_COPY_CHUNK` (4 KB) pieces to
   `<dest>/.fmp-part` (or `.fmp-part (N)` when that name is taken, via `fmp_unique_dir_entry`);
   after the last chunk the file is flushed, closed and re-opened for a
   read-back hash (FNV-1a 64 over the source, compared with the hash accumulated while writing,
   plus a size check). Only then is the temp renamed to its final name with
   `storage_common_rename_safe` (fails with `FSE_EXIST` instead of overwriting). Folders are
   created with `storage_common_make_path`.
3. **Delete pass** (Move, Trash — and Delete is only this pass) — sources are removed only after
   the complete copy pass succeeded. Deletion itself is sliced per entry and skipped for any
   source recorded in the `skipped_src` list (a source whose copy was skipped).

**Conflicts.** Before a destination path is written, `fmp_path_exists()` is checked (and
`rename_safe` is still the final guard). On a conflict the job pauses in `FmpJobConflict` and
the UI shows the dialog with the destination name. `fmp_job_conflict_reply()` resumes it:

| Choice | File | Directory |
|---|---|---|
| Keep Both (default) | destination becomes `name (1).ext`, `name (2).ext`… via `fmp_unique_dir_entry` | same, new folder name, then merged copy inside |
| Skip This Item | source skipped, recorded in `skipped_src` | whole subtree skipped |
| Replace Existing… | old file renamed to `.fmp-replaced` (or `.fmp-replaced (N)`), temp renamed into place, backup deleted only after success | merged: existing files inside go through the same conflict rules file by file |
| Cancel Operation | job stops as cancelled after cleaning up | same |

"Apply to All" stores the choice inside the job so further conflicts are resolved without
prompting (Replace + Apply to All replaces every further conflict; Skip + Apply to All skips
them; Keep Both + Apply to All keeps both every time). Cancel + Apply to All is treated as plain
Cancel.

**Replace policy.** When a conflict is raised the job records `pending_dst_dir` (kind of the
existing destination) and `pending_replace_ok = (dst_dir == is_dir && src != dst)`. "Replace"
is refused — at the dialog, in `fmp_job_resolve_pending()` and again inside the engine — when
it would put a file over a folder (or the reverse) or replace an item with itself; the dialog
shows "Cannot Replace" and the user picks Skip or Keep Both. Single-item rename and restore
apply the same rule (see §7 and §14).

**Failure and cancel semantics**

- Copy failure (write error, card full, read error, hash mismatch): the partial temp file is
  removed, the destination keeps its previous state, the job enters `FmpJobError` with a message
  (`"Write failed (SD card full?)"`, `"Read-back verification failed"`, `"Copy verification
  mismatch"`, …). Sources are untouched.
- **Item-level rollback.** Before a Replace (or the first half of a Move/Trash root) starts,
  `fmp_job_begin_item()` snapshots the root's names; `fmp_job_rollback()` undoes everything an
  unfinished item changed (restores a renamed-aside backup, removes a half-written destination)
  and `fmp_job_drop_uncommitted_entries()` deletes recycle entries the job created but never
  finished (no orphaned payloads after a failed or cancelled Trash). A replace that fails after
  the backup was made restores the backup to the original name before reporting the error, so
  the old file is never lost. Freeing a job (`fmp_job_free`) runs the same teardown, app exit
  included.
- **Deferred cancel.** Cancel is honoured at the next chunk boundary, except while a Move or
  Trash root is finishing the deletion of its source (that root's copy is already committed and
  its backup removed); the job then stops before the next root. Restarting a job while another
  is active cancels the old one cleanly first.
- Cancel is cooperative: the tick stops at the next chunk boundary and runs the same cleanup,
  ending in `FmpJobCancelled`. A Move result stays honest about what is on the card: "Moved
  files are kept." (plus "Other sources kept." after a cancel, "Source may be partial." after a
  hard error); the other kinds show their own notes. History records `ok = true` only for
  `FmpJobDone`; a cancelled or failed job is recorded with `ok = false` whatever was copied.
- A job killed without cleanup (power cut, card pull) leaves only `.fmp-part*` files. Those are
  invisible in listings and removed by the next directory load when no job is active; the final
  destination either does not exist or is complete and verified. Trash entries created without a
  `meta` file are ignored by the recycle loader.
- `from_clipboard` (set only for a Move started from the clipboard) is cleared when the job
  reaches **any** terminal state — done, cancelled or failed — because a partly finished move
  leaves the cut list stale. Copy never clears it.

**Progress/HUD.** The progress screen shows a bar, `done / total` bytes during the copy pass,
files done in the delete pass, percentage and `Back:Cancel`. In the fake UI harness the tick is
driven manually, which is why the tests can stop a job at an exact byte count.

## 9. Scanners

- **Search** (`fmp_search_*`): iterative DFS with `FmpScanFrames` (depth ≤ 10); case-insensitive
  substring of the **full path** (folder path + name); optional type, size and age filters;
  scope is the whole `/ext` (SD Card) or whole `/int` (Internal), never the starting folder;
  results capped at 32 with `truncated` set once the cap is hit; `matched` stops counting at
  the cap; cancel sets `cancelled`. Folders are matched only by the "Folders" type choice
  ("All Files" does not match folders), but the walk always descends into every non-hidden
  folder (depth ≤ 10) so a file-type search still finds files anywhere in the tree.
- **Storage analyzer** (`fmp_storage_*`): one streaming pass over `/ext` through the same DFS
  frames; accumulates per-category bytes by top-level folder name (apps, nfc, infrared, subghz,
  other), keeps the top-12 largest files, top-8 largest folders **by size** (`fmp_storage_add_top`
  replaces the smallest kept entry when a larger folder arrives, so the list no longer depends on
  readdir order; ties keep the first one seen), top-16 extensions (with
  overflow count), file/dir/entry counters, and reads total/free via `storage_common_fs_info`.
  Extension buckets are keyed by the lower-cased whole extension up to `FMP_EXT_KEY_MAX - 1`
  (23) characters, so distinct long extensions such as `.jpeg2000` and `.jpeg2001` never share
  a bucket; the list view shows the first 8 characters. Bounded tables are
  insertion-maintained, so memory does not depend on card size.
- **Duplicate finder** (`fmp_dup_*`): phase 1 walks `/ext` and hashes every non-empty file with
  FNV-1a 64 (8 × 4 KB chunks per tick) into at most `FMP_DUP_FILES = 64` file records, then
  `truncated`; groups are files that share (size, hash), with at most `FMP_DUP_GROUPS = 8`
  groups and `FMP_DUP_MEMBERS = 6` members; phase 2 re-verifies each group member against the
  first **byte by byte** before marking the group verified. Unverified groups are never
  selectable for deletion. Selection
  masks always leave at least one copy; deleting goes through the recycle bin (default) or
  permanent delete, with re-verification immediately before removal.
- **Text viewer** streams the file in 512-byte reads (capped at `FMP_TEXT_PREVIEW` = 256 KB),
  lays out `FMP_ROWS` (6) wrapped rows per page (tabs expanded to the next multiple of 4,
  control characters shown as `?`, 20 columns — see `fmp_text_wrap_cols` — and `\r` skipped),
  and can search inside the preview. Page count is `ceil(rows / 6)`; a hit on row `r` lands on
  page `r / 6`. Line numbers are a 32-bit counter (`row_line[FMP_ROWS]`, `uint32_t`), so a
  256 KB preview with 100,000+ lines never wraps. Row text starts at x = 2; the gutter is `%4lu`
  at the same x, so the text starts at x = 28 and wraps to 16 columns. With 5-digit line numbers
  the gutter is 5 characters wide (text at x = 34, 15 columns) and with 6 digits 6 characters
  (x = 40, 14 columns); `fmp_text_wrap_cols()` is the single source for that width and is used by
  both the page builder and `fmp_text_find`, so the last character of a row is no longer cut
  when line numbers grow. The panel is 20 columns wide when line numbers are off (x = 2, 20
  characters end at column 121).
  **Find** (`fmp_text_find`) streams the preview with exactly the same character expansion and
  wrap rules as the page builder, keeping the last `strlen(query)` folded characters and the
  screen row of each in a small rolling window; it jumps to `hit_row / 5` — the page holding
  the first character of the match — which makes matches on wrapped continuation rows, behind
  tabs, past column 239, and with line numbers on all land on the right page. `find_from` is
  the offset just past the next `\n` after the hit (or the end of the preview), and query length
  is capped at `FMP_FIND_MAX = 39`. **Editor** loads up to 8 KB / 256 lines from writable `/ext` files;
  editing a line of 512 characters or more (`FMP_INPUT_MAX`, the text-input buffer) is refused
  with "Cannot Edit Line" / "Line is too long." instead of silently truncating it (shorter
  lines of the same file stay editable),
  keeps a trailing empty line and stores lines as offsets/lengths into one buffer. Saving is
  atomic: join the lines → write `.fmp-edit-new` in the same folder → rename the old file to
  `.fmp-edit-old` → rename the new file into place → optionally keep a `<name>.bak` copy of the
  old content → remove the old temp. A failure before the final rename restores the original
  name and leaves the file unchanged and `dirty = 1`. **Hex viewer** reads only the 16-byte
  window of the current page; the page count comes from `fmp_hex_page_count(size)`, which adds
  15 in 64-bit arithmetic, so a file clamped to `0xFFFFFFFF` bytes has 268,435,456 pages rather
  than wrapping to 0.

## 10. UI flow notes

- **Action menus** are generic: a list of `FmpAct*` ids, a title, and a return screen. The same
  menu code serves item menus, page menus, batch menus, submenus (sort, filter, select by
  extension) and recycle/duplicate menus. `fmp_draw_action_menu()` draws six rows
  (`FMP_MENU_ROWS = FMP_ROWS = 6`, y = 10, 19, 28, 37, 46, 55; the last highlight bar ends on
  row 62, row 63 stays empty) and the right-edge scroll indicator (`fmp_d_scroll`, track rows
  10–62) shows the position. Navigation uses `fmp_move8_rows(..., FMP_MENU_ROWS)`; `fmp_move8()`
  is the same helper with `FMP_ROWS` for every other list, so every list and menu uses the same
  six-row window and follows the cursor from the seventh entry on. Back leaves the menu.
  `fmp_open_item_menu()` builds the entry list in a fixed order (Open, [Open Folder in results],
  Copy, Cut, [Add Quick if dir], Rename, [Delete if writable], Add Favorite, Select Mode, Info,
  Page Menu) and skips entries that do not apply. `fmp_open_page_menu()` builds (New Folder, New
  File, [Paste here if the clipboard holds something], Receive from Phone, Select Mode, Sort
  submenu, Filter submenu, Refresh, [Clear Clipboard if the clipboard holds something]); the
  batch menu has no Receive from Phone entry.
- **Confirm dialogs** pick their default from the OK label: `fmp_label_is_destructive()` treats
  Delete, Replace, Discard, Clear, Empty and Overwrite as destructive, and those dialogs start
  with Cancel selected; everything else starts with OK. Layout: text rows at y = 11 + 8·i
  (`FMP_CONFIRM_LINE_Y = 11`, pitch 8, so four rows sit on rows 11–41, glyphs ending on row
  48 at most), two buttons at `FMP_CONFIRM_BTN_Y = 50` with `FMP_CONFIRM_BTN_H = 10` (rows
  50–59), rows 60–63 blank. The text rows are plain `fmp_d_text`
  calls, so every confirm line **must be ≤ 20 characters** (21 characters reaches column 126);
  the UI frame check catches any line that goes further.
- **Unified inset rule.** One rule is used by every screen and asserted on every captured
  frame by `tests/test_ui.c` (`capture()`):
  - `FMP_TEXT_X = 2` and `FMP_TEXT_COLS = 20` — every 20-column text row starts at x = 2 and
    ends at column 121; columns 0 and 1 are never lit by text (the header title and the
    text/hex/editor viewers, which used to sit at x = 1, now use x = 2 too);
  - `FMP_TEXT_RIGHT_X = 125` — right-aligned text (title-bar right label, info values) ends
    at column 125, so columns 126 and 127 stay clear of text;
  - the only pixels allowed in columns 0–1 are 9-row bars aligned to the grid: the title bar
    (rows 0–8) and highlight bars (rows 9–17, 18–26, …, 54–62; drawn 0..125 wide — the
    conflict dialog's option bars, rows 21–29 and 53–61, are 0..127 wide and are the only
    full-width bars). Columns 126–127 carry only the title bar and the 2-px scrollbar
    (`fmp_d_scroll`, height `rows × 9 − 1` = 53): track rows 10–62 on every scrolling list,
    detected by its end caps at rows 10 and 62. List rows leave room for icons: a browse name
    starts at x = 12 and is fitted to 19 characters (ends ≤ column 124), 17 from x = 20 in
    Select Mode; `FMP_TEXT_VIEW_COLS = 16` is the hex-view row width beside the 4-digit
    line-number gutter (the editor's 3-digit gutter leaves 17 columns from x = 23);
  - **no screen has a footer bar.** Every list, menu and viewer body runs to row 62 (six rows,
    the last highlight bar ending on row 62) and row 63 is empty everywhere. The confirm
    dialog ends its buttons on row 59 (rows 60–63 blank), the Receive from Phone screen draws
    nothing below row 53 in any state (rows 54–63 empty), and the conflict dialog's option
    bars end on row 61 (rows 62–63 blank). `tests/test_ui.c` `capture()` asserts all of this
    on every captured frame: row 63 empty, left/right edge ink only inside 9-row grid bars
    (detected structurally: columns 0 and 1 solid ≥ 9 rows) or the scrollbar track.
- **Messages** (`FmpScreenMessage`) are one-button notices with a title, up to five lines and an
  optional return screen; every line is **≤ 20 characters**, drawn at x = 2 (20 characters end
  at column 121). All error and confirmation copy was reworded to that limit. Centered text
  (`fmp_d_text_center`) is fitted to 20 characters and clamped to x ≥ 2 instead of being pinned
  to column 0 when long. Plain dynamic lines on the duplicate and storage screens go through the
  fitting helper (`fmp_d_fit` / `fmp_d_check`) instead of raw `fmp_d_text`.
- **Headers** (`fmp_d_header`): title at x = 2, right label fitted to ≤
  `FMP_HEADER_RIGHT_COLS` (9) characters and ending at column 124 (a 9-character label spans
  columns 73–124); the title gets the remaining columns minus one blank. There is **no footer
  bar** anywhere: `fmp_d_footer()`, `FMP_FOOTER_Y` and `FMP_FOOTER_LEFT_COLS` were removed and
  the information they carried moved into the right label (or was dropped where the title
  already says it):
  - main menu, all action menus, confirm, message, Info, History, Clipboard, Storage Analyzer
    summary/progress/folders/extensions, Duplicate Finder screens, Search form/progress: no
    right label (the title carries the state, e.g. `"Results: 7+"`, `"No Duplicates"`);
  - browse and results: `"[N]"` while Select Mode is active, else the active filter label on
    browse; results show `"Cancelled"` when the list is empty and the scan was cancelled (the
    title already reads `"Results: %u"`). The item count is not shown;
  - quick access: `"%u saved"`; favorites: `"%u saved"` (hidden when 0); recent: `"%u recent"`
    (hidden when 0);
  - storage largest: `"%u files"` (hidden when 0);
  - recycle: `"%u items"`, or for hidden entries `"+N older"` for N ≤ 99 (widest `"+99 older"`)
    and `"99+ older"` above that — never truncated to `".."`; hidden when the bin is empty;
  - duplicate group: `"OK"` or `"?"` (verified or not);
  - text viewer and hex view: the pager from `fmp_d_pager_text()`: `"Pg 3/15"` while that fits
    in 9 columns, else the bare page `"c/t"` while that fits (`"1234/1668"`), else just the
    current page number (a 256 KB text preview with five-digit page counts, or the hex view of
    a file near 4 GiB with 268,435,456 pages). The hex view's old `"HEX"` tag is gone (the
    pager takes the slot); the text viewer's `"Find"` tag is gone for the same reason;
  - editor: `"L{cur}/{count}{*}"` (`*` marks unsaved changes), title = plain file name (no
    `"Edit: "` prefix);
  - settings: `"{index+1}/9"`; about: `"{page+1}/4"`; progress screen: `"N%"`;
  - Receive from Phone: `"{file}/{files}"` while receiving a batch of more than one file, else
    none.
- **Browsing context** (`origin`, `home`, depth/saved cursor+top stacks) lets the user dive from
  Quick Access / Search results / Favorites / Recent into the browser and come back to where
  they started with Back/Left.
- **Tick** (`fmp_ui_tick`) advances search, storage, duplicates and job-clock state, syncs the
  job state to screens (Progress → Done/Error/Message, Conflict → dialog), updates result lists
  when a background scan completes, and coalesces redraw requests.

## 11. Build and host-test plumbing

- `application.fam`: external app, `entry_point="file_manager_app"`, requires `gui`, `storage`,
  `notification`, `bt`, `stack_size=8*1024`, `fap_icon="icon.png"`, `fap_version="1.1"`,
  `fap_category="Tools"`. `fmp_share_ble.c` is the only file that includes the BLE headers; it
  is skipped in the host build, where `tests/fake_share_link.c` installs the same transport
  hooks so `fmp_share.c` runs unchanged.
- Firmware build compiles all `src/*.c` with the SDK's `-Werror` flags. Two portability rules
  matter: no `qsort`/`gmtime_r` (not exported to FAPs) — `fmp_scan.c` uses an in-place heapsort
  and `fmp_util.c` a civil-from-days UTC conversion; all `snprintf` results are checked against
  buffer sizes.
- Host tests compile the **real** `fmp_*.c` and `file_manager.c` with `-DFMP_HOST_TEST`, against
  shim headers for `furi`, `gui`, `storage`, `input`, `notification`, `toolbox`. Only the
  platform layer is faked:
  - `fake_storage.c` — a path-mapped fake filesystem rooted at a throwaway directory: `/ext`
    and `/int` map to `<root>/ext` and `<root>/int`; a path outside the roots is rejected with
    `FSE_INVALID_PARAMETER` (`storage_common_rename` returns `FSE_INVALID_NAME` for kind
    mismatches and renaming a folder into itself); `storage_common_rename` overwrites like the
    SDK while
    `storage_common_rename_safe` returns `FSE_EXIST`; a byte write budget can be set to inject
    card-full/write errors (`fake_storage_limit_writes`, `fake_storage_reset_write_limit`,
    `fake_storage_bytes_written`).
  - `fake_ui.c` — a 128×64 framebuffer recording out-of-bounds draws and pixel counts,
    key-event injection with Short/Long/Repeat, `fake_text_submit()` for keyboard input, a fixed
    RTC, and PBM dump for screenshots.
  - `fake_share_link.c` — a fake BLE link: keeps the last frame the Flipper transmitted plus a
    transmit count (`fake_share_link_last_tx`, `fake_share_link_tx_seq`), lets a test script the
    phone side (build and deliver INFO / DATA / END / CANCEL with `fake_share_build_phone_frame`,
    hold the transport so replies stay queued, refuse the next reply, inject corrupt frames,
    simulate a missing link with `fake_share_link_set_fail_start(true)`), reports the frame the
    Flipper queued when a test acknowledges it with `fake_share_link_ack()`, and records that
    the link was started and stopped.
  - `file_manager.c` provides `fmp_host_alloc()` / `fmp_host_free()` under `FMP_HOST_TEST`,
    which call the same `fmp_app_alloc()` / `fmp_app_free()` as the device.
- `tests/run_tests.sh` compiles the real sources plus `fake_*.c`, `test_common.c` and the suites
  `test_util.c`, `test_scan.c`, `test_ops.c`, `test_ui.c`, `test_robustness.c`, `test_share.c`,
  `test_audit.c` with `-DFMP_HOST_TEST -fsanitize=address,undefined`; `--no-shots` skips the
  screenshot pass. `tools/phone/fmp_receive.html` is a standalone page and is not part of the
  build.

## 12. Design decisions worth knowing

- **Rename-safe everywhere for user data.** `storage_common_rename` overwrites silently in the
  SDK, so final placement of copied/restored/moved files uses `storage_common_rename_safe`.
- **Read-back verification** (size + FNV-1a 64) for every copied file catches truncated writes
  and card hiccups before the temp is published. The cost is one extra read pass per file.
- **Temp files are reserved per destination** (`.fmp-part`, or `.fmp-part (N)` when the name is
  taken, via `fmp_unique_dir_entry`), so a temp left by a previous run is never reused; the
  directory cache hides every `.fmp-part*` and `fmp_job_active()` gates cleanup.
- **Copy and Cut both refuse protected sources**, because the job engine checks
  `fmp_path_writable()` for every root and every copied child; the clipboard lets a Copy clip
  hold them, but pasting such a clip processes nothing instead of touching protected data.
- **Recycle metadata is the source of truth**, not the folder name: the folder name is only an
  opaque id, and the original path is validated on every use, so a hand-edited or corrupt
  `meta` can never redirect a restore outside `/ext` or into a protected path.
- **Search, storage and duplicates share the same frame-based DFS** rather than three recursive
  walkers: one stack bound, one cancellation model, one set of edge cases (hidden files, depth).
- **The UI never trusts persisted counts blindly**: recycle count, favorites, recent and history
  are reloaded from disk when their screen is entered, and all list cursors are re-clamped.

---

## 13. Receive from Phone (phone → Flipper over Bluetooth LE)

"Receive from Phone" (page menu, or Hold OK in an empty folder which opens the page menu
directly) receives one file or a batch of files from a phone into the folder that was open when
the screen was entered (`/ext` if no folder was open). No cable, no GPIO module and no Flipper
mobile app are involved: the Flipper temporarily runs its own BLE serial profile and the phone
talks to it from a Web Bluetooth page. The entry point is `fmp_receive_start()` in
`src/fmp_ui_flow.c`. It refuses before Bluetooth is started when the folder does not accept new
entries (`fmp_dir_accepts_new_entries()`: protected paths such as `/ext/.file_manager_pro`):
"Receive from Phone" / "Cannot save here." / "Open another folder.". If the link cannot be
started the message is "Bluetooth not ready." / "Nothing was saved."; if the ~1 KB of receive
buffers cannot be allocated, "Out of memory." / "Nothing was saved.". Files are written into
the open folder only, and existing files are never overwritten (a taken name becomes
`name (N).ext`).

**Transport (`fmp_share_ble.c`, firmware only).** A private GAP/GATT profile adapted from the
BLE serial helpers used by Momentum's PC monitor (GPL, see the file header): connectable
advertising with a name prefix `FMPro` (format `%c%s %s`: first letter of the BLE device name,
prefix, device name — e.g. `FFMPro flipper`), MAC XORed by `0x0002`, one serial service
(`8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000`) with a TX characteristic the Flipper notifies on
(`19ed82ae-ed21-4c9d-4145-228e61fe0000`, Flipper → phone) and an RX characteristic the phone
writes (`19ed82ae-ed21-4c9d-4145-228e62fe0000`, phone → Flipper). Bonding keys go to
`APP_DATA_PATH(".bt_share.keys")`, so the stock BLE profile's keys are untouched. The link is
started when the Receive screen is entered (while the stock profile is paused, so the Flipper
mobile app is disconnected meanwhile) and stopped in `fmp_share_link_stop()` on every exit path,
after which the stock profile is restored. Incoming bytes are queued in a 256-byte ring
(`fmp_share_rx_enqueue`, the ISR-side entry, dropping bytes when full so the phone's ACK check
fails) and drained by the tick. The transport is abstracted behind hooks (`tx`, `start`, `stop`)
so the same state machine runs over the real BLE profile and over `tests/fake_share_link.c`.

**Framing (`fmp_share.c`).** All multi-byte fields little-endian:

| Bytes | Field |
|---|---|
| `'F' 'M'` | sync |
| 1 | type |
| 2 | payload length (LE) |
| n | payload |
| 2 | CRC-16/CCITT-FALSE over type, length and payload (LE), check("123456789") = 0x29B1 |

A phone frame is at most `FMP_SHARE_PHONE_FRAME_MAX` (143 bytes: 7 + 8 + `FMP_SHARE_CHUNK` 128);
a Flipper reply is at most `FMP_SHARE_TX_MAX` (32 bytes).

| Type | Dir | Payload | Meaning |
|---|---|---|---|
| `0x10` INFO | P→F | `index u8, count u8, size u64, name…` | phone offers one file (base name without path; up to 126 bytes on the wire, cleaned and cut to 120) |
| `0x11` DATA | P→F | `offset u64, bytes…` | next 1..128 bytes at the absolute offset `received` |
| `0x12` END | P→F | `sent u64, hash u64, status u8` (17 bytes) | file finished; `status` 0 = ok; hash is FNV-1a 64 (basis `14695981039346656037`) of the file |
| `0x21` CANCEL | P→F | — | phone aborted the transfer |
| `0x04` ACCEPT | F→P | `status u8` | verdict on INFO: 0 ok, 1 bad name, 2 not enough space, 3 cannot create file, 4 out of memory |
| `0x05` ACK | F→P | `received u64` | bytes written so far; acknowledges one DATA frame |
| `0x20` DONE | F→P | `index u8, status u8` | verdict on END: 0 saved and verified, 1 size/hash mismatch (file removed) |
| `0x21` CANCEL | F→P | — | Flipper aborted the transfer (write error, out of sync, Back) |

**State machine.** `FmpSharePhase`: `Idle → WaitInfo → Data → … → Done`. `Reply` is the
transient phase that flushes ACCEPT, ACK, DONE or CANCEL to the phone and then enters
`reply_next`; `Cancelled` and `Error` are terminal. Everything is stop-and-wait: the phone sends
one frame and waits for the Flipper's reply. Per file: INFO → ACCEPT 0 → (DATA → ACK)* →
END → DONE 0; a good verdict for a file that is not the last one returns to `WaitInfo` for the
next INFO, the one after the last file enters `Done`. `fmp_share_tick()` (33 ms UI tick) does
all the work in a fixed order: drain the ring and parse every complete phone frame
(`fmp_share_parse`; DATA bytes are written straight to the open file and hashed while parsing,
and the parser only sets mailboxes — `info_rx`, `ack_rx`, `end_rx`, `data_bad`, `write_err`,
`cancel_rx`), stop if not active, honour a phone CANCEL, handle a lost link, wait while
`tx_busy`, offer a queued reply (when the transport is missing or refuses it the same frame
stays queued and is offered again next tick, so a missing link never loses a reply), and act
on the phase: `WaitInfo` + INFO → `fmp_share_offer()`; `Data`: `write_err` → CANCEL ("Cannot
write file"), `data_bad` → CANCEL ("Transfer out of sync"), `ack_rx` → ACK, `end_rx` →
`fmp_share_finish()`; `Reply` → `reply_next` once the frame is taken.

**Name handling (`fmp_share_clean_name`, `fmp_share_offer`).** Control characters, `127` and
`/\:*?"<>|` become `_`, leading spaces are dropped, trailing spaces and dots are trimmed and
the name is cut to `FMP_SHARE_NAME_MAX` (120). The cleaned name is validated with
`fmp_name_valid()` and made unique in the folder with `fmp_unique_dir_entry()` (`name (1).ext`,
…); the file is then created with `FSOM_CREATE_ALWAYS` on that unique path, so nothing existing
is replaced, and `rx->name` becomes the final base name shown on screen. The folder must accept
new entries and `storage_common_fs_info()` must report `size <= free_space`; otherwise ACCEPT
carries 1 ("Bad file name"), 3 ("Cannot create file") or 2 ("Not enough space") and the screen
ends in `Error` with that text. ACCEPT 4 ("Out of memory") is sent when `storage_file_alloc()`
fails.

**Verification and honesty.** A file is kept only when the END frame has `status == 0`,
`sent == received == size` (the size announced in INFO) and the FNV-1a 64 hash equals the one
computed while writing; otherwise the half-written file is removed and DONE 1 is sent with
"File did not verify". `Saved!` (with `"%u file(s) saved."`) is shown only in `Done`, i.e.
after the last DONE 0 was queued; a size/hash mismatch, a write error, out-of-sync DATA, a
phone CANCEL ("Cancelled from phone"), Back on the Flipper ("Cancelled") or a lost link
("Bluetooth link lost") end in `Cancelled` or `Error` and delete the unfinished file. Files
that were finished and verified earlier in the same batch stay saved; the `Error` screen's
"Nothing was saved." refers to the failed file. Malformed phone input — bad sync, unknown
type, wrong length, bad CRC, a payload for a type that takes none, a DATA frame with a zero or
over-128-byte chunk, a non-sequential offset or one past the announced size, a DATA or second
END after END — is dropped or treated as out of sync (CANCEL). The phone's own CANCEL (`0x21`,
empty payload) is the exception: it is honoured in every active phase before any other
handling.

**Phone side (sender).** `tools/phone/fmp_receive.html` is one self-contained page (no server,
no install): Chrome/Edge only (Web Bluetooth; not Safari or Firefox), opened from `https://`,
`http://localhost` or as a local file. It filters on service
`8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000`, notify characteristic
`19ed82ae-ed21-4c9d-4145-228e61fe0000` (TX) and write characteristic
`19ed82ae-ed21-4c9d-4145-228e62fe0000` (RX). The user picks one or more files
(`<input type="file" multiple>`), taps *Send to Flipper*, and for each file the page sends INFO
and waits for ACCEPT (showing the reason for a refusal), sends each 128-byte chunk as a DATA
frame and waits for an ACK whose offset matches the bytes sent (a mismatch or a CANCEL from the
Flipper stops the batch), then sends END and waits for DONE. Each frame is one GATT write
(trying write-without-response, then write-with-response, then whichever the characteristic
offers); every reply must arrive within 15 s (`REPLY_TIMEOUT_MS`). *Stop sending* sends CANCEL.
The page also makes the name safe (`safeName()`: path prefix removed, unsupported characters
replaced, leading dots, trailing spaces/dots and a 120-character cap), and the Flipper makes it
unique again. The page pairs through the Flipper's own BLE pairing PIN dialog shown when the
phone connects.

**Layout of the sender page.** Still one file with no external assets. The palette is taken
from the Flipper's own LCD (warm black background, `#ff8200` orange backlight, off-white ink,
muted grey text); surfaces stay neutral and orange is kept for the primary action and the
transfer bar. The header mark and the favicon are an inline SVG of the same 10×10 pixel grid as
`icon.png` (a folder with a tab and two file lines); the favicon is a `data:` URI with a
rounded dark tile. The DOM is one column: masthead, connection card (status dot + text, the
Connect/Disconnect button, and a four-step setup list that is hidden through `main.linked` once
GATT is up), Files card (visually hidden `<input type="file" multiple>` behind a `label`
picker, choice summary with count/size/first three names, *Send to Flipper* and *Stop
sending*), the transfer card, Sent files, an `<details>` Activity log and a footer note. The
script keeps its element ids (`connect`, `send`, `cancel`, `picker`, `picked`, `dot`,
`statusText`, `file`, `meta`, `fill`, `files`, `log`) and adds `transfer`, `tstate`, `pct`,
`bar`, `choose`, `chooseText`. The transfer card is driven by `setProgress(pct, state, label)`
which sets `#transfer[data-state]` to `idle`, `busy`, `done`, `stop` or `fail`; CSS colours the
segmented 16-cell bar (orange sending, green verified, red failed, grey stopped) and hides the
percentage outside `busy`/`done`. The protocol helpers (`crc16`, `fnvUpdate`, `buildFrame`,
`sendFrame`, `waitFrame`, `feed`, `onFrame`, `safeName`), the constants and the chunking are
unchanged; only the DOM-touching functions (`addRow`, `showProgress`, `sendOne`, `sendAll`,
`connect`, `openGatt`, `onDisconnected`, listeners, `setLinked`, `setProgress`) were rewritten.
Portrait phones get `min-height: 100dvh`, `env(safe-area-inset-*)` padding, a single row for
status and button (stacked below 360 px), 48 px buttons, `touch-action: manipulation`, tighter
masthead and step spacing at ≤ 480 px, and `scrollIntoView({block: "nearest"})` when a send
starts so the progress card is visible; `prefers-reduced-motion` turns transitions off.

**UI.** One screen (`FmpScreenSend`, drawer `fmp_draw_send`) with four looks: waiting for the
phone ("Receive from Phone", five fixed hint lines at y = 10, 19, 28, 37, 46), receiving
("Receiving..." and `i/n` in the header when the batch has more than one file, the file name at
y = 12, a progress bar, the received / total size pair, "Keep phone nearby"), done ("Saved!",
"Phone sent and" / "verified every file.", "%u file(s) saved.") and cancelled/failed (error
line at y = 16, and "Nothing was saved." at y = 28 in `Error` only). The screen draws nothing
below row 53 in any state (rows 54–63 empty; it has no footer bar, and its title bar shows the
file counter `i/n` or, when done, nothing extra). The fixed copy lives in
`fmp_send_text_lines[]` (20 characters max each; a host test checks the lengths and that the
rendered right and bottom edges stay clear). Back cancels the transfer (discarding the unfinished file and telling the
phone with CANCEL); once in Done/Cancelled/Error, Back, OK or Right leave the screen and stop the
link.

**Not verified on hardware.** The host tests drive the real framing + state machine over a fake
link; the BLE profile itself compiles against the Momentum SDK and passes `APPCHK`, and the
sender page has not yet been tried in a real browser against a physical Flipper. Each phone
frame is one GATT write, so the link needs an ATT MTU of at least 146 bytes for a 143-byte DATA
frame (the BLE minimum of 23 is not enough); the negotiation was not measured on a phone.

---

## 14. Hardening after the multi-agent audit

Thirty audit agents were requested; six completed before the agent pool filled up. Their
confirmed findings were fixed and each has a regression test in `tests/test_audit.c`:

- **Cancellation (agent 24):** rollback of a partial Replace; uncommitted recycle entries
  removed on failure/cancel; Empty Bin sweeps subdirectories too; job teardown rolls back.
- **Job engine (agent 09):** Replace refused on kind mismatch or self (`pending_dst_dir`,
  `pending_replace_ok`, "Cannot Replace"); iterative size measurement with `FMP_JOB_DEPTH = 24`
  and a clean refusal for deeper trees; a Move/Trash root's source deletion is finished before
  a deferred Cancel takes effect; restarting cancels the old job cleanly; favorite paths follow
  a Move only when the root really moved.
- **Paths and helpers (agent 01):** `FMP_SEGMENT_MAX = 200` enforced in `fmp_name_valid`,
  `fmp_path_normalize`, `fmp_path_join` (plain component only, trailing `/` trimmed) and
  `fmp_unique_dir_entry` (stem shortened so ` (N)` fits); loaders accept only `/ext` paths
  (`fmp_path_on_ext`); conflict UI texts for "Folder Exists" / "File Exists" / "Replace Not
  Allowed" / "Cannot Replace".
- **Recycle / single ops (agent 10):** kind-safe rename-overwrite and restore-replace (core +
  UI); Restore All failure count; restore-replace message names the restored item; vanished
  original handled honestly; recycle cursor/scroll survive reloads; newest 32 kept with
  `hidden` count; case-only rename on case-insensitive volumes changes the name in place.
- **UI input / state flow (agent 17):** batch Delete runs on the active selection (not a stale
  pending list); leaving Select Mode from Results returns to Results; Results are pruned after
  jobs (vanished paths, non-folders for a folder search) with clamped cursor; list scroll
  positions are clamped after Favorites/Recent/Quick removals.
- **Persistence / parsing (agent 27):** favorites/recent/quick buffers sized to the worst case
  (heap) with a cut-off-line guard; streaming text Find that matches the viewer's wrapping and
  column widths; matches past column 239; 32-bit line numbers with a wider gutter; `fmp_parse_offset`
  rejects signs and overflow on the 32-bit target.

**Round 2.** Fifty audit agents were requested; 48 were refused by the agent pool ("All runs
are busy") and two completed:

- **Documentation accuracy (agent 31):** 17 statements in this file disagreed with the code and
  were corrected after each was re-checked against the source: Copy from protected paths is
  refused (not allowed); temp/backup names are `.fmp-part` / `.fmp-replaced` plus ` (N)`, not
  `<id>`; a clipboard Move clears the cut list in any terminal state and history `ok` is true
  only for `FmpJobDone`; search matches the full path and scans `/ext` or `/int` (never the
  starting folder), and "All Files" does not match folders; duplicate-finder phases (hash every
  non-empty file, group by size+hash, byte-verify); confirm dialogs choose the safe default
  from the OK label (`fmp_label_is_destructive`) rather than a struct flag; message screens hold
  up to five lines; the real job-failure strings; `recent.txt` accepts `/ext` or `/int`; the
  directory cache does not rename duplicates; the path depth limit is 63 segments; the §11 host
  harness details (error codes, last-frame capture, `fmp_app_alloc`/`fmp_app_free`); the BLE
  advertised-name format; the footer's two-column fitting (that footer was later removed); and
  the receive tick parsing every
  complete phone frame in the ring.
- **Constants and buffers (agent 50):** `FmpExtStat.ext` was 8 bytes, so the Storage Analyzer
  grouped files by only the first 7 extension characters (`.jpeg2000` and `.jpeg2001` merged).
  It is now `FMP_EXT_KEY_MAX` (24) bytes; regression test `audit.long_extension_buckets`.
  `fmp_dir_has_exact()` read directory names into a 201-byte buffer while FAT names can hold
  255 characters; it now uses `FMP_PATH_MAX` (defensive — the firmware's truncate-vs-skip
  behaviour for over-long names was not observable on the host).

**Round 2, part B.** A second, grouped batch was started for 50 topics; **two of the six
grouped agents reported** — F (rendering inside the frame) and D (scanners, persisted data,
memory safety) — and the other four were refused by the agent pool ("All runs are busy") and
produced nothing. All ten confirmed findings were fixed and have regression tests in
`tests/test_audit.c` and `tests/test_ui.c`:

- **F1 — confirm buttons over the footer (high).** The button boxes were 12 rows tall starting
  at y = 46 (rows 46–57), on top of the footer at y = 55. Buttons are now `FMP_CONFIRM_BTN_Y = 44`,
  `FMP_CONFIRM_BTN_H = 10` (rows 44–53); row 54 is blank and the footer sits at y = 55. The test
  canvas itself now reports any pixel drawn in the footer rows outside the footer inset.
- **F2 — centred text pinned to column 0 (high).** `fmp_d_text_center` placed any string wider
  than the screen at x = 0. It now fits the string to 20 characters first (`fmp_d_fit_center`)
  and clamps x to ≥ 2.
- **F3 — Info "Modified" key vs value (medium).** The value started at a fixed x = 46 and could
  touch/overlap the key. `fmp_d_name_value` now lays the row out as name at x = 2 (≤ 8
  characters) and value right-aligned to column 125, fitted to the remaining 11 columns;
  timestamps and sizes fit.
- **F4 — About pages clipped mid-word (low/med).** "No network, no teleme", "Browse, copy,
  move, r", "delete, search, analy", "find duplicates, recy", "small text files, his" were cut
  at the screen edge. The About pages were re-flowed to 20-character lines on rows 11..47.
- **F5 — other plain `fmp_d_text` lines clipped (low).** "of same-size candidates" → "of
  same-size files"; "Scanning, please wait" (no ellipsis); the search/duplicate/storage
  counters ("Files seen:", "Matches:", "Files hashed:", "Candidates:") go through `fmp_d_fit`,
  so a 10-digit count is shortened rather than run off the screen, and the Receive progress file
  name and byte pair are fitted the same way.
- **F6 — 1-px left inset at x = 1 (low).** Header title, text viewer without line numbers, hex
  offsets and "Pos" line, history label and editor line numbers moved to x = 2
  (`FMP_TEXT_X`). The header title is fitted to the columns left of its right label (at least
  11 beside the 9-character maximum), and the text viewer, hex view and editor keep the row
  widths tied to their gutter widths described in §9.
- **D1 — hex page count wrapped at 4 GiB−1 (low/med).** `(size + 15U) / 16U` overflowed for
  `size` in `0xFFFFFFF1..0xFFFFFFFF` and gave 0 pages. `fmp_hex_page_count()` adds in 64-bit
  (`(uint64_t)size + 15`) → 268,435,456 pages; the pager shows the current page only when
  the pair is too wide; regression test `audit.hex_pages_u32_max`.
- **D2 — "Folders by Size" was readdir order (med/low).** `fmp_storage_add_top` filled 8 slots
  and ignored later folders. It now keeps the 8 largest by size (a later folder replaces the
  smallest kept one; equal sizes keep the earlier folder); regression test
  `audit.storage_top8_by_size`.
- **D3 — 5/6-digit line-number gutters cut the row (low).** The gutter grew by 6 px per extra
  digit while the row text kept 16 columns, so the last 1–2 characters were not drawn.
  `fmp_text_wrap_cols()` (20 / 16 / 15 / 14 columns) is used by the page builder, the hex of
  the wrap position and `fmp_text_find` alike; regression test `audit.text_gutter_wrap`.
- **D4 — editing a line ≥ 512 bytes truncated it silently (low, data loss).** `FmpActEditLine`
  now refuses a line with `len >= sizeof(initial)` (`FMP_INPUT_MAX` = 512) and opens
  "Cannot Edit Line" / "Line is too long."; the line is left untouched and the editor is not
  marked dirty, while other, shorter lines in the same file remain editable. Regression test
  `ui.edit_long_line`.

Polish that came with the same round: scrolling footers use the 9-character `"Hold:Menu"`
(11 columns of left room), so no dynamic left label is shortened to `".."`; the quick-access
footer says `"%u saved"` instead of `"%u shortcuts"`; the recycle footer shows `"9999+ older"`
for more than 9999 hidden entries; the text and hex pagers share `fmp_d_pager_text()`. A new
worst-case render test (`ui.inset_worst_cases`) pushes 20-character lines, 65535 counts,
`0xFFFFFFFF` sizes/timestamps, 4 GiB hex pages, 52429 text pages (now 21846, six rows per
page), 256 editor lines and the
largest fonts of every list through every screen, and checks each frame with the same rule.

Found by part B but **left unchanged** (reported as "needs a second look", not confirmed as
defects): the hex offset gutter shows `base & 0xFFFF` (it repeats every 64 KB; the true offset
is on the `Pos` line); `fmp_dup_tick` has a ~5 KB stack frame from its 4 KB hash buffer and two
512-byte verify buffers (no recursion, not on the stack together with the job engine); the
quick-access label is stored without `fmp_sanitize_field` (the Flipper keyboard cannot type a
control character); a custom extension filter longer than 23 characters is compared truncated;
and saving a CRLF file from the editor writes LF line endings. The 2-px scrollbar in columns
126–127 (rows 10–62 on every list since the footer was removed) is kept as the
documented convention, and list rows leave those two columns free.

Residual limits that were judged acceptable and are documented rather than "fixed": the recycle
loader lists 32 newest entries (older ones shown as `+N older`, reclaimed by Empty Bin), text
Find works inside the 256 KB preview only (like the viewer), Storage Analyzer extension buckets
group extensions longer than 23 characters by their first 23 characters, and the BLE/phone-page
path remains untested on hardware.

## Footer removal and the About receive guide (2026-12-23, user request)

- **No footer bar on any screen.** The user asked for the bottom bar ("OK: open  Back: exit") to
  go away everywhere, after the action menus and the Receive screen had already lost theirs.
  `fmp_d_footer()`, `FMP_FOOTER_Y` and `FMP_FOOTER_LEFT_COLS` are deleted. Every list and menu
  now uses `FMP_ROWS = 6` (`FMP_MENU_ROWS = FMP_ROWS`): text at y = 10, 19, 28, 37, 46, 55,
  highlight bar from y − 1 (9 px tall), so the last bar covers rows 54–62 and row 63 is empty.
  The scrollbar track (`fmp_d_scroll`) is `6 × 9 − 1 = 53` rows, y = 10..62. The old "row 54
  blank above the footer" rule no longer exists.
- **What the footer used to say now lives in the title bar's right label** (`fmp_d_header`,
  `FMP_HEADER_RIGHT_COLS = 9`, columns 73–124) — see the list under "Headers" in §10. Counts
  that no longer fit anywhere were dropped: browse item count, `Sel N` outside Select Mode,
  history record count, results `N found` (the title is `"Results: N"`), the `"Find"` tag on
  the text viewer, the `"HEX"` tag on the hex view, and the `"Edit: "` prefix on the editor
  title. `fmp_d_pager_text()` now works in 9 columns: `"Pg c/t"`, else `"c/t"`, else `"c"`.
- **Confirm dialog**: buttons moved from y = 44 to `FMP_CONFIRM_BTN_Y = 50` (rows 50–59) so
  they sit centred in the freed body instead of touching the bottom rows; rows 60–63 are blank;
  message lines are unchanged (y = 11 + 9·i).
- **Text preview paging**: 6 rows per page instead of 5 (`FmpTextState` / `FmpTextScan` arrays
  are `[FMP_ROWS][22]` and `row_line[FMP_ROWS]`, `pages = ceil(rows / 6)`, `hit_page = row / 6`).
  The largest 256 KB preview is now at most 21,846 pages (was 52,429).
- **About is four pages** (`FMP_ABOUT_PAGES = 4`, `fmp_about_lines[4][FMP_ROWS + 1]` in
  `src/fmp_ui.c`, exported under `FMP_HOST_TEST`; drawn at y = 10 + 9·i, header title "About",
  right label `"1/4"` … `"4/4"`; Left/Up and Right/Down step one page and clamp at the ends,
  OK/Back leave — `fmp_in_about()` in `src/fmp_ui_flow.c`):
  1. `File Manager Pro` / `Version 1.1` / `Built for Momentum` / `Flipper Zero (f7)` / `Offline and private`;
  2. the feature list (`Browse, copy, move,` … `edit small files.`);
  3. `Receive from Phone:` — 1. copy `fmp_receive.html` to your phone, 2. open it in Chrome or Edge;
  4. `Receive from Phone:` — 3. in a folder hold OK, then More..., 4. pick Receive from Phone,
     5. connect and send.
  Every line is ≤ 20 columns; `ui.about_lines` checks that, the ASCII-only content, the NULL
  terminator, the page count and that the guide names the page, a browser, the menu path and
  the Connect/Send steps.
- **Tests**: `capture()` in `tests/test_ui.c` no longer knows about footers — it checks row 63
  empty, and that columns 0–1 / 126–127 carry ink only inside 9-row grid bars (title bar rows
  0–8, highlight bars from y = 9k, detected structurally as columns 0 and 1 solid for ≥ 9
  rows), the title bar, or the scrollbar (detected by its end caps at rows 10 and 62, accepted
  on rows 10–62). Window positions moved with the sixth row (e.g. browse top = cursor − 5,
  recycle top clamped to `count − 6`), text paging tests expect 6 rows per page, `ui.about_lines`
  is new, and the About navigation test walks all four pages and clamps at both ends.

## Phone sender page redesign and launcher icon (2026-12-23, user request)

- **Phone page (`tools/phone/fmp_receive.html`)**, same file name and protocol, 20,417 → 31,411
  bytes. Replaced the plain stacked panels with the layout described under "Layout of the
  sender page": Flipper-LCD palette, folder-mark header and favicon, numbered setup steps
  folded away when connected, a picker zone, a transfer card with state colours and a segmented
  bar, a quiet list of sent files, and a collapsed Activity log. Button labels (*Connect to
  Flipper*, *Send to Flipper*, *Stop sending*, *Disconnect*), `safeName()` and every protocol
  function are unchanged. Checked in headless Chrome 159: states driven through the page's own
  functions (`setLinked`, `setProgress`, `addRow`) at 320/360/390 px and desktop width, no
  script errors; not opened against a real Flipper. Two renders of the finished page sit in
  `docs/phone_page_idle.png` and `docs/phone_page_busy.png` (390 px wide phone viewport, states
  set through the page's own functions).
- **Launcher icon (`icon.png`, via `tools/gen_assets.py`)**: the old 10×10 spiral/square glyph
  was replaced by a folder with a tab and two file lines (`FAP_ICON` in `tools/gen_assets.py`,
  112 bytes, 1-bit palette PNG). The nine 9×9 header icons in `src/fmp_icons.h` were not
  touched (same SHA-256 `88ecc3b9…`). `dist/file_manager_pro.fap` rebuilt: same size 143,248
  bytes and same section sizes, new SHA-256 `1daffb5d9b320fb06415f2691f989e8c45146407accb7e98d6970f5289ee5289` (a build with the old icon reproduces the old
  SHA `d431aa1065e46e5d61b26b7a869b5ad85dc7970dc22dc96dd90a24d90d36a2a5`, which confirms the icon is the only difference). Host tests unchanged: 6,286
  checks, 0 failures. `dist/fmp_receive.html` is a fresh copy of the page.

## Screenshot gallery and overview poster (2026-12-23, user request)

- **`tools/gen_gallery.py`** (stdlib only, plus a local Chrome/Chromium for `--poster`) is the
  single source for the two files handed to GitHub Pages. It reads `docs/screenshots/`, asserts
  that its `CAPTIONS` table and its 12 `GROUPS` cover frames 01–65 exactly once, and writes:
  - **`docs/index.html`** — one self-contained page (32,747 bytes): folder-mark header, summary
    chips (65 screens, 128×64 1-bit, Momentum API 87.1, version 1.1, 143,248 bytes), three
    buttons (download the FAP, open the phone sender page, open the overview image), a section
    index, the overview poster, the 12 groups of 65 frames with captions, and a "Phone sender
    page" section with the two phone renders. Images use relative paths (`screenshots/…`,
    `overview.png`, `phone_page_*.png`); the FAP and phone-page buttons point one level up
    (`../dist/file_manager_pro.fap`, `../tools/phone/fmp_receive.html`). A dozen lines of
    inline script run only when the host name ends in `.github.io`: they take `<user>` and
    `<repo>` from the URL and rewrite the two `data-repo-path` buttons to
    `https://github.com/<user>/<repo>/blob/main/<path>` (branch `main` is assumed). Every other
    link is relative to the site root, which GitHub Pages serves from `/docs`.
  - **`docs/overview.png`** (`--poster`) — the curated compilation, 2528×4446 px (1264 CSS px at
    2× device pixel ratio, 400,929 bytes, RGB): 7 groups × 3 frames = 21 screens, chosen to show
    one representative state per feature area: Browse & select (01, 02, 03), Actions & safety
    (07, 04, 57), Search & storage (12, 18, 21), Duplicates & recycle (25, 27, 30), View & edit
    (34, 37, 41), Receive from Phone (60, 61, 62), Settings & info (52, 44, 53). Each frame is
    shown at its own 384×192 PNG size inside a rounded 1-px card, captioned `NN` + title; the
    header names version 1.1 and "21 of the 65 screens", the footer says the frames are renders
    from the 128×64 test canvas. Rendered in two passes of headless Chrome: `--dump-dom` with an
    `onload` script that writes `document.documentElement.scrollHeight` to a `data-h` attribute
    (measure), then `--force-device-scale-factor=2 --window-size=1264,H --screenshot` (capture).
    No image library is needed on this machine (none is installed).
- **Not changed:** no file under `src/`, `tests/` or `application.fam` was edited, so the FAP
  is the same `dist/file_manager_pro.fap` (143,248 bytes, SHA-256 `1daffb5d…`) and the host
  results stand (6,286 checks, 0 failures). `sh tests/run_tests.sh` rewrites
  `docs/screenshots/`, so `python3 tools/gen_gallery.py --poster` should be re-run after a
  capture that changes any frame's look (the script fails loudly if frame numbers move).
- **Checked:** headless Chrome 159 — page loaded at 390, 768 and 1280 px widths (68 images, none
  broken, no horizontal overflow), 13 in-page anchors all resolve, every relative `href`/`src`
  exists on disk; poster inspected at full resolution (header, group headings, captions,
  footer). **Not checked:** rendering on a live GitHub Pages host (no repository URL or branch
  was given), Safari/Firefox, and the page's `img` lazy-loading on a real phone.
