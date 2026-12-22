// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: contract between the FAP (loader, runs from RAM like any app)
 * and the engine image (installed into internal flash, runs in place).
 *
 * The engine never calls the firmware directly: it gets this table of
 * functions from the loader. Its own globals are reached through r9, so the
 * loader must call into it via fz_call_engine().
 */

#ifndef FZ_API_H
#define FZ_API_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "../platform/fz_menu.h"

#define FZ_API_VERSION 19

// Buttons, as a bit mask in fz_api_t.buttons()
enum {
    FZ_BTN_UP = 1 << 0,
    FZ_BTN_DOWN = 1 << 1,
    FZ_BTN_LEFT = 1 << 2,
    FZ_BTN_RIGHT = 1 << 3,
    FZ_BTN_OK = 1 << 4,
    FZ_BTN_BACK = 1 << 5,
};

typedef struct {
    uint32_t version;

    void* (*malloc)(size_t size);
    void (*free)(void* ptr);
    // the zone: separate pieces of memory reserved by the loader (see Z_Init)
    uint8_t zone_regions;
    void* zone_base[16];
    uint32_t zone_bytes[16];

    // WAD on the SD card; open returns its size, 0 if missing
    uint32_t (*wad_open)(void);
    void (*wad_read)(uint32_t pos, void* dest, uint16_t length);

    uint32_t (*ticks_ms)(void);
    void (*delay_ms)(uint32_t ms);

    // currently held buttons (FZ_BTN_*); bit 15 set = quit requested
    uint16_t (*buttons)(void);
    // buttons pressed since the last call (FZ_BTN_*), even if already released
    uint16_t (*buttons_pressed)(void);

    // The LCD gray frame (FZ_GRAY_FRAME_SIZE bytes, see platform/fz_dither.h):
    // 128x64 darkness levels 0..gray_period, 4 bits per pixel. The engine makes
    // it in a buffer of its own; this copies it to the loader's, which the
    // loader's display thread flashes onto the LCD.
    void (*frame_show)(const uint8_t* frame);
    uint8_t gray_period;
    const uint8_t* lum_to_level; // 64 entries from fz_build_lum_to_level()

    uint8_t
        start_map; // E1Mx; 0 = benchmark: play demo3 as fast as possible (-timedemo); FZ_START_MENU: the game's menu over its demo
    uint8_t start_skill; // 1 (I'm too young to die) .. 5 (Nightmare!)
    uint8_t
        start_slot; // 1..8: load that save slot instead (start_map, start_skill unused); 0 = none

    int (*vsnprintf)(char* str, size_t size, const char* format, va_list args);
    void (*log)(const char* message);
    // a sound: the DS* lump (DMX 8-bit PCM) at pos in the WAD; volume 0..120
    void (*sound)(uint32_t pos, uint16_t length, uint8_t volume);
    // a music track (musicenum_t: 1 = E1M1 ... 13 = INTROA), 0 = stop
    void (*music)(uint8_t song, uint8_t looping);
    // the save file (the game's slots and settings) on the SD card: length
    // bytes at offset; past its end a read gives zeros
    void (*save_read)(uint32_t offset, void* dest, uint16_t length);
    void (*save_write)(uint32_t offset, const void* src, uint16_t length);
    // the game's menu (or a question), drawn over the frame before it is shown
    // (fz_menu.h)
    void (*menu)(uint8_t* frame, const fz_menu_t* menu);
    // the loader's volumes, 0..15 (sound.c): at start, and set from the menu
    uint8_t volume_effects, volume_music;
    void (*set_volumes)(uint8_t effects, uint8_t music);
    // WAD pages in the internal flash (PG_SetPins): their numbers, ascending,
    // and their data; 0 = none
    const uint16_t* pin_pages;
    const uint8_t* pin_data;
    uint16_t pin_count;
} fz_api_t;

#define FZ_START_MENU 0xff

