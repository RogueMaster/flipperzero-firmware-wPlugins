// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: FZDOOM.WAD made on the Flipper from the player's own
 * doom1.wad (the converter plugin, conv_plugin.h), the first time the app
 * starts and again when the converter changes (the FZVER lump). It runs
 * before the gray screen starts, on the firmware's own screen, while the app
 * holds little memory: the plugin's code and the converter's buffers are
 * freed when it is done.
 */
// WADCONV_IN_PLUGIN: this file built into the RAM build's converter plugin
// (wadconv_plugin.c), screen and converter together, so the app holds none of
// it while the game runs; the converter is called directly then.
#include "wadconv.h"

#include <furi.h>
#include <gui/elements.h>
#include <gui/gui.h>
#if !defined WADCONV_IN_PLUGIN
#include <flipper_application/plugins/plugin_manager.h>
#include <loader/firmware_api/firmware_api.h>
#endif

#include "conv_plugin.h"
#include "fzwad.h"

#define DIR      EXT_PATH("apps_data/flipper_doom")
#define TMP_PATH EXT_PATH("apps_data/flipper_doom/FZDOOM.TMP")
#define DIR_PATH EXT_PATH("apps_data/flipper_doom/FZDOOM.DIR") // the converter's scratch
#define LOG_PATH EXT_PATH("apps_data/flipper_doom/convert.txt")

// the IWADs it takes, in this order (FAT names are not case sensitive)
static const char* const sources[] = {
    EXT_PATH("apps_data/flipper_doom/doom1.wad"),
    EXT_PATH("apps_data/flipper_doom/doom.wad"),
};

typedef struct {
    FuriMutex* mutex;
    const char* lines[3];
    int percent; // < 0: no bar
    FuriMessageQueue* keys;
} Screen;

static void draw(Canvas* canvas, void* context) {
    Screen* s = context;
    furi_mutex_acquire(s->mutex, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, "DOOM");
    canvas_set_font(canvas, FontSecondary);
    for(int i = 0; i < 3; i++)
        if(s->lines[i])
            canvas_draw_str_aligned(canvas, 64, 18 + 11 * i, AlignCenter, AlignTop, s->lines[i]);
    if(s->percent >= 0) elements_progress_bar(canvas, 8, 52, 112, s->percent / 100.0f);
    furi_mutex_release(s->mutex);
}

static void input(InputEvent* event, void* context) {
    Screen* s = context;
    if(event->type == InputTypeShort) furi_message_queue_put(s->keys, &event->key, 0);
}

static void
    show(Screen* s, ViewPort* vp, const char* l0, const char* l1, const char* l2, int percent) {
    furi_mutex_acquire(s->mutex, FuriWaitForever);
    s->lines[0] = l0, s->lines[1] = l1, s->lines[2] = l2;
    s->percent = percent;
    furi_mutex_release(s->mutex);
    view_port_update(vp);
}

static void wait_back(Screen* s) {
    InputKey key;
    while(furi_message_queue_get(s->keys, &key, FuriWaitForever) == FuriStatusOk &&
          key != InputKeyBack) {
    }
}

// --- the converter's input and output

static void log_line(Storage* storage, const char* text);

typedef struct {
    Storage* storage;
    File* in;
    File* out;
    File* dir;
    uint32_t out_size; // bytes written so far (the end of the file)
    Screen* screen;
    ViewPort* vp;
    uint8_t shown;
} Io;

static bool io_read(void* ctx, uint32_t pos, void* buf, uint32_t len) {
    Io* io = ctx;
    return storage_file_seek(io->in, pos, true) && storage_file_read(io->in, buf, len) == len;
}

// the converter leaves room for tables it writes later: a gap past the end
// is filled with zeros first
static bool io_write(void* ctx, uint32_t pos, const void* buf, uint32_t len) {
    Io* io = ctx;
    static const uint8_t zeros[256];
    if(pos > io->out_size) {
        if(!storage_file_seek(io->out, io->out_size, true)) return false;
        while(io->out_size < pos) {
            const uint32_t n = pos - io->out_size < sizeof(zeros) ? pos - io->out_size :
                                                                    sizeof(zeros);
            if(storage_file_write(io->out, zeros, n) != n) return false;
            io->out_size += n;
        }
    }
    if(!storage_file_seek(io->out, pos, true) || storage_file_write(io->out, buf, len) != len)
        return false;
    if(pos + len > io->out_size) io->out_size = pos + len;
    return true;
}

static bool io_dir_write(void* ctx, uint32_t pos, const void* buf, uint32_t len) {
    Io* io = ctx;
    return storage_file_seek(io->dir, pos, true) && storage_file_write(io->dir, buf, len) == len;
}

static bool io_dir_read(void* ctx, uint32_t pos, void* buf, uint32_t len) {
    Io* io = ctx;
    return storage_file_seek(io->dir, pos, true) && storage_file_read(io->dir, buf, len) == len;
}

static void io_progress(void* ctx, uint8_t percent) {
    Io* io = ctx;
    if(percent == io->shown) return;
    io->shown = percent;
    char text[16];
    snprintf(text, sizeof(text), "%u%%", percent);
    log_line(io->storage, text);
    show(
        io->screen, io->vp, "Making FZDOOM.WAD", "from your doom1.wad,", "about a minute", percent);
}

