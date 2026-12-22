// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the Doom app. A small loader; the engine itself (Doom8088
 * port, ~100 KB) runs in place from the free internal flash gap, where this
 * app installs it once from engine.bin.
 *
 * Steps: check/install the engine image, open the WAD, give the engine its
 * RAM block (initial .got/.data, relocated to wherever malloc put it), then
 * call it with r9 pointing at its GOT and fz_api_t as its window to the
 * firmware. The screen shows gray levels by flashing subframes (gray_display),
 * tuned per device by the screen calibration.
 */

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <flipper_application/plugins/plugin_manager.h>
#include <loader/firmware_api/firmware_api.h>

#include "../../platform/fz_graymap.h"
#include "../fz_api.h"
#include "calibration.h"
#include "gray_display.h"
#include "sound.h"
#include "rawsd.h"
#include "fzwad.h"
#include "wadconv.h"
#include "ui.h" // (ui_logo_small_read)
#include "ui_res.h"
#include "menu_draw.h"
#include "setup_plugin.h"

#define TAG "Doom"

#if defined FZ_RAM_BUILD
// the RAM build (fap_ram): the engine image read into heap blocks each game
#define ENGINE_FILE APP_ASSETS_PATH("engine_ram.bin")
#endif
#define WAD_FILE FZWAD_PATH // made from the player's doom1.wad

// The engine's RAM block and zone are reserved early, right after the app's
// own small allocations. The zone is made of as many pieces of the heap as it
// takes (the largest free blocks first, see Z_Init in the engine), everything
// up to ZONE_MAX but HEAP_RESERVE. The simulator needs ~55 KB walking around
// E1M1/E1M8 (E1M4 ~81, E1M9 ~83, ~10% more when in pieces); short of that the
// engine stops with a Z_Malloc error instead of crashing the firmware.
#ifndef ZONE_MIN // (a build may set it, to try the engine with less)
#define ZONE_MIN (56 * 1024)
#endif
#define ZONE_MAX (128 * 1024)
#ifndef ZONE_PIECE_MIN
#define ZONE_PIECE_MIN (2 * 1024) // smaller free blocks are left to the firmware
#endif
#define ZONE_PIECES 16 // FZ_ZONE_MAX_REGIONS
#ifndef HEAP_RESERVE
#define HEAP_RESERVE (6 * 1024) // stays free for the firmware while the engine runs
#endif
#define RUN_LOG    EXT_PATH("apps_data/flipper_doom/last_run.txt")
// while this file exists, New Game runs Doom's demo3 as a benchmark (-timedemo)
#define BENCHMARK  EXT_PATH("apps_data/flipper_doom/benchmark")
// while this file exists, the WAD is read through the file API only (no
// sector reads, see rawsd.c)
#define RAWSD_OFF  EXT_PATH("apps_data/flipper_doom/rawsd_off")
#define SAVE_FILE  EXT_PATH("apps_data/flipper_doom/save.bin") // the game's save slots and settings
#define MAX_ALLOCS 8

int __wrap_vsnprintf(char* str, size_t size, const char* format, va_list args);

typedef struct {
    Gui* gui;
    GrayDisplay* display;
    GrayConfig gray;
    uint8_t lum_to_level[64];
    uint8_t* frame; // GRAY_FRAME_SIZE, the one on the screen
    uint16_t pin_count; // the WAD's pages in flash

    FuriMutex* text_mutex;
    char lines[4][32];

    FuriPubSub* input_events;
    FuriPubSubSubscription* input_sub;
    FuriMessageQueue* input; // for menus
    volatile uint16_t buttons;
    volatile uint16_t pressed; // since the engine last asked
    volatile bool quit;
    uint32_t engine_frames; // for the fps measurement
    uint32_t wad_reads;
    uint32_t wad_cycles; // time spent reading the WAD since the last heartbeat
    uint32_t beat_tick, beat_reads; // at the last heartbeat

    Storage* storage;
    File* wad;
    void* allocs[MAX_ALLOCS];

    uint8_t* engine_mem; // engine RAM block
    size_t engine_ram;
#if defined FZ_RAM_BUILD
    uint8_t* engine_code; // the RAM build: the engine's code segment
    fz_ram_image_header_t ram_hdr;
    bool bt_was_on; // turned off for the game
#endif
    void* zone_base[ZONE_PIECES];
    uint32_t zone_bytes[ZONE_PIECES];
    uint8_t zone_pieces;
    size_t zone_size; // all pieces
    char reserve_log[160];
    char engine_message[96]; // the last line the engine logged (its error, if it failed)
    Sound* sound;
    FuriMutex* wad_lock; // app->wad is shared with the sound thread
#if !defined FZ_RAM_BUILD
    fz_image_header_t hdr; // the engine in flash
#endif
} DoomApp;

static DoomApp* app; // the engine calls the api without a context

// Trace to the SD card, closed after every line so it survives a crash.
static void write_run_log(DoomApp* a, const char* text);

static void trace(const char* fmt, ...) {
    char line[96];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(line, sizeof(line) - 1, fmt, args);
    va_end(args);
    if(n < 0) return;
    if(n > (int)sizeof(line) - 2) n = sizeof(line) - 2;
    line[n++] = '\n';
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, RUN_LOG, FSAM_WRITE, FSOM_OPEN_APPEND)) storage_file_write(f, line, n);
    storage_file_free(f);
}

