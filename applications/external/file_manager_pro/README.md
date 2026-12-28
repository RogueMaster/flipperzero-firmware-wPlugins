# File Manager Pro

A standalone file manager application (FAP) for **Flipper Zero running Momentum firmware**.
It installs as its own app under *Apps → Tools* and leaves the stock Momentum file browser
and every other system app untouched.

Built against Momentum firmware `dev` @ `d3f89df` (2026-08-18, API 87.1). The FAP in
[`dist/file_manager_pro.fap`](dist/file_manager_pro.fap) is compiled, packed and passes
`APPCHK` (API version and exported-symbol check).

| | |
|---|---|
| App ID | `file_manager_pro` |
| Entry point | `file_manager_app` |
| Category | Tools |
| Version | 1.1 (`fap_version="1.1"`, About page shows `Version 1.1`) |
| Requires | `gui`, `storage`, `notification`, `bt` |
| Stack | 8 KB (loader thread, heap-allocated) |
| Binary | 143,248 bytes (ARM 32-bit, stripped FAP); loaded sections 81,380 bytes (`.text` 68,052 + `.rodata` 13,312 + `.ARM.exidx` 8 + `.bss` 8) |
| App data | `/ext/.file_manager_pro/` (hidden folder on the SD card) |

[![File Manager Pro overview: 21 of the 65 screens, grouped from Browse & select to Settings & info](docs/overview.png)](docs/overview.png)

A compiled overview of 21 screens is in [`docs/overview.png`](docs/overview.png) (shown above;
click for the full-size 2528×4446 image). The browsable gallery — all 65 screens in 12 groups
plus the phone sender page — is the single file [`docs/index.html`](docs/index.html), written
to work as a GitHub Pages site (repository *Settings → Pages → Deploy from a branch →* `main`,
folder `/docs`). Every frame is a render of the app's own drawing code through the 128×64 host
test canvas, not a photograph of hardware; the individual PNGs are in
[`docs/screenshots/`](docs/screenshots) (index at the bottom of this file).

---

## Install

### Option A — copy the FAP (no toolchain needed)