// a line of convert.txt, the file closed after it so that a crash keeps it;
// with the heap free now and at its lowest
static void log_line(Storage* storage, const char* text) {
    char line[224];
    snprintf(
        line,
        sizeof(line),
        "%s | free %u, block %u, lowest %u\n",
        text,
        memmgr_get_free_heap(),
        memmgr_heap_get_max_free_block(),
        memmgr_get_minimum_free_heap());
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND))
        storage_file_write(f, line, strlen(line));
    storage_file_free(f);
}

// FZDOOM.WAD from doom1.wad (or doom.wad), with a screen of its own; false
// if it could not be made (the reason shown)
bool wadconv_make(Storage* storage, Gui* gui) {
    Screen s = {
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
        .percent = -1,
        .keys = furi_message_queue_alloc(4, sizeof(InputKey))};
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, &s);
    view_port_input_callback_set(vp, input, &s);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    bool ok = false;
    char error[96] = "";
    const char* source = NULL;
    for(size_t i = 0; i < COUNT_OF(sources) && !source; i++)
        if(storage_file_exists(storage, sources[i])) source = sources[i];

    if(!source) {
        show(&s, vp, "Put your doom1.wad in", "SD/apps_data/flipper_doom", "Back: exit", -1);
        wait_back(&s);
    } else {
        show(&s, vp, "Making FZDOOM.WAD", "from your doom1.wad,", "about a minute", 0);
        storage_simply_mkdir(storage, DIR);
        const size_t heap_before = memmgr_get_free_heap(),
                     block_before = memmgr_heap_get_max_free_block();
        storage_common_remove(storage, LOG_PATH);
#if defined WADCONV_IN_PLUGIN
        {
            static const ConvPluginApi converter = {.run = fzconv_run};
            const ConvPluginApi* api = &converter;
#else
        log_line(storage, "loading the converter");
        PluginManager* plugins =
            plugin_manager_alloc(CONV_PLUGIN_APPID, CONV_PLUGIN_API, firmware_api_interface);
        const PluginManagerError loaded = plugin_manager_load_single(plugins, CONV_PLUGIN_PATH);
        if(loaded != PluginManagerErrorNone) {
            snprintf(error, sizeof(error), "converter not loaded (%d)", loaded);
        } else {
            const ConvPluginApi* api = plugin_manager_get_ep(plugins, 0);
#endif
            log_line(storage, "converter loaded");
            Io io = {
                .storage = storage,
                .in = storage_file_alloc(storage),
                .out = storage_file_alloc(storage),
                .dir = storage_file_alloc(storage),
                .screen = &s,
                .vp = vp};
            if(!storage_file_open(io.in, source, FSAM_READ, FSOM_OPEN_EXISTING))
                strlcpy(error, "cannot open doom1.wad", sizeof(error));
            else if(
                !storage_file_open(io.out, TMP_PATH, FSAM_READ_WRITE, FSOM_CREATE_ALWAYS) ||
                !storage_file_open(io.dir, DIR_PATH, FSAM_READ_WRITE, FSOM_CREATE_ALWAYS))
                strlcpy(error, "cannot write to the SD card", sizeof(error));
            else {
                fzconv_io_t conv = {
                    &io,
                    storage_file_size(io.in),
                    io_read,
                    io_write,
                    io_progress,
                    io_dir_write,
                    io_dir_read};
                const uint32_t start = furi_get_tick();
                ok = api->run(&conv, FZCONV_ALL, error, sizeof(error));
                char line[192];
                snprintf(
                    line,
                    sizeof(line),
                    "%s in %lu ms, %lu bytes; heap free %u (block %u) before the plugin%s%s",
                    ok ? "done" : "failed",
                    furi_get_tick() - start,
                    io.out_size,
                    heap_before,
                    block_before,
                    ok ? "" : ": ",
                    ok ? "" : error);
                storage_file_close(io.out);
                log_line(storage, line);
            }
            storage_file_free(io.in);
            storage_file_free(io.out);
            storage_file_free(io.dir);
            storage_common_remove(storage, DIR_PATH);
        }
#if !defined WADCONV_IN_PLUGIN
        plugin_manager_free(plugins);
#endif

        if(ok) {
            storage_common_remove(storage, FZWAD_PATH);
            ok = storage_common_rename(storage, TMP_PATH, FZWAD_PATH) == FSE_OK;
            if(!ok) strlcpy(error, "cannot rename FZDOOM.TMP", sizeof(error));
        } else
            storage_common_remove(storage, TMP_PATH);
        if(!ok) {
            show(&s, vp, "Could not make FZDOOM.WAD:", error, "Back: exit", -1);
            wait_back(&s);
        }
    }

    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_message_queue_free(s.keys);
    furi_mutex_free(s.mutex);
    return ok;
}

// the FZVER lump says FZDOOM.WAD is there and made by this converter
bool wadconv_current(Storage* storage) {
    uint8_t version[4];
    return fzwad_read_lump(storage, "FZVER", version, 4) &&
           (version[0] | version[1] << 8 | version[2] << 16 | (uint32_t)version[3] << 24) ==
               FZCONV_VERSION;
}

#if !defined WADCONV_IN_PLUGIN
bool wadconv_ensure(Storage* storage, Gui* gui) {
    return wadconv_current(storage) || wadconv_make(storage, gui);
}
#endif