// ---- screen and buttons --------------------------------------------------

static void input_callback(const void* value, void* context) {
    const InputEvent* event = value;
    DoomApp* a = context;
    uint16_t bit = 0;
    switch(event->key) {
    case InputKeyUp:
        bit = FZ_BTN_UP;
        break;
    case InputKeyDown:
        bit = FZ_BTN_DOWN;
        break;
    case InputKeyLeft:
        bit = FZ_BTN_LEFT;
        break;
    case InputKeyRight:
        bit = FZ_BTN_RIGHT;
        break;
    case InputKeyOk:
        bit = FZ_BTN_OK;
        break;
    case InputKeyBack:
        bit = FZ_BTN_BACK;
        break;
    default:
        return;
    }
    if(event->type == InputTypePress) {
        a->buttons |= bit;
        a->pressed |= bit;
    }
    if(event->type == InputTypeRelease) a->buttons &= ~bit;
    if(event->type == InputTypeLong && bit == FZ_BTN_BACK) a->quit = true;
    furi_message_queue_put(a->input, event, 0);
}

static void text_overlay(Canvas* canvas, void* context) {
    DoomApp* a = context;
    furi_mutex_acquire(a->text_mutex, FuriWaitForever);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 12, a->lines[0]);
    canvas_set_font(canvas, FontSecondary);
    for(int i = 1; i < 4; i++)
        canvas_draw_str(canvas, 2, 12 + i * 14, a->lines[i]);
    furi_mutex_release(a->text_mutex);
}

static void show_text(DoomApp* a, const char* l0, const char* l1, const char* l2, const char* l3) {
    furi_mutex_acquire(a->text_mutex, FuriWaitForever);
    strlcpy(a->lines[0], l0 ? l0 : "", sizeof(a->lines[0]));
    strlcpy(a->lines[1], l1 ? l1 : "", sizeof(a->lines[1]));
    strlcpy(a->lines[2], l2 ? l2 : "", sizeof(a->lines[2]));
    strlcpy(a->lines[3], l3 ? l3 : "", sizeof(a->lines[3]));
    furi_mutex_release(a->text_mutex);
    memset(a->frame, 0, GRAY_FRAME_SIZE);
    gray_display_set_overlay(a->display, text_overlay, a);
}

static InputKey wait_key(DoomApp* a) {
    InputEvent e;
    while(true) {
        furi_check(furi_message_queue_get(a->input, &e, FuriWaitForever) == FuriStatusOk);
        if(e.type == InputTypeShort) return e.key;
    }
}

static void wait_back(DoomApp* a) {
    while(wait_key(a) != InputKeyBack) {
    }
}

// The engine's blocks did not fit: the heap is too full or in too many
// pieces after other apps, and a restart of the Flipper is what frees it.
// OK restarts, Back leaves the app (the numbers are in last_run.txt).
static void not_enough_memory(DoomApp* a) {
    show_text(a, "Not enough memory", "A restart frees it", "OK: restart Flipper", "Back: exit");
    for(;;) {
        const InputKey key = wait_key(a);
        if(key == InputKeyBack) return;
        if(key == InputKeyOk) {
            trace("not enough memory: restarting the Flipper");
            furi_hal_power_reset();
        }
    }
}

// ---- fz_api_t for the engine -------------------------------------------

static void* api_malloc(size_t size) {
    trace(
        "malloc %u: free %u, block %u",
        size,
        memmgr_get_free_heap(),
        memmgr_heap_get_max_free_block());
    if(size + 512 > memmgr_heap_get_max_free_block()) furi_crash("Doom: engine malloc too big");
    for(int i = 0; i < MAX_ALLOCS; i++)
        if(!app->allocs[i]) return app->allocs[i] = malloc(size);
    furi_crash("Doom: too many allocations");
}

static void api_free(void* ptr) {
    for(int i = 0; i < MAX_ALLOCS; i++)
        if(app->allocs[i] == ptr) app->allocs[i] = NULL;
    free(ptr);
}

static uint32_t api_wad_open(void) {
    return storage_file_size(app->wad);
}

// The SD card shares the SPI bus with the LCD: read in small pieces so a
// subframe never waits long for the bus (a late subframe makes the grays drift).
#define WAD_READ_CHUNK 512

static void api_wad_read(uint32_t pos, void* dest, uint16_t length) {
    const uint32_t t0 = DWT->CYCCNT;
    furi_mutex_acquire(app->wad_lock, FuriWaitForever);
    if(rawsd_read(pos, dest, length)) {
        app->wad_reads += (length + WAD_READ_CHUNK - 1) / WAD_READ_CHUNK;
        furi_mutex_release(app->wad_lock);
        app->wad_cycles += DWT->CYCCNT - t0;
        return;
    }
    storage_file_seek(app->wad, pos, true);
    uint8_t* d = dest;
    while(length) {
        uint16_t n = length < WAD_READ_CHUNK ? length : WAD_READ_CHUNK;
        if(storage_file_read(app->wad, d, n) != n) furi_crash("Doom: WAD read failed");
        d += n;
        length -= n;
        app->wad_reads++;
    }
    furi_mutex_release(app->wad_lock);
    app->wad_cycles += DWT->CYCCNT - t0;
}

static uint32_t api_ticks_ms(void) {
    return furi_get_tick() * 1000 / furi_kernel_get_tick_frequency();
}