1. Put the SD card in the Flipper (or connect the Flipper by USB and open qFlipper's file manager).
2. Copy `dist/file_manager_pro.fap` to **`SD Card/apps/Tools/file_manager_pro.fap`**
   (any folder under `apps/` works; `Tools` matches the category).
3. On the Flipper: **Apps → Tools → File Manager Pro**.

The stock Momentum browser is not modified or replaced.

### Option B — build and install with `fbt` (SDK)

```sh
# 1. copy the app into the firmware tree as a user app
cp -R file_manager_pro/src file_manager_pro/application.fam file_manager_pro/icon.png \
      <Momentum-Firmware>/applications_user/file_manager_pro/

# 2. build only this app
cd <Momentum-Firmware>
./fbt fap_file_manager_pro
#    -> build/f7-firmware-C/.extapps/file_manager_pro.fap

# 3. (optional) install straight to a connected Flipper
./fbt launch APPSRC=applications_user/file_manager_pro
```

`file_manager_pro/tests/` is host-only and is not needed for the firmware build.

---

## What it does

**Main menu:** Browse Files · Quick Access · Search Files · Storage Analyzer · Duplicate
Finder · Recycle Bin · Favorites · Recent Files · Clipboard · Operation History · Settings · About.

### Browse files
- Double-panel-style workflow: open a folder, copy/cut, walk to another folder with Left/Back
  (the scroll position, filter and sort of every folder are remembered per visit), paste.
- Pixel-art type icons (folder, NFC, IR, Sub-GHz, app, text, config, image), hidden-file toggle,
  sort by name / size / type / modified, ascending or descending (folders always first).
- Extension filter (All / NFC / IR / Sub-GHz / Apps / Text / Config / Image / custom extension
  such as `txt,md,csv,log`). Folders stay visible while a filter is active.
- Multiple selection: *Select Mode*, *Select All*, *Deselect All*, *Invert*, *Select by
  extension* (nfc, ir, sub, fap, txt, config, image or custom), then batch Copy / Cut / Delete /
  Add to Favorites / Select All / Deselect All.
- Page menu (Hold OK, or Hold OK in an empty folder): New Folder, New File, Receive from
  Phone, Paste here (when the clipboard holds something), Select Mode, Sort submenu, Filter
  submenu, Refresh, Clear Clipboard (when the clipboard holds something).
- Item menu (Hold OK on an item): Open, Copy, Cut, Add to Quick Access (folders), Rename,
  Delete (only if the item is not protected and the folder is writable), Add to Favorites,
  Select Mode, Info, Page Menu.
- No screen has a bottom bar (footer). The rows run all the way down, so every list and
  action menu shows six entries at once (y = 10, 19, 28, 37, 46, 55; the last highlight bar
  ends on row 62, row 63 stays empty) and the 2-px scroll indicator on the right shows the
  position. Counters and pager numbers (`3 items`, `Pg 1/15`, `2/4`) sit in the title bar.
- Recycle bin on by default: Delete moves items to `/ext/.file_manager_pro/recycle/`; switch it
  off in Settings to make Delete permanent.

### Quick access
- Built-in shortcuts that are detected on the card when the folders exist: Applications,
  NFC Files, Infrared Remotes, Sub-GHz Files, Text Files, Notes, Music.
- Up to 6 custom folder shortcuts with a custom label (Hold OK on a shortcut to open / remove).

### Search
- Name search (case-insensitive, substring) across the whole card or the current folder, with
  optional type filter (all, folders, files, NFC, IR, Sub-GHz, apps, text, config, image, other),
  minimum size (0, 4 KB, 64 KB, 1 MB) and age (any, today, 7 days, 30 days, older).
- Depth-limited recursive scan driven by the UI tick; cancellable at any moment; up to 32
  results with a "more matches" notice. Results have their own item menu (open, open folder,
  copy, cut, rename, delete, favorite, info).

### Storage analyzer
- Streaming scan of `/ext`: used / free / capacity, per-category usage (Apps, NFC, Infrared,
  Sub-GHz, Other), scanned bytes and entries.
- Largest files (12), largest folders (8), usage per extension (16; grouped by the whole
  extension up to 23 characters, shown as the first 8). Each list is browsable and
  its items can be opened or inspected from a menu. Cancellable; reports an error state when
  the card is unavailable.

### Duplicate finder
- Finds files with identical size, hashes them in a streaming pass and confirms each candidate
  group **byte-by-byte** before showing it. Up to 8 groups of up to 6 members; shows the
  recoverable space.
- In a group: toggle members (one copy is always kept selected-out by default), Hold OK for
  Open / Info / Trash / Delete, with a confirmation that names the number of copies.

### Recycle bin
- Every trashed item keeps its original path, deletion time, size and type in a `meta` file.
- Restore, Restore All, Delete (permanently), Empty Bin; conflicts are handled with
  "keep both under a new name". Corrupt, missing or escaping entries are never listed or trusted.
- The bin summary shows entry count and bytes; per-item menu and page menu.

### Viewers and editor
- **Text viewer**: streaming preview of text files up to 256 KB, with lines / wrap / info and
  "Open in Editor" when the file is editable.
- **Editor** (files up to 8 KB and 256 lines): insert / edit line, delete line, save with
  confirmation, optional `.bak` copy of the previous version, discard confirmation when there
  are unsaved edits. Save is atomic: a failed write leaves the original byte-identical.
- **Hex viewer**: 16 bytes per row, offset, hex and ASCII columns (ASCII can be toggled),
  paging and a menu to jump to a page / toggle ASCII.

### Receive from Phone (phone → Flipper over Bluetooth LE)
- Receive files sent from a phone into the folder you are browsing. Open that folder, press
  **Hold OK → More... → Receive from Phone** (in an empty folder Hold OK opens that menu
  directly); the Flipper shows "Receive from Phone" and waits.
- Only the Flipper's built-in Bluetooth radio is used — no cable, no external GPIO module and
  no Flipper mobile app. While the screen is open the Flipper runs its own BLE serial profile
  and the phone sees a device named `FMPro …` (for example `Flipper FMPro flipper`). The stock
  BLE profile and the Flipper mobile app work again as soon as you leave the screen.
- **The phone needs the sender page**: [`tools/phone/fmp_receive.html`](tools/phone/fmp_receive.html),
  a single self-contained HTML file (no server, no install, ~31 KB). Open it in **Chrome or
  Edge** (Web Bluetooth is not available in Safari or Firefox), tap *Connect to Flipper*, pick
  the `FMPro …` device and type the pairing PIN shown on the Flipper. The page has to be opened
  from `https://`, `http://localhost` or as a local file. Pick one or more files, tap *Send to
  Flipper* and keep the page open until the Flipper says `Saved!`.
  The page is laid out for a phone held upright: one column sized to the visible screen height
  (safe-area padding for notches and the home bar), 48 px buttons, the status line and the
  Connect/Disconnect button on one row, and a four-step setup list that folds away once the
  Flipper is connected. A transfer card shows the file name, a large percentage and a segmented
  bar that is orange while sending, green when the Flipper has verified the file, red on
  failure; the newest sent file is listed underneath and the raw log is folded into an
  *Activity* row. Its icon (also the browser-tab favicon) is the app's folder mark, drawn from
  the same 10×10 grid as `icon.png`, in the Flipper's orange on a warm black page.
  Previews: [docs/phone_page_idle.png](docs/phone_page_idle.png) (not connected),
  [docs/phone_page_busy.png](docs/phone_page_busy.png) (sending, 46%).
- Files are written straight into the open folder in 128-byte chunks. Before each file the
  Flipper checks the name, the free space and that it can create the file; at the end it
  compares the size and an FNV-1a 64 hash with the values the phone sent. Only then is the file
  kept. The screen shows `Receiving...` (file name, progress bar, bytes, `n/N` when several
  files are offered) and `Saved!` with the number of files only after every file verified. A
  file that does not verify is deleted again.
- Names are made safe: path separators, backslashes and characters FAT does not allow become
  `_`, leading blanks and trailing blanks/dots are trimmed, the name is cut to 120 characters,
  and a name that is already taken gets a ` (1)`, ` (2)`, … suffix instead of overwriting
  anything.
- Read-only places are refused: `/ext/.file_manager_pro` and the other protected folders
  answer "Cannot save here." / "Open another folder." before Bluetooth is even started. Files
  go into the folder that was open when the screen was entered (the card root `/ext` if no
  folder was open).
- Either side can stop: Back on the Flipper (the phone is told to stop and the unfinished file
  is deleted) or *Stop sending* on the page. A lost Bluetooth link, a write error or a failed
  verification ends in `Receive Failed` with `Nothing was saved.` for that file; files that were
  already finished and verified earlier in the same batch stay saved.

### Information
- File info: path, name, size, type, modified time, read-only flag, writable status.
- Folder info: entry count, total size, writability, path.

### About
- Four pages, flipped with Left/Right or Up/Down (the title bar shows `1/4` … `4/4`):
  1. app name, version, "Built for Momentum", "Flipper Zero (f7)", "Offline and private";
  2. the feature list;
  3. **how to receive files from a phone**: copy `fmp_receive.html` to the phone, open it in
     Chrome or Edge;
  4. hold OK in a folder, choose More... → Receive from Phone, then Connect and send on the
     phone. The full details are in [Receive from Phone](#receive-from-phone-phone--flipper-over-bluetooth-le)
     above and in [`tools/phone/fmp_receive.html`](tools/phone/fmp_receive.html).

### Favorites, Recent, History, Clipboard
- Favorites (up to 10), Recent files (up to 8, only files actually opened), Operation History
  (up to 16 operations with time, item count and success mark; OK shows details).
- Clipboard screen shows what is on the clipboard (paths + copy/cut) with Clear.

### Settings
Hidden files · Sort by (Name / Size / Type / Modified) · Order · Recycle bin on/off ·
Confirm deletes · History on/off · Recent files on/off · Editor `.bak` on/off · Vibration.
Settings, favorites, shortcuts, recent, history, recycle metadata and clipboard are persisted
under `/ext/.file_manager_pro/`.

---

## Controls

| Screen | Keys |
|---|---|
| Menus / lists | Up/Down move, OK select, Back leave; scroll indicator on the right. No screen has a bottom bar; every list, menu and action menu shows six entries at once |
| Highlighted row | OK = open, **Hold OK** = item / page menu |
| Browse | Left = parent folder (at `/ext` = back to main menu); Right on a folder = enter |
| Select mode | OK toggles the mark, Left exits select mode, hold OK = batch menu |
| Confirm | Up/Down choose, OK confirm; destructive confirmations start on **Cancel** |
| Text input | Native Flipper keyboard; **Back** cancels the prompt |
| Progress / scanning | Back cancels; the job finishes the current chunk before stopping |
| Conflict dialog | Keep Both (new name, default) · Skip This Item · Replace Existing… · Cancel Operation · Apply to All |
| Viewers | Up/Down scroll, Left/Right page, OK toggles ASCII (hex), Hold OK = menu |
| About | Left/Right (or Up/Down) flip through the four pages, OK/Back leave |
| Receive from Phone | Back cancels the transfer (press again or OK to leave); OK/Right leaves when finished, cancelled or failed; the phone side uses **Connect to Flipper** / **Send to Flipper** / **Stop sending** on the sender page |

---

## Safety model

- **Never silently overwrites.** Existing destinations raise the conflict dialog. *Replace*
  needs a second confirmation, moves the old file to a `.fmp-replaced*` backup, verifies the
  new copy, and only then removes the backup; on failure or cancel the old file is restored.
- **Atomic copies.** Files are written to `.fmp-part*` in the destination folder, flushed,
  read back and compared (size + FNV-1a 64 hash), then renamed into place. A failed copy never
  publishes a truncated file and never touches the source.
- **Interrupted operations.** A `.fmp-part*` left behind by a power cut or card pull is hidden
  from listings and reclaimed the next time its folder is opened (a live job's temp file is
  never touched). Re-running the copy converges to a correct file.
- **Move, trash and delete** finish the complete copy phase before the first source is removed;
  a failure in the copy phase leaves every source in place.
- **Protected paths.** These are refused for delete, trash, cut, overwrite, rename, restore into
  and as job destinations: `/ext` itself, the whole `/int` volume, `/ext/.file_manager_pro`,
  `/ext/.fseventsd`, `/ext/.Trashes`, `/ext/System Volume Information`, and `/ext/apps` itself
  (apps inside it can still be managed individually). New folders/files can be created in
  `/ext` and `/ext/apps`, but neither can be renamed or removed.
- **Path validation.** All paths must be clean absolute `/ext...` or `/int...` paths; `.`/`..`
  segments, double slashes, trailing slashes, backslashes and control bytes are rejected, and
  file names cannot contain `/ \ : * ? " < > |`. Copying or moving a folder into itself is
  refused. The fake storage in the tests enforces the same rule, so a buggy path can never
  reach the host filesystem outside the throwaway tree.
- **Corrupt persisted state** (settings, favorites, shortcuts, recent, history, recycle `meta`)
  is validated field by field; bad lines are skipped or clamped and bad recycle entries are
  never listed or restorable. Persisted files are read into fixed buffers and written
  atomically (temp file + rename) under `/ext/.file_manager_pro/`.
- **Bounded memory, small launch footprint.** The app state `FmpApp` is 7,520 bytes on the ARM build (it used to be 22,344); Quick Access, Favorites, Recent, file sizes of the storage scan, editor line tables,
  the job's folder-walk frames, directory destinations and the Receive from Phone buffers (about
  1 KB: 32-byte reply frame, 256-byte receive ring, 143-byte frame buffer and a 633-byte
  folder/path/name block) are heap blocks allocated only when that screen or operation runs. Every allocation goes through
  `fmp_zalloc()`, which checks the remaining heap and returns NULL (shown as "Out of memory")
  instead of letting the firmware allocator abort the app. Hard caps everywhere: directory cache
  grows on demand up to 1,024 entries / 16 KB of names (a folder is never loaded without limit),
  selection 64, search results 32, duplicate table 64 files / 8 groups, scan depth 10, job roots
  64, copy chunk 4 KB. Large files are streamed, never loaded whole (text preview is capped at
  256 KB, editor at 8 KB).
- **Cancellable and responsive.** Every long operation is a state machine advanced in small
  slices from the 33 ms UI tick; drawing and input stay responsive and Back cancels promptly.
- **Receive from Phone keeps only verified files.** A file is written into the open folder (or
  a fresh `name (N).ext`) and kept only when its size and FNV-1a 64 hash match the phone's END
  frame; a hash or size mismatch, a write error, a phone cancel or a lost link deletes the
  unfinished file, so a partial or corrupt file is never left behind and a failure is never
  shown as `Saved!`. Existing files are never overwritten, protected folders are refused before
  the link starts, and frame parsing is bounds-checked (known types, exact lengths, CRC-16,
  256-byte ring buffer, 143-byte frame buffer) with anything malformed dropped.
- **SD card vanished.** Browse, search, storage, duplicates, recycle bin, viewers, folder
  creation and jobs all fail with a readable message or an explicit error state and recover
  when the card is back.

---

## Verification status

**Verified here**
- Firmware build with the real Momentum `dev` SDK: `./fbt fap_file_manager_pro` → success,
  `APPCHK` passed, FAP written to `dist/file_manager_pro.fap`.
- Host test suite (AddressSanitizer + UndefinedBehaviorSanitizer): **6,286 checks, 0 failures**
  across 132 named test sections (104 test functions) in 7 compiled suites: util & persistence 311,
  scan/viewers 428, operations & job engine 571, UI flows 2,457, robustness 658, Receive from
  Phone protocol 1,091, audit regressions 770. See [docs/TESTING.md](docs/TESTING.md).
- Receive from Phone is covered on the host by `tests/test_share.c`: the real frame
  encoder/decoder and receive state machine run over a fake BLE link (single and multi-file
  receives, name cleaning and unique names, every ACCEPT refusal, verification failure,
  out-of-sync DATA, write error, cancel from either side, lost link, hold/retry flow control,
  CRC/length faults and parser resync, entry points and screens driven through keys), and its
  four screens are among the rendered screenshots.
- The phone sender page was rendered in headless Chrome at 320, 360 and 390 px phone widths and
  at desktop width, with its idle, connected, sending, done, failed and log-open states driven
  through its own functions; no script errors, and the protocol helpers are byte-identical to
  the version before the redesign. It was not tried against a real Flipper (see below).
- The gallery page (`docs/index.html`) and the compiled overview (`docs/overview.png`, 21
  screens in 7 groups) are both generated from `docs/screenshots/` by `tools/gen_gallery.py`.
  In headless Chrome the page loaded all 68 images at 390, 768 and 1280 px with no horizontal
  overflow, every internal anchor and relative link resolved to a file in the repository, and
  there were no script errors. The page has not been served from a real GitHub Pages site, so
  the rewrite of the two repository links to `github.com/<user>/<repo>/blob/main/...` (which
  runs only on `*.github.io` hostnames) is untested against a live host.
- Multi-agent audit, round 1: 30 audit agents were requested, 6 completed before the agent pool
  filled (cancellation, job engine, path helpers, recycle/single-item operations, UI
  input/state flow, persistence/parsing). Every confirmed finding was fixed and has a
  regression test in `tests/test_audit.c`; see [docs/TESTING.md](docs/TESTING.md) for the
  defect table.
- Multi-agent audit, round 2: 50 agents were requested, **2 completed** — the other 48 were
  refused by the agent pool ("All runs are busy") and produced no report. The two reports that
  did arrive (a `docs/TECHNICAL.md` accuracy review and a constants/buffer-size review) were
  checked against the source and their confirmed findings fixed: 17 documentation corrections,
  extension buckets in the Storage Analyzer that merged long extensions, and a defensive
  directory-read buffer.
- Multi-agent audit, round 2, part B (layout and data extremes): six grouped agents were started
  for 50 topics; **two reported** (F: rendering inside the frame; D: scanners, persisted data and
  memory safety) and the other four were refused by the agent pool ("All runs are busy") with no
  report. All ten confirmed findings are fixed and covered by regression tests: the confirm
  buttons overlapping the footer, centred text pinned to the left edge, the Info "Modified"
  value column, About and plain dynamic lines clipped at the right edge, and 1-px elements at
  x = 1; hex page count wrapping at 4 GiB−1, the storage top-8 following readdir order instead
  of size, 5/6-digit text gutters cut, and a line of 512+ characters silently truncated on edit.
  Layout is now enforced by the tests on every captured frame rather than checked by hand.
- All 65 screenshots were rendered by the same UI draw code through the fake 128×64 canvas.
  Each capture is checked against one unified inset rule (no screen has a footer bar):
  - all 20-column text rows start at x = 2 (columns 0 and 1 are never used), so the widest row
    ends at column 121; 21-character lines are not used anywhere;
  - right-aligned text (title-bar right label, info values) ends at column 125, leaving columns
    126 and 127 clear;
  - the only pixels allowed in columns 0–1 are the 9-row title bar (rows 0–8) and 9-row
    highlight bars (rows 9–17, 18–26, … 54–62; they span columns 0–125; the conflict dialog's
    option bars, rows 21–29 and 53–61, are the only full-width ones), and columns 126–127 carry
    only the title bar and the 2-px scrollbar (track rows 10–62, detected by its end caps at
    rows 10 and 62);
  - every list and menu uses the whole body: six rows at y = 10, 19, 28, 37, 46, 55, the last
    highlight bar ending on row 62;
  - the confirm dialog has its buttons at rows 50–59, the Receive from Phone screen draws no
    rows 54, 62 or 63, the conflict dialog's option bars end on row 61, and row 63 is empty on
    every screen. There is no footer anywhere: counters and pager numbers moved into the title
    bar's right label (9 columns, e.g. `3 items`, `Pg 1/15`, `2/4`, `50%`).

**Not verified — no Flipper hardware was connected**
- Real-device runtime (timing, stack depth, vibration, actual SD-card behaviour, real SD
  removal, screenshots of the physical LCD). Everything above was verified against the real
  SDK for compilation/API checks and against host fakes for behaviour. Please treat the first
  on-device run as a smoke test.

See [Known limitations](#known-limitations) below.

---

## Repository layout

```
file_manager_pro/
├── application.fam          FAP manifest
├── icon.png                 10x10 1-bit app icon: folder tab + two file lines (also the phone page mark)
├── dist/file_manager_pro.fap  compiled, packed, APPCHK-clean FAP
├── src/
│   ├── fmp.h                all types, constants, prototypes (single source of truth)
│   ├── file_manager.c       app entry, View wiring, text-input callback, host alloc hooks
│   ├── fmp_util.c           paths, names, sizes, time, settings & list persistence
│   ├── fmp_scan.c           directory cache, search, storage, duplicates, viewers, editor load
│   ├── fmp_ops.c            single operations, recycle bin, job engine, conflict handling
│   ├── fmp_share.c          Receive from Phone: "FM" wire protocol + receive state machine
│   ├── fmp_share_ble.c      Receive from Phone: private BLE serial profile (firmware only)
│   ├── fmp_ui.c             27 screen draw routines, 5x7 font, 9x9 icons
│   ├── fmp_ui_flow.c        input handlers, navigation, menus, actions, tick
│   ├── fmp_font.h           generated 5x7 pixel font
│   └── fmp_icons.h          generated 9x9 XBM icons
├── tests/                   host test harness (fake storage + fake GUI), see docs/TESTING.md
├── tools/
│   ├── gen_assets.py        regenerates fmp_font.h, fmp_icons.h and icon.png (stdlib only)
│   ├── gen_gallery.py       builds docs/index.html and (--poster) docs/overview.png
│   └── phone/fmp_receive.html  Receive from Phone: sender page for the phone (Chrome / Edge)
└── docs/
    ├── TECHNICAL.md         architecture, data formats, job engine, Receive from Phone protocol, design decisions
    ├── TESTING.md           test report: scope, counts, coverage, gaps
    ├── index.html           screenshot gallery page for GitHub Pages (generated by tools/gen_gallery.py)
    ├── overview.png         21-screen compilation poster, 2528x4446 (generated by tools/gen_gallery.py --poster)
    ├── phone_page_idle.png  phone sender page, not connected (390x844 viewport)
    ├── phone_page_busy.png  phone sender page, sending at 46%
    ├── screenshots/         65 PNGs (3x scale of the 128x64 frames)
    └── screenshots_pbm/     raw 128x64 P4 bitmaps
```

## Known limitations

- **No on-device run yet** (see above). Host tests use a fake SD card; real card latency, a
  physically removed card mid-write, and low-battery brown-outs are handled by design
  (temp files, read-back, backup + restore) but not observed on hardware.
- **Storage numbers in the screenshots** come from the host disk's `statvfs`, so they look
  large (hundreds of GB); on the Flipper they show the SD card's real capacity.
- **Text search is by name only**, not file contents.
- **Text viewer preview is capped at 256 KB**; larger files show the first 256 KB with a notice.
- **Editor is line based**, limited to 8 KB / 256 lines and to `/ext` files (not `/int`).
- **Duplicate finder** keeps at most 64 candidate files (same-size groups) and 8 verified
  groups; very large duplicate sets report "more" instead of listing everything. Only files
  are compared (not folders).
- **Recycle bin** lists the newest 32 entries; when older ones exist the title bar shows `+N older` (up to `+99 older`) or `99+ older`.
  They stay on the card and **Empty Bin** reclaims them all. Junk folders in the recycle directory
  (not created by the app) are ignored and must be removed manually.
- **Selection** is capped at 64 items per batch.
- **Clipboard does not survive closing the app** (it is session state); favorites, shortcuts,
  recent, history, settings and recycle metadata do persist.
- `/int` can be browsed and inspected, but nothing in it can be modified, copied into or moved.
- **Favorites and custom quick shortcuts are restricted to `/ext` paths.**
- **Receive from Phone needs a Web Bluetooth browser on the phone** (Chrome or Edge; not Safari
  or Firefox) and the bundled `tools/phone/fmp_receive.html` page. There is no native phone app.
  While the Receive screen is open the stock BLE profile is paused, so the Flipper mobile app is
  disconnected until you leave the screen. Transfers are stop-and-wait, one 128-byte chunk per
  frame; each frame is one GATT write, so the phone's link must allow a 146-byte ATT MTU (the
  BLE minimum of 23 is not enough on some Android phones), and speed depends on the phone and
  the BLE connection. The sender page and the BLE link were not yet exercised against a
  physical Flipper.
- Not translated: English only.
- Timing, stack usage and RAM headroom on the device are estimates (8 KB stack configured);
  they have not been profiled on hardware.

---

## Screenshot index

| # | Screen | # | Screen | # | Screen |
|---|---|---|---|---|---|
| 01 | Main menu | 21 | Storage: folders | 41 | Hex view |
| 02 | Browse root | 22 | Storage: extensions | 42 | Hex view, ASCII off |
| 03 | Browse, select mode | 23 | Duplicate finder, start | 43 | Hex viewer menu |
| 04 | Batch actions menu | 24 | Duplicate finder, scanning | 44 | File info |
| 05 | File item menu | 25 | Duplicate finder, summary | 45 | Folder info |
| 06 | Folder item menu | 26 | Duplicate group menu | 46 | Favorites |
| 07 | Page menu | 27 | Duplicate group | 47 | Favorites menu |
| 08 | Select by extension | 28 | Duplicate item menu | 48 | Recent files |
| 09 | Filter menu | 29 | Duplicate delete confirm | 49 | Recent menu |
| 10 | Quick access | 30 | Recycle bin | 50 | Operation history |
| 11 | Quick item menu | 31 | Recycle item menu | 51 | History details |
| 12 | Search form | 32 | Recycle page menu | 52 | Settings |
| 13 | Search in progress | 33 | Recycle delete confirm | 53 | About, page 1 |
| 14 | Search results | 34 | Text viewer | 54 | About, page 2 |
| 15 | Result item menu | 35 | Text viewer lines | 55 | Progress |
| 16 | Storage analyzer, start | 36 | Text viewer menu | 56 | Conflict dialog |
| 17 | Storage analyzer, scanning | 37 | Editor | 57 | Replace confirmation |
| 18 | Storage summary | 38 | Editor menu | 58 | Message |
| 19 | Storage: largest files | 39 | Editor save confirm | 59 | Clipboard menu |
| 20 | Largest file menu | 40 | Editor discard confirm | 60 | Receive: waiting for phone |
| — | — | — | — | 61 | Receive: progress |
| — | — | — | — | 62 | Receive: saved |
| — | — | — | — | 63 | Receive: failed |
| — | — | — | — | 64 | About, page 3 (receive, part 1) |
| — | — | — | — | 65 | About, page 4 (receive, part 2) |


## License

This project is licensed under the GNU General Public License v3.0. See LICENSE.
