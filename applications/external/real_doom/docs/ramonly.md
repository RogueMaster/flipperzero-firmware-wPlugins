# RAM-only build (Real DOOM, `application.fam` at the repository's root)

The game with nothing written to flash: a regular FAP on stock firmware 1.5.1.
Status (21.12.2026): **E1M1 starts and plays** in FlipperEmu (QEMU, official
1.5.1 with its BLE stack) and on a device (official 1.5.1, radio stack 1.20):
zone 28160 B (27904 needed), 6.2 fps, SD 100-140 ms a frame (~100 reads: the
page cache is 1.4 KB), 3.1 of the 4.5 KB stack used. E1M8 needs 3.4 KB more
zone, the other maps far more.

When the blocks do not fit (other apps left the heap in pieces), the app
offers to restart the Flipper (OK) or to leave (Back).

## Layout

- The FAP is only the loader (`fap/doom_loader.c` under `FZ_RAM_BUILD`, plus
  the gray display): 12.7 KB of sections.
- The engine is an image of its own, `fap_ram/files/engine_ram.bin` (in the
  FAP's assets, unpacked to the SD card by the firmware):
  `port/tools/build_engine_ram.py` (the manifest's `fap_extbuild`, so a plain
  `ufbt` at the root builds it all, as the Flipper Apps Catalog does) →
  `blob_ram.ld` → `port/tools/mkblob_ram.py`.
  Code reaches globals and constants through the GOT in r9, as the flash
  image does. The image is linked twice at two pairs of placeholder
  addresses; the words that differ by the code or the RAM delta are the
  relocations (274), anything else is a build error.
- At start the loader mallocs the code segment (69.7 KB: .text + .rodata) and
  the RAM segment (14.8 KB: .got, .data, .bss), then the zone from what is
  left. Each game it reads the image from the SD card again and applies the
  relocations a few words at a time (18 ms).

Why not the engine linked into the FAP: the firmware's ELF loader needs the
`.fast.rel.text` table (21 KB, one block) on top of the sections and fails
(its log says "Error loading section '.text'": it strips the `.fast.rel`
prefix). Without that table its slow path caches every symbol and runs the
firmware out of memory.

## What it leaves out, for the memory

| | saved |
|---|---|
| music (`FZ_NO_MUSIC`; the effects stay, see below) | its code and mixing buffer |
| Doom-style screens and the game's messages (`fap/ui_none.c`) | 2.9 KB code, 1 KB heap |
| raw SD sector reads (the file API instead) | 3.4 KB |
| the WAD converter: a plugin with its screen (`fap/wadconv_plugin.c`), loaded only to make FZDOOM.WAD | 2.7 KB + the converter |
| the start screen (the controls) and the screen calibration: a plugin (`fap/calib_plugin.c`), loaded before the game | 1.6 KB + the start screen |
| engine menu, intermission, finale, cheats (`FZ_LITE`, `engine/fz_lite.c`) | 9.7 KB code, 3 KB RAM |
| 2 static pager pages instead of 16 (the zone gives the rest) | 7 KB |
| renderer limits drawsegs 40, openings 480, vissprites 16 | 2.4 KB |
| line cache 32, frame cache 16, pager slots 64 | 1 KB |
| game thread stack 4.5 KB | 0.5 KB |

The game starts on E1M1 at once. A level's end returns to the loader
(`FZ_EXIT_LEVEL_DONE`), which shows an end screen: the whole episode, music
and saves are the full app's (the other maps mostly do not fit in the memory
left). Back held returns to the loader too.

The renderer limits are below the full E1M1 walk's peaks (drawsegs 55,
openings 558, vissprites 13). Doom skipped a seg past the limits altogether,
and on the device the floor went missing in places; now (R_StoreWallRange,
all builds) such a seg is drawn with its floor and ceiling marks and only not
kept for clipping sprites (a sprite behind it may show through) and its
masked middle texture is left out. Past 16 vissprites the farthest are not
drawn.

## Budget (FlipperEmu, launched from the menu, USB out)

| step | free heap |
|---|---|
| app start | 127.9 KB |
| after the gray display | 117.1 KB |
| code + RAM segments | 84.5 KB of it |
| zone | 28.4 KB (E1M1 needs 27.9: `FZ_ZONE_BYTES` in the simulator) |
| left to the firmware | ~3.3 KB |

Launched over the USB CLI there is ~8 KB less: it does not fit. Plugging USB
in during play crashes the firmware (the CLI's session takes memory there is
not), as with the flash build.

## Measuring