static void api_delay_ms(uint32_t ms) {
    furi_delay_ms(ms);
}

static uint16_t api_buttons_pressed(void) {
    FURI_CRITICAL_ENTER();
    const uint16_t pressed = app->pressed;
    app->pressed = 0;
    FURI_CRITICAL_EXIT();
    return pressed;
}

// The buttons as the pins are now, read for every tic. The input service
// reports a change only after debouncing it in its own thread; read here, a
// release reaches the game at the very next tic. A tic is 28 ms, longer than
// a contact bounces, so no debouncing is needed. (The input events still bring
// the long Back that quits and the presses too short to fall on a tic.)
static uint16_t api_buttons(void) {
    uint16_t buttons = 0;
    for(size_t i = 0; i < input_pins_count; i++) {
        const InputPin* pin = &input_pins[i];
        if(furi_hal_gpio_read(pin->gpio) != pin->inverted) { // inverted: pressed reads low
            switch(pin->key) {
            case InputKeyUp:
                buttons |= FZ_BTN_UP;
                break;
            case InputKeyDown:
                buttons |= FZ_BTN_DOWN;
                break;
            case InputKeyLeft:
                buttons |= FZ_BTN_LEFT;
                break;
            case InputKeyRight:
                buttons |= FZ_BTN_RIGHT;
                break;
            case InputKeyOk:
                buttons |= FZ_BTN_OK;
                break;
            case InputKeyBack:
                buttons |= FZ_BTN_BACK;
                break;
            default:
                break;
            }
        }
    }
    // Back held 500 ms (the firmware's long press): told once a hold (the
    // engine leaves a game for the menu, or quits). Timed here, from the
    // pins, not by the input service's long press: that comes from a timer
    // thread of the firmware's, which a busy game can keep waiting.
    static uint32_t back_since;
    static bool back_told;
    bool quit = false;
#if defined FZ_RAM_BUILD
    // Back pressed twice within 400 ms: the screenshot mode on or off
    // (gray_display_toggle_still); the presses still reach the game.
    static uint32_t back_last_down;
#endif
    if(buttons & FZ_BTN_BACK) {
        const uint32_t now = furi_get_tick();
        if(!back_since) {
            back_since = now ? now : 1;
#if defined FZ_RAM_BUILD
            if(back_last_down && now - back_last_down < furi_ms_to_ticks(400)) {
                gray_display_toggle_still(app->display);
                back_last_down = 0;
            } else
                back_last_down = back_since;
#endif
        }
        if(!back_told && now - back_since >= furi_ms_to_ticks(500)) quit = back_told = true;
    } else
        back_since = 0, back_told = false;
    app->quit = false; // (the input service's long press, for the loader's screens)
    return buttons | (quit ? FZ_QUIT_REQUESTED : 0);
}

#if !defined FZ_RAM_BUILD
// The game's main menu's logo: read when it shows, freed a second after it
// went (the game started)
static uint8_t* menu_logo;
static uint32_t menu_logo_frame;
#endif

// The whole frame at once: the display thread, which may take it at any
// moment, waits the ~50 us, so a subframe is never half of one frame, half of
// the next. (Two frames in turn cost the page cache 4 KB.)
static void api_frame_show(const uint8_t* frame) {
    uint32_t* to = (uint32_t*)app->frame;
    const uint32_t* from = (const uint32_t*)frame;
    const int32_t lock = furi_kernel_lock();
    for(uint32_t n = GRAY_FRAME_SIZE / 16; n; n--, to += 4, from += 4) {
        const uint32_t a = from[0], b = from[1], c = from[2], d = from[3];
        to[0] = a, to[1] = b, to[2] = c, to[3] = d;
    }
    furi_kernel_restore_lock(lock);
    app->engine_frames++;
#if !defined FZ_RAM_BUILD
    if(menu_logo && app->engine_frames - menu_logo_frame > 35) {
        free(menu_logo);
        menu_logo = NULL;
    }
#endif
    // heartbeat: if the game ever hangs, the last line shows where it was
    // (every 100 frames: each line costs an SD write)
    if(app->engine_frames % 100 == 0) {
        const uint32_t now = furi_get_tick(),
                       ms = (now - app->beat_tick) * 1000 / furi_kernel_get_tick_frequency();
        trace(
            "frame %lu: %lu.%lu fps, SD %lu ms/frame, %lu reads/frame, stack free %lu, heap free %u",
            app->engine_frames,
            ms ? 100000 / ms : 0,
            ms ? 1000000 / ms % 10 : 0,
            app->wad_cycles / furi_hal_cortex_instructions_per_microsecond() / 100 / 1000,
            (app->wad_reads - app->beat_reads) / 100,
            furi_thread_get_stack_space(furi_thread_get_current_id()),
            memmgr_get_free_heap());
        app->wad_cycles = 0;
        app->beat_tick = now;
        app->beat_reads = app->wad_reads;
    }
}

static void api_sound(uint32_t pos, uint16_t length, uint8_t volume) {
    sound_play(app->sound, pos, length, volume);
}

static void api_music(uint8_t song, uint8_t looping) {
    sound_music(app->sound, song, looping);
}

#if defined FZ_RAM_BUILD
// no menu, and no room for the game's messages (their font)
static void api_menu(uint8_t* frame, const fz_menu_t* menu) {
    UNUSED(frame);
    UNUSED(menu);
}