// fz_engine_main's results: 0 the player quit, 2 an error (in the log),
// 3 another API version, and this: Calibrate Screen picked in the menu
#define FZ_EXIT_CALIBRATE  4
// the RAM build (FZ_LITE): the level is finished (no next map there, I_LevelDone)
#define FZ_EXIT_LEVEL_DONE 5

#define FZ_QUIT_REQUESTED 0x8000

// Header in the first 64 bytes of the flash gap, written by tools/mkblob.py.
#define FZ_IMAGE_MAGIC    0x4d4f4f44 // "DOOM"
#define FZ_IMAGE_ADDRESS  0x080BD000
#define FZ_IMAGE_RAM_LINK 0x10000000 // placeholder RAM address the image is linked at

typedef struct {
    uint32_t magic;
    uint32_t api_version;
    uint32_t image_size; // bytes of flash used, header included
    uint32_t crc32; // of the image after this header
    uint32_t entry; // address of fz_engine_main (thumb bit set)
    uint32_t ram_load; // flash address of the initial .got + .data
    uint32_t ram_init; // bytes of .got + .data
    uint32_t ram_size; // bytes of .got + .data + .bss
    uint32_t got_offset; // r9 = RAM block + got_offset
    uint32_t relocs; // flash address of the relocation list
    uint32_t reloc_count; // words in the RAM block that hold RAM addresses
    uint32_t lum_offset; // from the image start: fz_lum, zeros in the file; the
    uint32_t lum_size; // loader writes the WAD's FZLUM there (not in crc32)
    uint32_t pin_list; // from the image start: uint16 each, FZ_PIN_LUMPS' index
    uint32_t pin_count; // << 14 | page in the lump (tools/pins.txt)
    uint32_t pins_offset; // where the loader writes them, past the image: the
        // page numbers in the WAD, ascending, then the pages
} fz_image_header_t;

#define FZ_PIN_LUMPS        {"FZSP", "FZTX", "FZSPR"} // (mkblob.py has the same)
#define FZ_PIN_BYTES        512
// the page numbers' room: whole flash words of 8 bytes
#define FZ_PIN_TABLE(count) (((count) * 2 + 7) & ~7U)

typedef char assertImageHeaderSize[sizeof(fz_image_header_t) == 64 ? 1 : -1];

// The engine image for the RAM build (fap_ram), written by tools/mkblob_ram.py:
// the loader reads it from the SD card into two heap blocks, code and RAM,
// and moves the addresses in them. The file: this header, the code segment
// (.text and .rodata), the RAM segment's initial part (.got and .data), then
// the relocation list, a word each: bit 31 the place's segment, bit 30 the
// segment the word points into (0 code, 1 RAM), bits 0-29 the place's offset
// in its segment. The words are read a few at a time: no list in RAM.
#define FZ_RAM_IMAGE_MAGIC     0x524d4f44 // "DOMR"
#define FZ_RAM_IMAGE_CODE_LINK 0x00100000 // where the code segment is linked
#define FZ_RAM_RELOC_IN_RAM    0x80000000u // the word is in the RAM segment
#define FZ_RAM_RELOC_TO_RAM    0x40000000u // it holds a RAM segment address
#define FZ_RAM_RELOC_OFFSET    0x3fffffffu

typedef struct {
    uint32_t magic;
    uint32_t api_version;
    uint32_t file_size; // the whole file, header included
    uint32_t crc32; // of the file after this header
    uint32_t entry; // fz_engine_main's offset in the code segment (thumb bit set)
    uint32_t code_size; // bytes of .text + .rodata
    uint32_t ram_init; // bytes of .got + .data in the file
    uint32_t ram_size; // bytes of .got + .data + .bss
    uint32_t got_offset; // r9 = RAM segment + got_offset
    uint32_t reloc_count; // words of the relocation list
    uint32_t reserved[6];
} fz_ram_image_header_t;

typedef char assertRamImageHeaderSize[sizeof(fz_ram_image_header_t) == 64 ? 1 : -1];

// Engine entry: runs the game until the player quits; returns 0 or an error.
typedef int (*fz_engine_main_t)(const fz_api_t* api);

#endif