- `FlipperEmu` in WSL (see the memory notes): push the FAP while the emulator
  is stopped (an online push leaves the heap ~30 KB lower), boot, unplug USB,
  start from Apps → Games. The loader logs the heap at each step of its start
  (`heap ...` lines in the firmware log), `last_run.txt` has the reserve.
- `FZ_ZONE_BYTES=n` in the simulator: the least zone to the byte.
- `EXTRA_DEFS`/`EXTRA_CFLAGS` for `build_engine_ram.py`; `ZONE_MIN`,
  `HEAP_RESERVE`, `ZONE_PIECE_MIN` can be set in `application.fam`.
- LTO in the FAP saves only ~2 KB; compiler flags (-fno-jump-tables etc.)
  under 100 B.

## Speed: the 4-bit frame (FZ_FRAME4)

On the device a frame took ~160 ms, 100-140 of them waiting for the SD card:
the page cache had 1.4 KB, and ~100 pages a frame were read again. The gray
frame is 4 bits a pixel in this build (`fz_graymap.h`: `fz_frame_put`/
`fz_frame_get`, the SIMD subframes in `flipper/fap/gray_render.h`), levels up
to 15 (a calibration of more levels plays at 8, its rate and gamma kept):
4 KB more zone, a page cache of ~6 KB.

Same session in the emulator, first 300 frames: 105/93/85 → 58/46/47 SD
reads a frame (46/40/37 → 28/23/23 ms of SD there; a read costs ~2.5 times
as much on the device).

Checks: the simulator's gray frames of the E1M1 walk are the same byte for
byte from a byte-a-pixel and an FZ_FRAME4 build (levels 4, 8, 15;
`FZ_DUMP1`); `port/tools/test_gray_render.sh` builds the subframes on a PC
from both layouts against the plain rule (2800 subframes, periods 2..15).

## More room (21.12.2026)

| | saved |
|---|---|
| the image without PIC: every address in it is moved by the loader anyway, so no GOT in r9 (`build_blob_ram.sh`, `PIC=`) | 2.4 KB code, 0.86 KB RAM (and r9 free, 0.5 KB less stack) |
| start-up code (`D_DoomMainSetup`, section `.fzonce`, last in the code segment) given to the page cache when done (`PG_AddFixedPages`) | 3 pages |
| the display's pacing in 32-bit arithmetic (no 64-bit division from libgcc) | 0.9 KB |
| `-flto-partition=none` | 0.25 KB |

Not worth it or nothing there: compiler flags (-Oz is -Os here, -fno-jump-tables 0.1 KB); the engine's constants and buffers are all used in play; the lump-name hash is already freed at level start; Bluetooth on or off in the settings makes 16 bytes of difference.

Emulator, same session: zone 32.9 → 37.0 KB, page cache 6.1 → 12.7 KB (with the 2 static and 3 fixed pages), SD reads in the first 300 frames 58/46/47 → 42/32/32.

## Sound effects

`fap/sound.c` with `FZ_NO_MUSIC`: the effects alone, read straight into the
DMA ring's half and scaled there (no mixing buffer, no music code): 1.8 KB of
code, ~2.5 KB of heap (the thread and the 1 KB ring). The music would stream
from the SD card, which the game waits on already. The loader reserves the
engine's blocks with the player running; if the zone falls short of
ZONE_MIN, it stops the player and reserves again (`; no sound, no room` in
last_run.txt). The volumes are sound.conf's (the flash build's menu).

Emulator: zone 37.0 → 33.0 KB with sound, page cache ~6 KB. The emulator's
speaker plays tones, not this 125 kHz PWM, so it is silent there; a debug
count showed the ring's halves filled with effect samples while shooting.

An open USB session (qFlipper, the CLI) takes ~8 KB: launched with one, the
device had 113.7 KB at the reserve where the emulator has ~122. A cable
without a session takes nothing.

So does the phone app's RPC session over Bluetooth, and more as the phone
asks for things: on the device the firmware ran out of memory in play. With
Bluetooth on (advertising or connected) the app asks first, a firmware
dialog, "Bluetooth is on / Doom needs its memory": OK lets the phone go
(`bt_disconnect`: the session closed, no advertising), Exit leaves; at the
end it advertises again. Tried in the emulator with its phone on the link
(an RPC session, a ping): the session closed, the game ran, Bluetooth back
after.

Found along the way, for both builds: while waiting for the next tic the
engine spun, and the firmware's timer thread (priority 2) did not run, so
the input service's long press never came and Back held did not quit once
the game ran ahead of the clock. The engine now sleeps a millisecond there
(`I_WaitTic`), and the loader times Back held itself, from the pins (500 ms).

## Next

- More room: the engine's renderer limits back up, E1M8.