// nor saves (reads as an empty file) or the menu's volumes
static void api_save_read(uint32_t offset, void* dest, uint16_t length) {
    UNUSED(offset);
    memset(dest, 0, length);
}

static void api_save_write(uint32_t offset, const void* src, uint16_t length) {
    UNUSED(offset);
    UNUSED(src);
    UNUSED(length);
}

static void api_set_volumes(uint8_t effects, uint8_t music) {
    UNUSED(effects);
    UNUSED(music);
}
#else
static void api_menu(uint8_t* frame, const fz_menu_t* menu) {
    if(menu->logo && !menu_logo) {
        menu_logo = malloc(MENU_LOGO_BYTES);
        if(!ui_logo_small_read(app->storage, menu_logo)) memset(menu_logo, 0, MENU_LOGO_BYTES);
    }
    if(menu->logo) menu_logo_frame = app->engine_frames;
    menu_draw(frame, app->gray.period, menu, menu->logo ? menu_logo : NULL);
}
static fz_api_t* engine_api; // the engine's window, for what changes while it runs

static void api_set_volumes(uint8_t effects, uint8_t music) {
    // (the menu reads the volumes back from here to step them)
    engine_api->volume_effects = effects;
    engine_api->volume_music = music;
    const SoundConfig config = {.effects = effects, .music = music};
    sound_set_config(app->sound, config);
    sound_config_save(app->storage, config);
}

// The save file, opened for each access (saving and loading are rare): a
// read past its end gives zeros, a write past it fills the gap with zeros.
static void api_save_read(uint32_t offset, void* dest, uint16_t length) {
    memset(dest, 0, length);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, SAVE_FILE, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_seek(f, offset, true))
        storage_file_read(f, dest, length);
    storage_file_close(f);
    storage_file_free(f);
}

static void api_save_write(uint32_t offset, const void* src, uint16_t length) {
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, SAVE_FILE, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS)) {
        static const uint8_t zeros[16];
        uint64_t size = storage_file_size(f);
        storage_file_seek(f, size, true);
        while(size < offset) {
            const uint16_t n = offset - size < sizeof(zeros) ? offset - size : sizeof(zeros);
            storage_file_write(f, zeros, n);
            size += n;
        }
        if(storage_file_seek(f, offset, true) && storage_file_write(f, src, length) != length)
            trace("save file: write failed");
    } else
        trace("save file: cannot open");
    storage_file_close(f);
    storage_file_free(f);
}
#endif

static void api_log(const char* message) {
    FURI_LOG_I("DoomEngine", "%s", message);
    strlcpy(app->engine_message, message, sizeof(app->engine_message));
    trace(
        "%s | free %u, block %u",
        message,
        memmgr_get_free_heap(),
        memmgr_heap_get_max_free_block());
}

// ---- running the engine -------------------------------------------------

// Call fz_engine_main(api) with r9 = the engine's GOT; r9 is saved around it.
__attribute__((naked, noinline)) static int
    call_engine(const fz_api_t* api, uint32_t entry, void* got) {
    UNUSED(api);
    UNUSED(entry);
    UNUSED(got);
    __asm volatile("push {r4, r9, lr}\n"
                   "sub sp, #4\n" // keep the stack 8-byte aligned
                   "mov r9, r2\n"
                   "blx r1\n"
                   "add sp, #4\n"
                   "pop {r4, r9, pc}\n");
}

#if defined FZ_RAM_BUILD
// The RAM build's engine image (fz_ram_image_header_t): its header, if the
// file is there and is for this app.
static bool ram_image_header(Storage* storage, fz_ram_image_header_t* hdr) {
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, ENGINE_FILE, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(f, hdr, sizeof(*hdr)) == sizeof(*hdr) &&
              hdr->magic == FZ_RAM_IMAGE_MAGIC && hdr->api_version == FZ_API_VERSION &&
              storage_file_size(f) == hdr->file_size &&
              hdr->file_size ==
                  sizeof(*hdr) + hdr->code_size + hdr->ram_init + 4 * hdr->reloc_count &&
              hdr->ram_init <= hdr->ram_size && hdr->got_offset < hdr->ram_size &&
              (hdr->entry & ~1U) < hdr->code_size;
    storage_file_free(f);
    return ok;
}

// Read the image into the code and RAM blocks (zeroed .bss) and move the
// addresses in them to where the blocks are, the relocation list a few words
// at a time. Each game: .data and .bss start over, and the words are moved
// from the file's link addresses, never twice.
static bool ram_image_load(DoomApp* a) {
    const fz_ram_image_header_t* hdr = &a->ram_hdr;
    File* f = storage_file_alloc(a->storage);
    bool ok = storage_file_open(f, ENGINE_FILE, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_seek(f, sizeof(*hdr), true) &&
              storage_file_read(f, a->engine_code, hdr->code_size) == hdr->code_size &&
              storage_file_read(f, a->engine_mem, hdr->ram_init) == hdr->ram_init;
    if(ok) {
        memset(a->engine_mem + hdr->ram_init, 0, hdr->ram_size - hdr->ram_init);
        const uint32_t code_delta = (uint32_t)a->engine_code - FZ_RAM_IMAGE_CODE_LINK;
        const uint32_t ram_delta = (uint32_t)a->engine_mem - FZ_IMAGE_RAM_LINK;
        uint32_t words[64];
        for(uint32_t done = 0; ok && done < hdr->reloc_count;) {
            uint32_t n = hdr->reloc_count - done;
            if(n > COUNT_OF(words)) n = COUNT_OF(words);
            if(storage_file_read(f, words, 4 * n) != 4 * n) {
                ok = false;
                break;
            }
            for(uint32_t i = 0; i < n; i++) {
                const uint32_t r = words[i], at = r & FZ_RAM_RELOC_OFFSET;
                const bool in_ram = r & FZ_RAM_RELOC_IN_RAM;
                if(at + 4 > (in_ram ? hdr->ram_init : hdr->code_size)) {
                    ok = false;
                    break;
                }
                uint8_t* place = (in_ram ? a->engine_mem : a->engine_code) + at;
                uint32_t w;
                memcpy(&w, place, 4);
                w += (r & FZ_RAM_RELOC_TO_RAM) ? ram_delta : code_delta;
                memcpy(place, &w, 4);
            }
            done += n;
        }
    }
    storage_file_free(f);
    // the code was written as data: let the core fetch it fresh
    __DSB();
    __ISB();
    return ok;
}
#endif // FZ_RAM_BUILD

// the log starts over when the app starts; later games from the menu append
static void write_run_log(DoomApp* a, const char* text) {
    static bool started;
    storage_simply_mkdir(a->storage, EXT_PATH("apps_data/flipper_doom"));
    File* f = storage_file_alloc(a->storage);
    if(storage_file_open(f, RUN_LOG, FSAM_WRITE, started ? FSOM_OPEN_APPEND : FSOM_CREATE_ALWAYS)) {
        if(started) storage_file_write(f, "---- next game\n", 15);
        storage_file_write(f, text, strlen(text));
    }
    started = true;
    storage_file_free(f);
}

static int run_engine(DoomApp* a, uint8_t map, uint8_t skill, uint8_t slot) {
    write_run_log(a, a->reserve_log);
#if defined FZ_RAM_BUILD
    // the engine image into its blocks, from the SD card, each game
    if(!a->engine_code || !a->engine_mem || (!a->zone_pieces && ZONE_MIN)) {
        not_enough_memory(a);
        return 0;
    }
    const uint32_t load_start = furi_get_tick();
    if(!ram_image_load(a)) {
        show_text(a, "Doom", "engine_ram.bin is damaged", "Reinstall the app", "Back: exit");
        wait_back(a);
        return 0;
    }
    uint8_t* ram = a->engine_mem;
    trace(
        "engine image: code at %p (%lu B), RAM %lu B, %lu relocations, %lu ms",
        a->engine_code,
        a->ram_hdr.code_size,
        a->ram_hdr.ram_size,
        a->ram_hdr.reloc_count,
        furi_get_tick() - load_start);
#else
    const fz_image_header_t* hdr = &a->hdr;
    if(!a->engine_mem || ((hdr->ram_size + 15) & ~15U) != a->engine_ram) {
        not_enough_memory(a);
        return 0;
    }

    // RAM block: initial .got/.data from flash, zeroed .bss, RAM addresses moved
    uint8_t* ram = a->engine_mem;
    memcpy(ram, (const void*)hdr->ram_load, hdr->ram_init);
    memset(ram + hdr->ram_init, 0, hdr->ram_size - hdr->ram_init);
    const uint32_t delta = (uint32_t)ram - FZ_IMAGE_RAM_LINK;
    const uint32_t* relocs = (const uint32_t*)hdr->relocs;
    for(uint32_t i = 0; i < hdr->reloc_count; i++)
        *(uint32_t*)(ram + relocs[i]) += delta;
#endif
    trace(
        "engine RAM at %p, zone %u, heap free %u, block %u",
        ram,
        a->zone_size,
        memmgr_get_free_heap(),
        memmgr_heap_get_max_free_block());

    static fz_api_t api;
#if !defined FZ_RAM_BUILD
    engine_api = &api;
#endif
    api.version = FZ_API_VERSION;
    api.malloc = api_malloc;
    api.free = api_free;
    api.zone_regions = a->zone_pieces;
    for(int i = 0; i < a->zone_pieces; i++) {
        api.zone_base[i] = a->zone_base[i];
        api.zone_bytes[i] = a->zone_bytes[i];
    }
    api.wad_open = api_wad_open;
    api.wad_read = api_wad_read;
    api.ticks_ms = api_ticks_ms;
    api.delay_ms = api_delay_ms;
    api.buttons = api_buttons;
    api.buttons_pressed = api_buttons_pressed;
    api.frame_show = api_frame_show;
#if !defined FZ_RAM_BUILD
    api.pin_pages = (const uint16_t*)(FZ_IMAGE_ADDRESS + hdr->pins_offset);
    api.pin_data =
        (const uint8_t*)(FZ_IMAGE_ADDRESS + hdr->pins_offset + FZ_PIN_TABLE(hdr->pin_count));
    api.pin_count = a->pin_count;
#endif
    api.gray_period = a->gray.period;
    api.lum_to_level = a->lum_to_level;
    api.start_map = map;
    api.start_skill = skill;
    api.start_slot = slot;
    api.vsnprintf = __wrap_vsnprintf;
    api.log = api_log;
    api.sound = api_sound;
    api.music = api_music;
    api.save_read = api_save_read;
    api.save_write = api_save_write;
    api.menu = api_menu;
    api.set_volumes = api_set_volumes;
    const SoundConfig volumes = sound_config(a->sound);
    api.volume_effects = volumes.effects;
    api.volume_music = volumes.music;

    gray_display_set_overlay(a->display, NULL, NULL);
    // the splash stays on until the engine draws its first frame
    a->quit = false;
    a->pressed = 0; // what was pressed in the menu

    a->engine_frames = 0;
    a->wad_reads = 0;
    a->wad_cycles = 0;
    a->beat_reads = 0;
    a->beat_tick = furi_get_tick();
    gray_display_lateness_reset(a->display);
    const uint32_t started = furi_get_tick();
#if defined FZ_RAM_BUILD
    int result = call_engine(
        &api, (uint32_t)a->engine_code + a->ram_hdr.entry, ram + a->ram_hdr.got_offset);
#else
    int result = call_engine(&api, hdr->entry, ram + hdr->got_offset);
#endif
#if !defined FZ_RAM_BUILD
    free(menu_logo);
    menu_logo = NULL;
#endif

    uint32_t build_us, commit_us, spin_us, late_max_us, late_count,
        seconds = (furi_get_tick() - started) / furi_kernel_get_tick_frequency();
    gray_display_costs(a->display, &build_us, &commit_us, &spin_us);
    gray_display_lateness(a->display, &late_max_us, &late_count);
    trace(
        "played %lus: Doom %lu.%lu fps; subframes %u/s at %lu us build + %lu us LCD + %lu us spin",
        seconds,
        seconds ? a->engine_frames / seconds : 0,
        seconds ? a->engine_frames * 10 / seconds % 10 : 0,
        gray_display_actual_rate(a->display),
        build_us,
        commit_us,
        spin_us);
    trace(
        "late subframes: %lu too late, worst %lu us; WAD reads %lu",
        late_count,
        late_max_us,
        a->wad_reads);

    trace(
        "engine returned %d, stack never used %lu B",
        result,
        furi_thread_get_stack_space(furi_thread_get_current_id()));
    for(int i = 0; i < MAX_ALLOCS; i++)
        if(a->allocs[i]) {
            free(a->allocs[i]);
            a->allocs[i] = NULL;
        }
    furi_message_queue_reset(a->input);
    a->buttons = 0;
    return result;
}

static void release_engine_memory(DoomApp* a) {
    for(int i = 0; i < a->zone_pieces; i++)
        free(a->zone_base[i]);
    a->zone_pieces = 0;
    a->zone_size = 0;
    free(a->engine_mem);
    a->engine_mem = NULL;
#if defined FZ_RAM_BUILD
    free(a->engine_code);
    a->engine_code = NULL;
#endif
}

// Reserve the engine's RAM block and the zone pieces before the firmware
// gets to fragment the heap further.
static void reserve_engine_memory(DoomApp* a) {
    const size_t free_heap = memmgr_get_free_heap(), block = memmgr_heap_get_max_free_block();
#if defined FZ_RAM_BUILD
    // the code segment first, into the largest block; then the RAM segment
    if(!ram_image_header(a->storage, &a->ram_hdr)) {
        memset(&a->ram_hdr, 0, sizeof(a->ram_hdr)); // (doom_app says the image is missing)
        snprintf(
            a->reserve_log,
            sizeof(a->reserve_log),
            "engine_ram.bin missing or for another version");
        return;
    }
    const size_t code = (a->ram_hdr.code_size + 15) & ~15U,
                 ram = (a->ram_hdr.ram_size + 15) & ~15U;
    int len = snprintf(
        a->reserve_log,
        sizeof(a->reserve_log),
        "free %u, block %u: code %u, RAM %u, zone",
        free_heap,
        block,
        code,
        ram);
    if(code + 64 > block || code + ram + HEAP_RESERVE > free_heap) return;
    a->engine_code = malloc(code);
    if(ram + 64 > memmgr_heap_get_max_free_block()) {
        free(a->engine_code);
        a->engine_code = NULL;
        return;
    }
#else
    const size_t ram = (a->hdr.ram_size + 15) & ~15U;
    int len = snprintf(
        a->reserve_log,
        sizeof(a->reserve_log),
        "free %u, block %u: RAM %u, zone",
        free_heap,
        block,
        ram);
    if(ram + 64 > block || ram + HEAP_RESERVE > free_heap) return;
#endif
    a->engine_mem = ram ? malloc(ram) : NULL;
    a->engine_ram = ram;

    // the largest free blocks, one after another (the firmware's malloc never
    // fails, it crashes: every request must fit)
    while(a->zone_pieces < ZONE_PIECES && a->zone_size < ZONE_MAX) {
        const size_t heap = memmgr_get_free_heap(), largest = memmgr_heap_get_max_free_block();
        if(heap < HEAP_RESERVE + ZONE_PIECE_MIN || largest < 64) break;
        size_t take = largest - 32; // the heap's block header
        if(take > heap - HEAP_RESERVE) take = heap - HEAP_RESERVE;
        if(take > ZONE_MAX - a->zone_size) take = ZONE_MAX - a->zone_size;
        take &= ~15U;
        if(take < ZONE_PIECE_MIN) break;
        a->zone_base[a->zone_pieces] = malloc(take);
        a->zone_bytes[a->zone_pieces++] = take;
        a->zone_size += take;
        if(len < (int)sizeof(a->reserve_log))
            len += snprintf(a->reserve_log + len, sizeof(a->reserve_log) - len, " %u", take);
    }
    if(len < (int)sizeof(a->reserve_log))
        snprintf(a->reserve_log + len, sizeof(a->reserve_log) - len, " = %u", a->zone_size);
#if ZONE_MIN > 0
    if(a->zone_size < ZONE_MIN) release_engine_memory(a);
#endif
}

// The setup plugin (setup_plugin.h): what comes before the game (first), the
// calibration alone, or the RAM version's end screen; the splash left up.
// Only while the engine's memory is not reserved. False: no game.
typedef enum {
    SetupFirst,
    SetupCalibrate,
    SetupLevelDone,
} SetupJob;

static bool run_setup(DoomApp* a, SetupJob job, const char* splash) {
    bool ok = false;
    PluginManager* plugins =
        plugin_manager_alloc(SETUP_PLUGIN_APPID, SETUP_PLUGIN_API, firmware_api_interface);
    const PluginManagerError loaded = plugin_manager_load_single(plugins, SETUP_PLUGIN_PATH);
    if(loaded == PluginManagerErrorNone) {
        Setup* s = malloc(sizeof(Setup));
        *s = (Setup){
            .set_config = gray_display_set_config,
            .set_overlay = gray_display_set_overlay,
            .set_stripe = gray_display_set_stripe,
            .shift = gray_display_shift,
            .restart = gray_display_restart,
            .trace = trace,
            .storage = a->storage,
            .display = a->display,
            .frame = a->frame,
            .input = a->input,
            .splash = splash,
            .first = job == SetupFirst,
            .calibrate = job == SetupCalibrate,
            .level_done = job == SetupLevelDone,
            .raw_reads = !storage_file_exists(a->storage, RAWSD_OFF),
            .gray = a->gray,
        };
        const SetupPluginApi* api = plugin_manager_get_ep(plugins, 0);
        furi_message_queue_reset(a->input);
        ok = api->run(s);
        a->gray = s->gray;
        memcpy(a->lum_to_level, s->lum_to_level, sizeof(a->lum_to_level));
#if defined FZ_RAM_BUILD
        if(s->bt_was_on) a->bt_was_on = true;
#endif
        if(ok && job == SetupFirst) {
#if !defined FZ_RAM_BUILD
            a->hdr = s->hdr;
            a->pin_count = s->pin_count;
#endif
            rawsd_use(&s->raw);
        }
        free(s);
    }
    plugin_manager_free(plugins);
    if(loaded != PluginManagerErrorNone) {
        trace("setup plugin not loaded (%d)", loaded);
        show_text(a, "Doom", "The setup did not load", "Reinstall the app", "Back: exit");
        wait_back(a);
    }
    return ok;
}

// the heap at each step of the start, in the firmware's log: what the app's
// parts take before the engine's blocks are reserved
#if defined FZ_RAM_BUILD
#define LOG_HEAP(step)
#else
#define LOG_HEAP(step)                \
    FURI_LOG_I(                       \
        TAG,                          \
        "heap %s: free %u, block %u", \
        step,                         \
        memmgr_get_free_heap(),       \
        memmgr_heap_get_max_free_block())
#endif

int32_t doom_app(void* p) {
    UNUSED(p);
    LOG_HEAP("at start");
    app = malloc(sizeof(DoomApp));
    memset(app, 0, sizeof(DoomApp));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->text_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input = furi_message_queue_alloc(16, sizeof(InputEvent));
    app->input_events = furi_record_open(RECORD_INPUT_EVENTS);
    app->input_sub = furi_pubsub_subscribe(app->input_events, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);

    // FZDOOM.WAD from the player's doom1.wad, the first time: before the
    // gray screen and the sound take their memory
    if(!wadconv_ensure(app->storage, app->gui)) {
        furi_record_close(RECORD_STORAGE);
        furi_record_close(RECORD_GUI);
        furi_pubsub_unsubscribe(app->input_events, app->input_sub);
        furi_record_close(RECORD_INPUT_EVENTS);
        furi_message_queue_free(app->input);
        furi_mutex_free(app->text_mutex);
        free(app);
        return 0;
    }

    LOG_HEAP("after the WAD check");
    app->frame = malloc(GRAY_FRAME_SIZE); // after the conversion, which needs the memory
    memset(app->frame, 0, GRAY_FRAME_SIZE);
    app->gray = GRAY_CONFIG_DEFAULT;
    app->display = gray_display_start(app->gui, app->frame, app->gray);
    LOG_HEAP("after the display");
    // before the lasting allocations, so that what it took is one block again
    write_run_log(app, "");
    bool benchmark = storage_file_exists(app->storage, BENCHMARK);
    const bool ready = run_setup(app, SetupFirst, benchmark ? "BENCHMARK" : "LOADING...");
    LOG_HEAP("after the setup");
    app->wad_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app->sound = sound_start(app->storage, sound_config_load(app->storage));
    LOG_HEAP("after the sound");
#if !defined FZ_RAM_BUILD
    ui_res_load(app->storage, FZWAD_PATH); // the menu's font, if FZDOOM.WAD has it
#endif
    if(ready) reserve_engine_memory(app); // after the small allocations, before anything else
#if defined FZ_RAM_BUILD
    // the RAM build: the sound player's thread and buffers (~2.5 KB) only
    // when the engine's blocks and the least zone fit beside them; else the
    // game without sound (a cable in, an app before)
    if(ready && !app->engine_code && app->ram_hdr.magic == FZ_RAM_IMAGE_MAGIC &&
       sound_config(app->sound).effects) {
        sound_stop(app->sound);
        app->sound = sound_start(app->storage, (SoundConfig){.effects = 0, .music = 0});
        reserve_engine_memory(app);
        strlcat(app->reserve_log, "; no sound, no room", sizeof(app->reserve_log));
    }
#endif
    LOG_HEAP("after the reserve");

#if defined FZ_RAM_BUILD
    if(!ready) {
    } else if(app->ram_hdr.magic != FZ_RAM_IMAGE_MAGIC) {
        show_text(
            app, "Doom", "engine_ram.bin is missing", "or for another version", "Back: exit");
        wait_back(app);
    } else {
#else
    if(ready) {
#endif
        app->wad = storage_file_alloc(app->storage);
        if(!storage_file_open(app->wad, WAD_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
            show_text(app, "Doom", "FZDOOM.WAD is missing", "", "Back: exit");
            wait_back(app);
        } else {
            sound_set_wad(app->sound, app->wad, app->wad_lock);
#if !defined FZ_RAM_BUILD
            ui_res_use_file(app->wad, app->wad_lock);
#endif
            trace("WAD open");
            // The game's own menu over its demo (the engine's title loop):
            // it starts games, loads them, and leaves to calibrate the
            // screen or to quit. A benchmark first if one is asked for.
            int errors = 0;
            for(;;) {
#if defined FZ_RAM_BUILD
                // the RAM build's engine has no menu (FZ_LITE): E1M1 at once
                const int result = run_engine(app, benchmark ? 0 : 1, 3, 0);
#else
                const int result = run_engine(app, benchmark ? 0 : FZ_START_MENU, 3, 0);
#endif
                const char* fps = strstr(app->engine_message, "= ");
                if(benchmark && strncmp(app->engine_message, "Timed ", 6) == 0 && fps) {
                    // "Timed 2134 gametics in 1234 realtics = 60.512 frames per second"
                    char line[32];
                    snprintf(
                        line, sizeof(line), "demo3: %.*s fps", (int)strcspn(fps + 2, " "), fps + 2);
                    show_text(app, "Benchmark", line, "details: last_run.txt", "Back: menu");
                    wait_back(app);
                    show_text(app, "Doom", "LOADING...", "", "");
#if !defined FZ_RAM_BUILD
                } else if(result == FZ_EXIT_CALIBRATE) {
                    // the plugin where the engine's memory was; the WAD
                    // closed, for the plugin to read its pictures
                    ui_res_use_file(NULL, NULL);
                    sound_set_wad(app->sound, NULL, NULL);
                    storage_file_close(app->wad);
                    release_engine_memory(app);
                    const bool tuned = run_setup(app, SetupCalibrate, "LOADING...");
                    reserve_engine_memory(app);
                    if(!tuned ||
                       !storage_file_open(app->wad, WAD_FILE, FSAM_READ, FSOM_OPEN_EXISTING))
                        break;
                    sound_set_wad(app->sound, app->wad, app->wad_lock);
                    ui_res_use_file(app->wad, app->wad_lock);
#endif
#if defined FZ_RAM_BUILD
                } else if(result == FZ_EXIT_LEVEL_DONE) {
                    sound_set_wad(app->sound, NULL, NULL);
                    storage_file_close(app->wad);
                    release_engine_memory(app);
                    run_setup(app, SetupLevelDone, NULL);
                    break;
#endif
                } else if(result == 0 && !benchmark) {
                    break; // the player quit
                } else if(result) {
                    // the engine's message, e.g. "E1M2: not enough memory (...)",
                    // on two lines; the details are in last_run.txt. Twice in a
                    // row: out of the app (the menu's demo itself fails)
                    char line1[32], line2[32];
                    const char* m = app->engine_message;
                    const char* cut = strchr(m, '(');
                    size_t first = cut ? (size_t)(cut - m) : strlen(m);
                    if(first >= sizeof(line1)) first = sizeof(line1) - 1;
                    memcpy(line1, m, first);
                    line1[first] = 0;
                    snprintf(line2, sizeof(line2), "error %d, see last_run.txt", result);
                    show_text(
                        app, "Doom", line1, line2, ++errors < 2 ? "Back: menu" : "Back: exit");
                    wait_back(app);
                    if(errors >= 2) break;
                    show_text(app, "Doom", "LOADING...", "", "");
                    benchmark = false;
                    continue;
                }
                benchmark = false;
                errors = 0;
            }
        }
        rawsd_use(NULL);
#if !defined FZ_RAM_BUILD
        ui_res_use_file(NULL, NULL);
#endif
        sound_set_wad(app->sound, NULL, NULL);
        storage_file_free(app->wad);
    }

    sound_stop(app->sound);
    gray_display_stop(app->display);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    furi_pubsub_unsubscribe(app->input_events, app->input_sub);
    furi_record_close(RECORD_INPUT_EVENTS);
    furi_message_queue_free(app->input);
    furi_mutex_free(app->text_mutex);
    furi_mutex_free(app->wad_lock);
    free(app->frame);
    release_engine_memory(app);
#if defined FZ_RAM_BUILD
    if(app->bt_was_on) furi_hal_bt_start_advertising();
#endif
    free(app);
    return 0;
}
